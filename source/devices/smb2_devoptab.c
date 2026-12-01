/****************************************************************************
 * smb2_devoptab.c - SMB2/SMB3 network shares as devices on top of libsmb2
 *
 * A share is mounted as "smbN:" exactly like libtinysmb (SMB1) did, so the
 * file browser, MPlayer and the thumbnails keep using plain stdio paths
 * ("smb1:/Films/film.mkv").
 *
 * - libsmb2's sync calls are not thread safe: every call on a share goes
 *   through the share's mutex (MPlayer, its cache thread and the menu read at
 *   the same time).
 * - a file keeps a 64KB read-ahead buffer: MPlayer and the demuxers often
 *   read a few KB at a time and one network round trip per small read would
 *   be slow over WiFi.
 * - if the server dropped the connection (long pause, server restart, WiFi
 *   hiccup) the share reconnects and the open files are reopened at their
 *   position on the next read.
 ***************************************************************************/
extern bool WaitForNetwork(int maxSec); // networkop.cpp (fix313)
extern bool NetPlaybackRead(void);      // netretry.cpp: a read of the playing file: give up at once, the rule waits
extern void NetConnectResult(int result); // networkop.cpp (fix315)
extern bool NetRestartIfStuck(void);
#include <gccore.h>
#include <ogc/machine/processor.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/iosupport.h>
#include <sys/stat.h>
#include <sys/statvfs.h>

#include <network.h>
#include <smb2/smb2.h>
#include <smb2/libsmb2.h>

#include "smb2_devoptab.h"
#include "testmode.h"
#include "netcancel.h"

// B while connecting (docs/NETWORK.md): libsmb2 waits for each answer inside
// smb2_connect_share and can't be asked to stop. The connection the B window
// is waiting for is kept here and its socket is closed: the wait ends at once
// (before: the window went away but the connection went on until the
// server's answer or the timeout, fix323)
static mutex_t connLock = LWP_MUTEX_NULL;
static struct smb2_context *connCtx = NULL;

static void SmbCancelHook(void)
{
	LWP_MutexLock(connLock);
	if(connCtx)
	{
		int fd = smb2_get_fd(connCtx);
		printf("smb2: B, the connection being made is closed (socket %d)\n", fd);
		if(fd >= 0)
			net_shutdown(fd, 2);
	}
	LWP_MutexUnlock(connLock);
}

static void ConnWatch(struct smb2_context *ctx)
{
	if(connLock == LWP_MUTEX_NULL)
	{
		LWP_MutexInit(&connLock, false);
		NetCancel_SetHook(SmbCancelHook);
	}
	LWP_MutexLock(connLock);
	connCtx = ctx;
	LWP_MutexUnlock(connLock);
}

#ifndef NAME_MAX
#define NAME_MAX 255
#endif

#define SMB2_MAX_DEVICES   10
#define SMB2_PATH_MAX      1024
#define SMB2_RA_SIZE       (64*1024)   // read-ahead buffer of an open file
#define SMB2_IO_CHUNK      (64*1024)   // largest single read/write request
#define SMB2_TIMEOUT_SEC   10

typedef struct
{
	bool used;
	char name[16];             // device name without ':' ("smb1")
	char server[256];
	char share[256];
	char user[128];
	char domain[128];
	char password[128];
	struct smb2_context *ctx;
	unsigned gen;              // connection generation: bumped on reconnect
	unsigned maxread, maxwrite;
	mutex_t lock;
	devoptab_t devoptab;
} smb2_env;

typedef struct
{
	smb2_env *env;
	struct smb2fh *fh;
	unsigned gen;              // connection the handle belongs to
	char path[SMB2_PATH_MAX];  // path inside the share, to reopen
	int flags;
	off_t pos;
	off_t size;
	u8 *ra;                    // read-ahead buffer
	off_t ra_pos;              // file position of ra[0]
	int ra_len;                // valid bytes in ra
} smb2_file;

typedef struct
{
	smb2_env *env;
	struct smb2dir *dir;
	unsigned gen;
} smb2_dirstate;

static smb2_env envs[SMB2_MAX_DEVICES];
static mutex_t envs_lock = LWP_MUTEX_NULL;
static char last_error[256];

const char *smb2LastError(void)
{
	return last_error;
}

static void set_last_error(smb2_env *env, const char *what)
{
	snprintf(last_error, sizeof(last_error), "%s: %s", what,
		(env && env->ctx) ? smb2_get_error(env->ctx) : "no connection");
	printf("smb2 %s: %s\n", env ? env->name : "", last_error);

	// diagnostics (fix140): an SMB error can come right before a crash in
	// libsmb2 (a late reply to a request that had timed out), and a crash
	// writes nothing: with Diagnostics Full save the log now
	{
		extern int WiiDebugLevel(void);
		extern void SaveDebugLog(const char *reason, const char *file);
		if(WiiDebugLevel() == 4)
			SaveDebugLog("smb2 error (diagnostics)", last_error);
	}
}

/****************************************************************************
 * connection
 ***************************************************************************/

// polite: say goodbye to the server (only when unmounting: on a lost
// connection it would wait for the timeout)
static void env_disconnect_ex(smb2_env *env, bool polite)
{
	if(!env->ctx)
		return;
	// open handles and directories of this connection become stale: they are
	// not freed here (their memory belongs to libsmb2 and the context is gone);
	// the generation tells the files to reopen
	if(polite)
		smb2_disconnect_share(env->ctx);
	smb2_destroy_context(env->ctx);
	env->ctx = NULL;
	env->gen++;
}

static void env_disconnect(smb2_env *env)
{
	env_disconnect_ex(env, false);
}

static bool env_connect(smb2_env *env)
{
	if(TestModeDeviceStuck()) // test build, "rete-bloccata": no answer
	{
		snprintf(last_error, sizeof(last_error), "connect: no answer (test)");
		NetConnectResult(-1);
		return false;
	}

	struct smb2_context *ctx = smb2_init_context();

	if(!ctx)
	{
		snprintf(last_error, sizeof(last_error), "out of memory");
		return false;
	}

	smb2_set_security_mode(ctx, SMB2_NEGOTIATE_SIGNING_ENABLED);
	smb2_set_version(ctx, SMB2_VERSION_ANY);
	smb2_set_timeout(ctx, SMB2_TIMEOUT_SEC);
	smb2_set_workstation(ctx, "WII");
	if(env->domain[0])
		smb2_set_domain(ctx, env->domain);
	smb2_set_password(ctx, env->password);

	env->ctx = ctx;

	bool watched = NetCancel_Mine(); // the B window waits for this one
	if(watched)
		ConnWatch(ctx);
	int rc = smb2_connect_share(ctx, env->server, env->share, env->user[0] ? env->user : "Guest");
	if(watched)
		ConnWatch(NULL); // before the context can be destroyed
	if(rc < 0 && NetCancel_Now())
	{
		snprintf(last_error, sizeof(last_error), "connect: cancelled with B");
		smb2_destroy_context(ctx);
		env->ctx = NULL;
		return false;
	}
	if(rc < 0)
	{
		set_last_error(env, "connect");
		// no answer at all (not a refusal): counts towards a stuck network
		NetConnectResult(strstr(last_error, "refused") ? 0 : -1);
		smb2_destroy_context(ctx);
		env->ctx = NULL;
		return false;
	}

	env->maxread = smb2_get_max_read_size(ctx);
	env->maxwrite = smb2_get_max_write_size(ctx);
	if(env->maxread == 0 || env->maxread > SMB2_IO_CHUNK) env->maxread = SMB2_IO_CHUNK;
	if(env->maxwrite == 0 || env->maxwrite > SMB2_IO_CHUNK) env->maxwrite = SMB2_IO_CHUNK;
	env->gen++;
	NetConnectResult(1);
	printf("smb2 %s: connected to \\\\%s\\%s (read %u, write %u)\n",
		env->name, env->server, env->share, env->maxread, env->maxwrite);
	return true;
}

// a connection that fails is tried once more: the Wii may have lost its own
// network (then every connect is "aborted by network"): wait for it to start
// again; or the network had a hiccup: a moment, then again (fix313; before,
// the video the user picked failed and only the next one played)
static bool env_connect_retry(smb2_env *env)
{
	// test build: "rete-persa-dispositivo" / "rete-bloccata" make this
	// connect fail as with no network / with a stuck network
	if(!TestModeDeviceNetworkDown() && env_connect(env))
		return true;
	if(NetCancel_Now())
		return false; // B: no second try
	if(NetPlaybackRead())
	{
		// a read of the playing file: the network manager's rule waits for
		// the network and tries again (netretry.cpp, 19/11)
		printf("smb2 %s: connect failed while playing: the playback rule decides\n", env->name);
		return false;
	}
	if(net_gethostip() == 0 || TestModeNoIP())
	{
		printf("smb2 %s: connect failed, the Wii has no network: waiting for it\n", env->name);
		if(!WaitForNetwork(15))
			return false;
	}
	else if(NetRestartIfStuck()) // nothing answers any more: network again (fix315)
		;
	else
		usleep(300 * 1000);
	printf("smb2 %s: connect failed, trying once more\n", env->name);
	return env_connect(env);
}

static bool env_reconnect(smb2_env *env)
{
	printf("smb2 %s: reconnecting\n", env->name);
	env_disconnect(env);
	return env_connect_retry(env);
}

// an NT status from the server that means "the connection/session is gone"
// (anything else from the server is an answer: not found, no rights...)
static bool status_lost(u32 st)
{
	switch(st)
	{
		case 0: // no answer at all: socket error or timeout
		case SMB2_STATUS_CONNECTION_DISCONNECTED:
		case SMB2_STATUS_CONNECTION_RESET:
		case SMB2_STATUS_CONNECTION_ABORTED:
		case SMB2_STATUS_IO_TIMEOUT:
		case SMB2_STATUS_NETWORK_NAME_DELETED:
		case SMB2_STATUS_USER_SESSION_DELETED:
		case 0xC000035C: // STATUS_NETWORK_SESSION_EXPIRED
		case SMB2_STATUS_INVALID_HANDLE:
		case SMB2_STATUS_FILE_CLOSED:
		case SMB2_STATUS_CANCELLED:
			return true;
	}
	return false;
}

// The NT status of a failed request can be the one of an OLDER answer: when
// the server has dropped an idle connection (music paused for a long time)
// the request gets no answer at all and libsmb2 keeps the last status it
// received, e.g. "end of file" or "no more files". Taken as an answer, it
// gave "File not found" on play after a long pause (fix214). Before trusting
// an answer, one small request checks that the connection is still alive;
// lock held.
// It was smb2_echo(), which in libogc2's libsmb2 says "Not Connected to
// Server" whenever the socket is number 0, the first one IOS gives: on the
// Wii it failed every time, and every missing file MPlayer looks for when a
// video opens (.ifo, .idx, .srt...) cost two reconnects: slow opening, and
// on the Wii so many sockets that the network itself gave up ("Connection
// aborted by network", then no IP). Now the stat of the share's root (fix312)
static bool conn_alive(smb2_env *env)
{
	struct smb2_stat_64 st;

	if(!env->ctx)
		return false;
	if(smb2_stat(env->ctx, "", &st) == 0)
		return true;
	printf("smb2 %s: connection gone (%s)\n", env->name, smb2_get_error(env->ctx));
	return false;
}

// errors that are an answer from the server, not a lost connection
static bool is_answer(int err)
{
	switch(-err)
	{
		case ENOENT: case EACCES: case EPERM: case ENOTDIR: case EISDIR:
		case EEXIST: case ENOTEMPTY: case EINVAL: case ENOSPC: case EROFS:
		case ENAMETOOLONG: case EBUSY:
			return true;
	}
	return false;
}

static inline void env_lock(smb2_env *env)   { LWP_MutexLock(env->lock); }
static inline void env_unlock(smb2_env *env) { LWP_MutexUnlock(env->lock); }

/****************************************************************************
 * paths
 ***************************************************************************/

// "smb1:/dir/file" -> env of "smb1" and "dir/file" (no leading slash)
static smb2_env *split_path(const char *path, char *out)
{
	const char *colon = strchr(path, ':');
	smb2_env *env = NULL;
	int i;

	if(colon)
	{
		int len = colon - path;
		for(i = 0; i < SMB2_MAX_DEVICES; i++)
		{
			if(envs[i].used && (int)strlen(envs[i].name) == len &&
				strncmp(envs[i].name, path, len) == 0)
			{
				env = &envs[i];
				break;
			}
		}
		path = colon + 1;
	}

	while(*path == '/' || *path == '\\')
		path++;

	snprintf(out, SMB2_PATH_MAX, "%s", path);

	// no trailing slash ("dir/" -> "dir")
	{
		int n = strlen(out);
		while(n > 0 && (out[n-1] == '/' || out[n-1] == '\\'))
			out[--n] = 0;
	}
	return env;
}

static void fill_stat(const struct smb2_stat_64 *s, struct stat *st)
{
	memset(st, 0, sizeof(*st));
	st->st_mode = (s->smb2_type == SMB2_TYPE_DIRECTORY) ? (S_IFDIR | 0755) : (S_IFREG | 0644);
	st->st_nlink = 1;
	st->st_ino = s->smb2_ino;
	st->st_size = s->smb2_size;
	st->st_atime = s->smb2_atime;
	st->st_mtime = s->smb2_mtime;
	st->st_ctime = s->smb2_ctime;
	st->st_blksize = 4096;
	st->st_blocks = (st->st_size + 511) / 512;
}

/****************************************************************************
 * files
 ***************************************************************************/

// (re)opens the handle of a file on the current connection; lock held
static int file_reopen(smb2_file *f)
{
	smb2_env *env = f->env;

	if(f->fh && f->gen == env->gen)
		return 0;

	f->fh = NULL;
	if(!env->ctx && !env_connect_retry(env))
		return -EIO;

	// a reopen must not truncate or create again
	f->fh = smb2_open(env->ctx, f->path, f->flags & ~(O_CREAT | O_EXCL | O_TRUNC));
	if(!f->fh)
	{
		set_last_error(env, "reopen");
		return -EIO;
	}
	f->gen = env->gen;
	return 0;
}

// one pread with a reconnect if the connection was lost; lock held
static int file_pread(smb2_file *f, u8 *buf, u32 len, off_t pos)
{
	int tries, rc = -EIO;

	for(tries = 0; tries < 2; tries++)
	{
		if(file_reopen(f) < 0)
		{
			if(tries == 0 && env_reconnect(f->env))
				continue;
			return -EIO;
		}
		rc = smb2_pread(f->env->ctx, f->fh, buf, len, pos);
		if(rc >= 0)
			return rc;
		set_last_error(f->env, "read");
		if(!status_lost(smb2_get_nterror(f->env->ctx)) && conn_alive(f->env))
			return rc; // an answer (e.g. past the end): no reconnect
		if(tries == 0 && !env_reconnect(f->env))
			break;
	}
	return rc;
}

static int __smb2_open(struct _reent *r, void *fileStruct, const char *path, int flags, int mode)
{
	smb2_file *f = (smb2_file *)fileStruct;
	struct smb2_stat_64 st;
	int tries;

	memset(f, 0, sizeof(*f));
	f->env = split_path(path, f->path);
	if(!f->env)
	{
		r->_errno = ENODEV;
		return -1;
	}
	f->flags = flags;

	env_lock(f->env);
	for(tries = 0; tries < 2; tries++)
	{
		if(!f->env->ctx && !env_connect_retry(f->env))
			break;
		f->fh = smb2_open(f->env->ctx, f->path, flags);
		if(f->fh)
			break;
		{
			u32 err = smb2_get_nterror(f->env->ctx);
			// the file isn't there, no rights...: an answer, no point
			// reconnecting (servers use different codes for "not found":
			// a reconnect here made every other open file reopen)
			if(!status_lost(err) && conn_alive(f->env))
			{
				int e = nterror_to_errno(err);
				env_unlock(f->env);
				r->_errno = (e > 0) ? e : ENOENT;
				return -1;
			}
			set_last_error(f->env, "open");
		}
		if(tries == 0)
			env_disconnect(f->env); // connection probably lost: try once more
	}

	if(!f->fh)
	{
		env_unlock(f->env);
		r->_errno = EIO;
		return -1;
	}
	f->gen = f->env->gen;

	if(smb2_fstat(f->env->ctx, f->fh, &st) == 0)
		f->size = st.smb2_size;
	env_unlock(f->env);

	if(flags & O_APPEND)
		f->pos = f->size;

	if((flags & O_ACCMODE) != O_WRONLY)
		f->ra = (u8 *)malloc(SMB2_RA_SIZE); // no buffer: reads go straight to the server
	return 0;
}

static int __smb2_close(struct _reent *r, void *fd)
{
	smb2_file *f = (smb2_file *)fd;

	if(!f || !f->env)
		return 0;

	env_lock(f->env);
	if(f->fh && f->gen == f->env->gen && f->env->ctx)
		smb2_close(f->env->ctx, f->fh);
	f->fh = NULL;
	env_unlock(f->env);

	free(f->ra);
	f->ra = NULL;
	f->env = NULL;
	return 0;
}

static ssize_t __smb2_read(struct _reent *r, void *fd, char *ptr, size_t len)
{
	smb2_file *f = (smb2_file *)fd;
	size_t done = 0;

	if(!f || !f->env)
	{
		r->_errno = EBADF;
		return -1;
	}
	if((f->flags & O_ACCMODE) == O_WRONLY)
	{
		r->_errno = EBADF;
		return -1;
	}

	env_lock(f->env);
	while(done < len)
	{
		size_t want = len - done;
		int rc;

		// from the read-ahead buffer
		if(f->ra && f->ra_len > 0 && f->pos >= f->ra_pos && f->pos < f->ra_pos + f->ra_len)
		{
			size_t off = f->pos - f->ra_pos;
			size_t n = f->ra_len - off;
			if(n > want) n = want;
			memcpy(ptr + done, f->ra + off, n);
			done += n;
			f->pos += n;
			continue;
		}

		if(f->size > 0 && f->pos >= f->size)
			break; // end of file

		if(f->ra && want < SMB2_RA_SIZE)
		{
			// small read: fill the buffer
			u32 n = SMB2_RA_SIZE;
			if(n > f->env->maxread) n = f->env->maxread;
			rc = file_pread(f, f->ra, n, f->pos);
			if(rc < 0)
			{
				f->ra_len = 0;
				env_unlock(f->env);
				if(done > 0) return done;
				r->_errno = EIO;
				return -1;
			}
			f->ra_pos = f->pos;
			f->ra_len = rc;
			if(rc == 0)
				break; // end of file
			continue;
		}

		// big read: straight into the caller's buffer
		{
			u32 n = want;
			if(n > f->env->maxread) n = f->env->maxread;
			rc = file_pread(f, (u8 *)ptr + done, n, f->pos);
			if(rc < 0)
			{
				env_unlock(f->env);
				if(done > 0) return done;
				r->_errno = EIO;
				return -1;
			}
			if(rc == 0)
				break;
			done += rc;
			f->pos += rc;
		}
	}
	env_unlock(f->env);
	return done;
}

static ssize_t __smb2_write(struct _reent *r, void *fd, const char *ptr, size_t len)
{
	smb2_file *f = (smb2_file *)fd;
	size_t done = 0;

	if(!f || !f->env || (f->flags & O_ACCMODE) == O_RDONLY)
	{
		r->_errno = EBADF;
		return -1;
	}

	env_lock(f->env);
	f->ra_len = 0; // the buffered data may change
	while(done < len)
	{
		u32 n = len - done;
		int rc;
		if(n > f->env->maxwrite) n = f->env->maxwrite;
		if(file_reopen(f) < 0)
			break;
		rc = smb2_pwrite(f->env->ctx, f->fh, (const u8 *)ptr + done, n, f->pos);
		if(rc <= 0)
		{
			set_last_error(f->env, "write");
			break;
		}
		done += rc;
		f->pos += rc;
		if(f->pos > f->size)
			f->size = f->pos;
	}
	env_unlock(f->env);

	if(done == 0 && len > 0)
	{
		r->_errno = EIO;
		return -1;
	}
	return done;
}

static off_t __smb2_seek(struct _reent *r, void *fd, off_t pos, int dir)
{
	smb2_file *f = (smb2_file *)fd;
	off_t np;

	if(!f || !f->env)
	{
		r->_errno = EBADF;
		return -1;
	}

	switch(dir)
	{
		case SEEK_SET: np = pos; break;
		case SEEK_CUR: np = f->pos + pos; break;
		case SEEK_END: np = f->size + pos; break;
		default: r->_errno = EINVAL; return -1;
	}
	if(np < 0)
	{
		r->_errno = EINVAL;
		return -1;
	}
	f->pos = np;
	return np;
}

static int __smb2_fstat(struct _reent *r, void *fd, struct stat *st)
{
	smb2_file *f = (smb2_file *)fd;

	if(!f || !f->env)
	{
		r->_errno = EBADF;
		return -1;
	}
	memset(st, 0, sizeof(*st));
	st->st_mode = S_IFREG | 0644;
	st->st_nlink = 1;
	st->st_size = f->size;
	st->st_blksize = 4096;
	st->st_blocks = (f->size + 511) / 512;
	return 0;
}

/****************************************************************************
 * paths: stat, mkdir, unlink, rename...
 ***************************************************************************/

// runs a path operation with one reconnect if the connection was lost.
// op returns 0 or -errno.
typedef int (*path_op)(struct smb2_context *ctx, const char *path, void *arg);

static int run_path_op(smb2_env *env, const char *path, path_op op, void *arg)
{
	int tries, rc = -EIO;

	env_lock(env);
	for(tries = 0; tries < 2; tries++)
	{
		if(!env->ctx && !env_connect_retry(env))
		{
			rc = -EIO;
			break;
		}
		rc = op(env->ctx, path, arg);
		if(rc >= 0 || (is_answer(rc) && conn_alive(env)))
			break;
		set_last_error(env, "request");
		if(tries == 0)
			env_disconnect(env);
	}
	env_unlock(env);
	return rc;
}

static int op_stat(struct smb2_context *ctx, const char *path, void *arg)
{
	return smb2_stat(ctx, path, (struct smb2_stat_64 *)arg);
}
static int op_mkdir(struct smb2_context *ctx, const char *path, void *arg)
{
	return smb2_mkdir(ctx, path);
}
static int op_unlink(struct smb2_context *ctx, const char *path, void *arg)
{
	return smb2_unlink(ctx, path);
}
static int op_rmdir(struct smb2_context *ctx, const char *path, void *arg)
{
	return smb2_rmdir(ctx, path);
}
static int op_rename(struct smb2_context *ctx, const char *path, void *arg)
{
	return smb2_rename(ctx, path, (const char *)arg);
}
static int op_statvfs(struct smb2_context *ctx, const char *path, void *arg)
{
	return smb2_statvfs(ctx, path, (struct smb2_statvfs *)arg);
}

static int set_errno(struct _reent *r, int rc)
{
	if(rc >= 0)
		return 0;
	r->_errno = -rc;
	return -1;
}

static int __smb2_stat(struct _reent *r, const char *file, struct stat *st)
{
	char path[SMB2_PATH_MAX];
	struct smb2_stat_64 s;
	smb2_env *env = split_path(file, path);
	int rc;

	if(!env)
	{
		r->_errno = ENODEV;
		return -1;
	}
	if(path[0] == 0) // the share itself
	{
		memset(st, 0, sizeof(*st));
		st->st_mode = S_IFDIR | 0755;
		st->st_nlink = 1;
		return 0;
	}
	memset(&s, 0, sizeof(s));
	rc = run_path_op(env, path, op_stat, &s);
	if(rc < 0)
		return set_errno(r, rc);
	fill_stat(&s, st);
	return 0;
}

static int __smb2_mkdir(struct _reent *r, const char *name, int mode)
{
	char path[SMB2_PATH_MAX];
	smb2_env *env = split_path(name, path);
	if(!env) { r->_errno = ENODEV; return -1; }
	return set_errno(r, run_path_op(env, path, op_mkdir, NULL));
}

static int __smb2_unlink(struct _reent *r, const char *name)
{
	char path[SMB2_PATH_MAX];
	smb2_env *env = split_path(name, path);
	struct smb2_stat_64 s;
	int rc;
	if(!env) { r->_errno = ENODEV; return -1; }
	// unlink() is also used for folders by the file browser
	rc = run_path_op(env, path, op_stat, &s);
	if(rc == 0 && s.smb2_type == SMB2_TYPE_DIRECTORY)
		return set_errno(r, run_path_op(env, path, op_rmdir, NULL));
	return set_errno(r, run_path_op(env, path, op_unlink, NULL));
}

static int __smb2_rmdir(struct _reent *r, const char *name)
{
	char path[SMB2_PATH_MAX];
	smb2_env *env = split_path(name, path);
	if(!env) { r->_errno = ENODEV; return -1; }
	return set_errno(r, run_path_op(env, path, op_rmdir, NULL));
}

static int __smb2_rename(struct _reent *r, const char *oldName, const char *newName)
{
	char from[SMB2_PATH_MAX], to[SMB2_PATH_MAX];
	smb2_env *env = split_path(oldName, from);
	smb2_env *env2 = split_path(newName, to);
	if(!env) { r->_errno = ENODEV; return -1; }
	if(env2 && env2 != env) { r->_errno = EXDEV; return -1; }
	return set_errno(r, run_path_op(env, from, op_rename, to));
}

static int __smb2_chdir(struct _reent *r, const char *name)
{
	struct stat st;
	if(__smb2_stat(r, name, &st) < 0)
		return -1;
	if(!S_ISDIR(st.st_mode))
	{
		r->_errno = ENOTDIR;
		return -1;
	}
	return 0;
}

static int __smb2_statvfs(struct _reent *r, const char *name, struct statvfs *buf)
{
	char path[SMB2_PATH_MAX];
	struct smb2_statvfs sv;
	smb2_env *env = split_path(name, path);
	int rc;
	if(!env) { r->_errno = ENODEV; return -1; }
	memset(&sv, 0, sizeof(sv));
	rc = run_path_op(env, path, op_statvfs, &sv);
	if(rc < 0)
		return set_errno(r, rc);
	memset(buf, 0, sizeof(*buf));
	buf->f_bsize = sv.f_bsize;
	buf->f_frsize = sv.f_frsize;
	buf->f_blocks = sv.f_blocks;
	buf->f_bfree = sv.f_bfree;
	buf->f_bavail = sv.f_bavail;
	buf->f_files = sv.f_files;
	buf->f_ffree = sv.f_ffree;
	buf->f_favail = sv.f_favail;
	buf->f_namemax = sv.f_namemax ? sv.f_namemax : 255;
	return 0;
}

/****************************************************************************
 * directories
 ***************************************************************************/

static DIR_ITER *__smb2_diropen(struct _reent *r, DIR_ITER *dirState, const char *name)
{
	smb2_dirstate *d = (smb2_dirstate *)dirState->dirStruct;
	char path[SMB2_PATH_MAX];
	smb2_env *env = split_path(name, path);
	int tries;

	memset(d, 0, sizeof(*d));
	if(!env)
	{
		r->_errno = ENODEV;
		return NULL;
	}

	env_lock(env);
	for(tries = 0; tries < 2; tries++)
	{
		if(!env->ctx && !env_connect_retry(env))
			break;
		d->dir = smb2_opendir(env->ctx, path);
		if(d->dir)
			break;
		{
			u32 err = smb2_get_nterror(env->ctx);
			set_last_error(env, "opendir");
			if(!status_lost(err) && conn_alive(env))
				break;
		}
		if(tries == 0)
			env_disconnect(env);
	}
	if(!d->dir)
	{
		env_unlock(env);
		r->_errno = ENOENT;
		return NULL;
	}
	d->env = env;
	d->gen = env->gen;
	env_unlock(env);
	return dirState;
}

static int __smb2_dirreset(struct _reent *r, DIR_ITER *dirState)
{
	smb2_dirstate *d = (smb2_dirstate *)dirState->dirStruct;

	if(!d->env || !d->dir || d->gen != d->env->gen)
	{
		r->_errno = EBADF;
		return -1;
	}
	env_lock(d->env);
	smb2_rewinddir(d->env->ctx, d->dir);
	env_unlock(d->env);
	return 0;
}

static int __smb2_dirnext(struct _reent *r, DIR_ITER *dirState, char *filename, struct stat *filestat)
{
	smb2_dirstate *d = (smb2_dirstate *)dirState->dirStruct;
	struct smb2dirent *ent;

	if(!d->env || !d->dir || d->gen != d->env->gen)
	{
		r->_errno = ENOENT;
		return -1;
	}

	env_lock(d->env);
	do
	{
		ent = smb2_readdir(d->env->ctx, d->dir); // from memory: opendir read the whole listing
	} while(ent && (strcmp(ent->name, ".") == 0 || strcmp(ent->name, "..") == 0));

	if(!ent)
	{
		env_unlock(d->env);
		r->_errno = ENOENT;
		return -1;
	}

	snprintf(filename, NAME_MAX + 1, "%s", ent->name);
	if(filestat)
		fill_stat(&ent->st, filestat);
	env_unlock(d->env);
	return 0;
}

static int __smb2_dirclose(struct _reent *r, DIR_ITER *dirState)
{
	smb2_dirstate *d = (smb2_dirstate *)dirState->dirStruct;

	if(d->env && d->dir)
	{
		env_lock(d->env);
		if(d->gen == d->env->gen && d->env->ctx)
			smb2_closedir(d->env->ctx, d->dir);
		env_unlock(d->env);
	}
	memset(d, 0, sizeof(*d));
	return 0;
}

/****************************************************************************
 * mount / unmount
 ***************************************************************************/

static void init_lock(void)
{
	u32 level;
	int i;
	_CPU_ISR_Disable(level);
	if(envs_lock == LWP_MUTEX_NULL)
	{
		LWP_MutexInit(&envs_lock, false);
		// the mutex of every share slot, made once and kept across remounts.
		// envs[] starts zeroed, and 0 is not LWP_MUTEX_NULL (0xffffffff): the
		// old "lock == LWP_MUTEX_NULL" check never made them, LWP_MutexLock(0)
		// failed without a word and the menu, MPlayer and its cache thread
		// used libsmb2 at the same time (fix141: replies read half-way,
		// "Invalid session packet length", crashes, damaged memory)
		for(i = 0; i < SMB2_MAX_DEVICES; i++)
			LWP_MutexInit(&envs[i].lock, false);
	}
	_CPU_ISR_Restore(level);
}

bool smb2IsDevice(const char *name)
{
	int i;
	char dev[16];

	snprintf(dev, sizeof(dev), "%s", name);
	if(strchr(dev, ':')) *strchr(dev, ':') = 0;

	for(i = 0; i < SMB2_MAX_DEVICES; i++)
		if(envs[i].used && strcmp(envs[i].name, dev) == 0)
			return true;
	return false;
}

bool smb2InitDevice(const char *name, const char *user, const char *password,
                    const char *share, const char *server)
{
	smb2_env *env = NULL;
	const char *bs;
	char dev[16];
	int i;

	if(!name || !share || !server || !share[0] || !server[0])
		return false;

	init_lock();
	snprintf(dev, sizeof(dev), "%s", name);
	if(strchr(dev, ':')) *strchr(dev, ':') = 0;

	smb2Close(dev); // remount

	LWP_MutexLock(envs_lock);
	for(i = 0; i < SMB2_MAX_DEVICES; i++)
	{
		if(!envs[i].used)
		{
			env = &envs[i];
			break;
		}
	}
	if(!env)
	{
		LWP_MutexUnlock(envs_lock);
		return false;
	}

	// keep the mutex of the slot (made by init_lock)
	{
		mutex_t keep = env->lock;
		memset(env, 0, sizeof(*env));
		env->lock = keep;
	}

	snprintf(env->name, sizeof(env->name), "%s", dev);
	snprintf(env->server, sizeof(env->server), "%s", server);
	// "\\server\share" or "share/sub": only the share name
	while(*share == '\\' || *share == '/') share++;
	snprintf(env->share, sizeof(env->share), "%s", share);
	{
		char *p = strpbrk(env->share, "\\/");
		if(p) *p = 0;
	}
	snprintf(env->password, sizeof(env->password), "%s", password ? password : "");
	user = user ? user : "";
	bs = strchr(user, '\\');
	if(bs)
	{
		snprintf(env->domain, sizeof(env->domain), "%.*s", (int)(bs - user), user);
		snprintf(env->user, sizeof(env->user), "%s", bs + 1);
	}
	else
		snprintf(env->user, sizeof(env->user), "%s", user);

	env_lock(env);
	if(!env_connect(env))
	{
		env_unlock(env);
		LWP_MutexUnlock(envs_lock);
		return false;
	}
	env_unlock(env);

	devoptab_t *dt = &env->devoptab;
	memset(dt, 0, sizeof(*dt));
	dt->name = env->name;
	dt->structSize = sizeof(smb2_file);
	dt->open_r = __smb2_open;
	dt->close_r = __smb2_close;
	dt->write_r = __smb2_write;
	dt->read_r = __smb2_read;
	dt->seek_r = __smb2_seek;
	dt->fstat_r = __smb2_fstat;
	dt->stat_r = __smb2_stat;
	dt->unlink_r = __smb2_unlink;
	dt->chdir_r = __smb2_chdir;
	dt->rename_r = __smb2_rename;
	dt->mkdir_r = __smb2_mkdir;
	dt->dirStateSize = sizeof(smb2_dirstate);
	dt->diropen_r = __smb2_diropen;
	dt->dirreset_r = __smb2_dirreset;
	dt->dirnext_r = __smb2_dirnext;
	dt->dirclose_r = __smb2_dirclose;
	dt->statvfs_r = __smb2_statvfs;
	dt->rmdir_r = __smb2_rmdir;
	dt->lstat_r = __smb2_stat;
	dt->deviceData = env;

	env->used = true;
	AddDevice(dt);
	LWP_MutexUnlock(envs_lock);
	return true;
}

void smb2Close(const char *name)
{
	char dev[16];
	int i;

	if(!name)
		return;
	init_lock();
	snprintf(dev, sizeof(dev), "%s", name);
	if(strchr(dev, ':')) *strchr(dev, ':') = 0;

	LWP_MutexLock(envs_lock);
	for(i = 0; i < SMB2_MAX_DEVICES; i++)
	{
		smb2_env *env = &envs[i];
		if(!env->used || strcmp(env->name, dev) != 0)
			continue;
		{
			// "smb1:": without the colon newlib's FindDevice returns the
			// default device, so the SMB device stayed in the list and the
			// default one was removed; the next mount cleared the slot with
			// the old entry still listed (name NULL) and the next path lookup
			// crashed in strlen (fix301: Retry after the cable came out)
			char rm[20];
			snprintf(rm, sizeof(rm), "%s:", env->name);
			RemoveDevice(rm);
		}
		env_lock(env);
		env_disconnect_ex(env, true);
		env->used = false;
		env_unlock(env);
	}
	LWP_MutexUnlock(envs_lock);
}
