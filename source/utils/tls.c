/****************************************************************************
 * WiiMC
 *
 * tls.c
 *
 * HTTPS with Mbed TLS (source/mbedtls, settings in source/mbedtls/wii).
 *
 * A secure connection is a socket number with a TLS context next to it, in
 * a small table: wii_sock_send / wii_sock_recv / wii_sock_close look the
 * number up and go through TLS, or straight to net_send / net_recv /
 * net_close for a plain socket. MPlayer's stream/network.h sends its
 * send()/recv()/closesocket() here, so the http code of MPlayer works on
 * https unchanged once http_send_request() has called tls_connect().
 *
 * Rule: a socket made secure must be closed with wii_sock_close(), never
 * with net_close(), or its number would stay in the table and the next
 * plain socket with the same number would be read through TLS.
 * (tls_connect also drops a stale entry, as a second safety.)
 *
 * The random generator, the certificates and the configuration are shared
 * by all connections and made once (tls_start). Each connection is used by
 * one thread at a time, like a plain socket.
 ***************************************************************************/

#include <gccore.h>
#include <network.h>
#include <ogc/lwp_watchdog.h>
#include <ogc/es.h>
#include <errno.h>
#include <fcntl.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "mbedtls/ssl.h"
#include "mbedtls/entropy.h"
#include "mbedtls/ctr_drbg.h"
#include "mbedtls/x509_crt.h"
#include "mbedtls/error.h"
#include "mbedtls/threading.h"
#include "mbedtls/platform_time.h"
#include "mbedtls/net_sockets.h" // only for its error numbers
#include "mbedtls/aes.h"
#include "psa/crypto.h"

#include "tls.h"

#ifndef IOS_O_NONBLOCK
#define IOS_O_NONBLOCK 0x04 // as in http.cpp: the flag of IOS sockets
#endif

#define TLS_MAX_CONN      16    // secure connections open at the same time
#define TLS_HANDSHAKE_MS  15000 // the server must finish the handshake in this time

int tls_check_certs = 0;

static char ca_file[256];

static mutex_t tls_lock = LWP_MUTEX_NULL; // table and start
static int tls_started = 0;   // 1 ready, -1 failed (not tried again)
static mbedtls_entropy_context entropy;
static mbedtls_ctr_drbg_context drbg;
static mbedtls_x509_crt cacerts;
static mbedtls_ssl_config conf;

typedef struct {
	int fd;
	mbedtls_ssl_context ssl;
} tls_conn;

static tls_conn *conns[TLS_MAX_CONN];

/****************************************************************************
 * What Mbed TLS needs from the Wii
 ***************************************************************************/

// Mutexes for MBEDTLS_THREADING_ALT (type in source/mbedtls/wii/threading_alt.h).
// Not libogc mutexes: there are only 64 of them for the whole program and
// Mbed TLS makes one per RSA key (cacert.pem used them all, fix225). A flag
// tested and set with the interrupts off, as libogc itself does (one CPU:
// nothing can come in between); who finds it taken sleeps a moment. Not the
// compiler's __sync builtins: they give lwarx/stwcx. and lwsync, which
// libogc never uses and lwsync is newer than the Wii's 750 (fix226). The
// parts locked are short (a key, the random generator).
static void wii_mutex_init(mbedtls_threading_mutex_t *m)
{
	m->locked = 0;
	m->is_valid = 1;
}

static void wii_mutex_free(mbedtls_threading_mutex_t *m)
{
	m->is_valid = 0;
}

static int wii_mutex_lock(mbedtls_threading_mutex_t *m)
{
	if(!m->is_valid)
		return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
	for(;;)
	{
		u32 level = IRQ_Disable();
		if(!m->locked)
		{
			m->locked = 1;
			IRQ_Restore(level);
			return 0;
		}
		IRQ_Restore(level);
		usleep(100);
	}
}

static int wii_mutex_unlock(mbedtls_threading_mutex_t *m)
{
	if(!m->is_valid)
		return MBEDTLS_ERR_THREADING_BAD_INPUT_DATA;
	u32 level = IRQ_Disable();
	m->locked = 0;
	IRQ_Restore(level);
	return 0;
}

// MBEDTLS_PLATFORM_MS_TIME_ALT
mbedtls_ms_time_t mbedtls_ms_time(void)
{
	return (mbedtls_ms_time_t)ticks_to_millisecs(gettime());
}

// MBEDTLS_ENTROPY_HARDWARE_ALT. The Wii gives no random numbers to
// programs: each byte mixes eight readings of the time base (60.75 MHz)
// taken around short loops, whose length moves with the caches, the
// interrupts and the other threads. Mbed TLS hashes it (SHA-512) before
// using it. Weaker than a real generator, enough for a media player.
int mbedtls_hardware_poll(void *data, unsigned char *output, size_t len, size_t *olen)
{
	(void)data;
	for(size_t i = 0; i < len; i++)
	{
		u8 b = 0;
		for(int k = 0; k < 8; k++)
		{
			u32 t1 = gettick();
			volatile u32 x = 0;
			for(u32 j = 0; j < (t1 & 0x3f) + 16; j++)
				x += j * t1;
			u32 t2 = gettick();
			b = (u8)((b << 1) | (b >> 7)) ^ (u8)(t2 - t1) ^ (u8)(t2 >> 3) ^ (u8)x;
		}
		output[i] = b;
	}
	*olen = len;
	return 0;
}

/****************************************************************************
 * Start: random generator, certificates, configuration (once)
 ***************************************************************************/

// the table lock, made the first time (by whichever thread comes first)
static void tls_make_lock(void)
{
	if(tls_lock != LWP_MUTEX_NULL)
		return;
	u32 level = IRQ_Disable();
	if(tls_lock == LWP_MUTEX_NULL)
		LWP_MutexInit(&tls_lock, true);
	IRQ_Restore(level);
}

void tls_set_ca_file(const char *path)
{
	tls_make_lock();
	LWP_MutexLock(tls_lock);
	if(!tls_started) // read at the first connection: changing it later does nothing
		snprintf(ca_file, sizeof(ca_file), "%s", path ? path : "");
	LWP_MutexUnlock(tls_lock);
}

static void tls_log_error(const char *what, int ret)
{
	char buf[128];
	mbedtls_strerror(ret, buf, sizeof(buf));
	printf("tls: %s failed: -0x%04x %s\n", what, (unsigned)-ret, buf);
}

// called with tls_lock held
static int tls_start(void)
{
	if(tls_started)
		return tls_started > 0 ? 0 : -1;

	tls_started = -1; // until everything below worked
	u64 t0 = gettime();

	mbedtls_threading_set_alt(wii_mutex_init, wii_mutex_free, wii_mutex_lock, wii_mutex_unlock);

	psa_status_t st = psa_crypto_init(); // TLS 1.3 needs it
	if(st != PSA_SUCCESS)
	{
		printf("tls: psa_crypto_init failed: %d\n", (int)st);
		return -1;
	}

	mbedtls_entropy_init(&entropy);
	mbedtls_ctr_drbg_init(&drbg);

	// not secret, only to make this Wii's generator differ from others
	char pers[64];
	u32 id = 0;
	ES_GetDeviceID(&id);
	snprintf(pers, sizeof(pers), "WiiMC %08x %08x", id, (u32)gettime());
	int ret = mbedtls_ctr_drbg_seed(&drbg, mbedtls_entropy_func, &entropy,
		(const unsigned char *)pers, strlen(pers));
	if(ret != 0)
	{
		tls_log_error("random generator", ret);
		return -1;
	}

	// the authorities' certificates; without them every site is "not
	// trusted" (refused only with the check on)
	mbedtls_x509_crt_init(&cacerts);
	int bad = 0;
	if(ca_file[0])
		bad = mbedtls_x509_crt_parse_file(&cacerts, ca_file);
	int count = 0;
	for(mbedtls_x509_crt *c = &cacerts; c && c->raw.len; c = c->next)
		count++;
	if(bad < 0)
		tls_log_error(ca_file, bad);
	printf("tls: %d authority certificates from %s (%d not read)\n",
		count, ca_file[0] ? ca_file : "(none)", bad > 0 ? bad : 0);

	mbedtls_ssl_config_init(&conf);
	ret = mbedtls_ssl_config_defaults(&conf, MBEDTLS_SSL_IS_CLIENT,
		MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
	if(ret != 0)
	{
		tls_log_error("configuration", ret);
		return -1;
	}
	// the certificate is always checked, but the decision is ours after the
	// handshake (tls_check_certs), so the reason can be written in the log
	mbedtls_ssl_conf_authmode(&conf, MBEDTLS_SSL_VERIFY_OPTIONAL);
	mbedtls_ssl_conf_ca_chain(&conf, &cacerts, NULL);
	mbedtls_ssl_conf_rng(&conf, mbedtls_ctr_drbg_random, &drbg);

	tls_started = 1;
	printf("tls: ready in %u ms\n", (unsigned)ticks_to_millisecs(diff_ticks(t0, gettime())));
	return 0;
}

/****************************************************************************
 * The table of secure sockets
 ***************************************************************************/

static tls_conn *tls_find(int fd)
{
	if(fd < 0 || tls_lock == LWP_MUTEX_NULL)
		return NULL;
	tls_conn *c = NULL;
	LWP_MutexLock(tls_lock);
	for(int i = 0; i < TLS_MAX_CONN; i++)
		if(conns[i] && conns[i]->fd == fd)
		{
			c = conns[i];
			break;
		}
	LWP_MutexUnlock(tls_lock);
	return c;
}

// takes fd's entry out of the table; NULL if it had none
static tls_conn *tls_take(int fd)
{
	if(fd < 0 || tls_lock == LWP_MUTEX_NULL)
		return NULL;
	tls_conn *c = NULL;
	LWP_MutexLock(tls_lock);
	for(int i = 0; i < TLS_MAX_CONN; i++)
		if(conns[i] && conns[i]->fd == fd)
		{
			c = conns[i];
			conns[i] = NULL;
			break;
		}
	LWP_MutexUnlock(tls_lock);
	return c;
}

static void tls_free_conn(tls_conn *c)
{
	if(!c)
		return;
	mbedtls_ssl_free(&c->ssl);
	free(c);
}

int tls_active(int fd)
{
	return tls_find(fd) != NULL;
}

/****************************************************************************
 * Sending and receiving under TLS (socket number in ctx)
 ***************************************************************************/

static int io_send(void *ctx, const unsigned char *buf, size_t len)
{
	int r = net_send((int)(intptr_t)ctx, buf, len, 0);
	if(r == -EAGAIN || r == 0 || r == -56) // -56: IOS buffers full, as in http.cpp
		return MBEDTLS_ERR_SSL_WANT_WRITE;
	if(r < 0)
		return MBEDTLS_ERR_NET_SEND_FAILED;
	return r;
}

static int io_recv(void *ctx, unsigned char *buf, size_t len)
{
	int r = net_recv((int)(intptr_t)ctx, buf, len, 0);
	if(r == -EAGAIN)
		return MBEDTLS_ERR_SSL_WANT_READ;
	if(r < 0) // also after net_shutdown, used to wake a waiting read
		return MBEDTLS_ERR_NET_RECV_FAILED;
	return r; // 0: the server closed the connection
}

/****************************************************************************
 * tls_connect
 ***************************************************************************/

int tls_connect(int fd, const char *host, int (*cancelled)(void))
{
	if(fd < 0 || !host)
		return TLS_ERR_SETUP;

	tls_make_lock();
	LWP_MutexLock(tls_lock);
	int ok = tls_start();
	LWP_MutexUnlock(tls_lock);
	if(ok != 0)
		return TLS_ERR_SETUP;

	tls_free_conn(tls_take(fd)); // a stale entry (see the rule at the top)

	tls_conn *c = calloc(1, sizeof(tls_conn));
	if(!c)
		return TLS_ERR_SETUP;
	c->fd = fd;
	mbedtls_ssl_init(&c->ssl);

	int ret = mbedtls_ssl_setup(&c->ssl, &conf); // ~22 KB of buffers
	if(ret == 0)
		ret = mbedtls_ssl_set_hostname(&c->ssl, host); // name sent to the server and checked in its certificate
	if(ret != 0)
	{
		tls_log_error("setup", ret);
		tls_free_conn(c);
		return TLS_ERR_SETUP;
	}
	mbedtls_ssl_set_bio(&c->ssl, (void *)(intptr_t)fd, io_send, io_recv, NULL);

	// non-blocking during the handshake, so B and the time limit work
	int flags = net_fcntl(fd, F_GETFL, 0);
	if(flags >= 0)
		net_fcntl(fd, F_SETFL, flags | IOS_O_NONBLOCK);

	u64 t0 = gettime();
	int result = TLS_OK;
	while((ret = mbedtls_ssl_handshake(&c->ssl)) != 0)
	{
		if(ret != MBEDTLS_ERR_SSL_WANT_READ && ret != MBEDTLS_ERR_SSL_WANT_WRITE)
		{
			tls_log_error(host, ret);
			result = TLS_ERR_HANDSHAKE;
			break;
		}
		if(cancelled && cancelled())
		{
			result = TLS_ERR_CANCEL;
			break;
		}
		if(ticks_to_millisecs(diff_ticks(t0, gettime())) > TLS_HANDSHAKE_MS)
		{
			printf("tls: %s: no answer in %d s\n", host, TLS_HANDSHAKE_MS / 1000);
			result = TLS_ERR_TIMEOUT;
			break;
		}
		usleep(2000);
	}

	if(flags >= 0)
		net_fcntl(fd, F_SETFL, flags);

	if(result == TLS_OK)
	{
		u32 v = mbedtls_ssl_get_verify_result(&c->ssl);
		printf("tls: %s: %s %s, %u ms\n", host, mbedtls_ssl_get_version(&c->ssl),
			mbedtls_ssl_get_ciphersuite(&c->ssl),
			(unsigned)ticks_to_millisecs(diff_ticks(t0, gettime())));
		if(v != 0)
		{
			char info[256];
			mbedtls_x509_crt_verify_info(info, sizeof(info), "", v);
			char *nl;
			while((nl = strchr(info, '\n'))) // one line in the log
				*nl = ';';
			printf("tls: %s: certificate not valid (%s): %s\n", host,
				tls_check_certs ? "refused" : "opened anyway", info);
			if(tls_check_certs)
				result = TLS_ERR_CERT;
		}
	}

	if(result != TLS_OK)
	{
		tls_free_conn(c);
		return result;
	}

	// into the table
	LWP_MutexLock(tls_lock);
	int i;
	for(i = 0; i < TLS_MAX_CONN; i++)
		if(!conns[i])
		{
			conns[i] = c;
			break;
		}
	LWP_MutexUnlock(tls_lock);
	if(i == TLS_MAX_CONN)
	{
		printf("tls: too many secure connections open\n");
		tls_free_conn(c);
		return TLS_ERR_SETUP;
	}
	return TLS_OK;
}

/****************************************************************************
 * wii_sock_*: net_send / net_recv / net_close, through TLS when needed
 ***************************************************************************/

int wii_sock_send(int fd, const void *buf, int len, int flags)
{
	tls_conn *c = tls_find(fd);
	if(!c)
		return net_send(fd, buf, len, flags);

	// all of it: MPlayer treats a short send of a request as an error
	int done = 0;
	while(done < len)
	{
		int r = mbedtls_ssl_write(&c->ssl, (const unsigned char *)buf + done, len - done);
		if(r > 0)
		{
			done += r;
			continue;
		}
		if(r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE)
			return done > 0 ? done : -EAGAIN; // non-blocking socket: the caller tries again
		tls_log_error("send", r);
		return -EIO;
	}
	return done;
}

int wii_sock_recv(int fd, void *buf, int len, int flags)
{
	tls_conn *c = tls_find(fd);
	if(!c)
		return net_recv(fd, buf, len, flags);

	for(;;)
	{
		int r = mbedtls_ssl_read(&c->ssl, (unsigned char *)buf, len);
		if(r >= 0)
			return r;
		if(r == MBEDTLS_ERR_SSL_PEER_CLOSE_NOTIFY || r == MBEDTLS_ERR_SSL_CONN_EOF)
			return 0; // the server ended the connection (many skip the TLS goodbye)
		if(r == MBEDTLS_ERR_SSL_WANT_READ || r == MBEDTLS_ERR_SSL_WANT_WRITE)
			return -EAGAIN;
#ifdef MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET
		if(r == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET)
			continue; // TLS 1.3: a ticket, not data
#endif
		if(r != MBEDTLS_ERR_NET_RECV_FAILED) // that one is a normal wake-up (net_shutdown)
			tls_log_error("receive", r);
		return -EIO;
	}
}

int wii_sock_close(int fd)
{
	tls_conn *c = tls_take(fd);
	if(c)
	{
		// polite goodbye, without waiting: the socket may already be shut
		int flags = net_fcntl(fd, F_GETFL, 0);
		if(flags >= 0)
			net_fcntl(fd, F_SETFL, flags | IOS_O_NONBLOCK);
		mbedtls_ssl_close_notify(&c->ssl);
		tls_free_conn(c);
	}
	return net_close(fd);
}

/****************************************************************************
 * AES-128-CBC for encrypted TV channels (fix268)
 ***************************************************************************/
void *tls_aes128_new(const unsigned char key[16])
{
	mbedtls_aes_context *ctx = malloc(sizeof(mbedtls_aes_context));
	if(!ctx)
		return NULL;
	mbedtls_aes_init(ctx);
	if(mbedtls_aes_setkey_dec(ctx, key, 128) != 0)
	{
		mbedtls_aes_free(ctx);
		free(ctx);
		return NULL;
	}
	return ctx;
}

int tls_aes128_cbc_decrypt(void *ctx, unsigned char iv[16], const unsigned char *in, unsigned char *out, int len)
{
	if(!ctx || len < 0 || (len & 15))
		return -1;
	if(len == 0)
		return 0;
	return mbedtls_aes_crypt_cbc((mbedtls_aes_context *)ctx, MBEDTLS_AES_DECRYPT, len, iv, in, out);
}

void tls_aes128_free(void *ctx)
{
	if(!ctx)
		return;
	mbedtls_aes_free((mbedtls_aes_context *)ctx);
	free(ctx);
}
