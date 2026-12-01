/*
 * Safe saving on the PC: every power-cut case of docs/SAFE-SAVING.md on
 * source/utils/safesave.c, in a temporary folder.
 * sh tools/test/safesave/prova.sh
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>

#include "../../../source/utils/safesave.h"

extern int safesave_cut_at;

static char dir[256];
static int failures = 0, checks = 0;

static const char OLD[] = "<?xml version=\"1.0\"?>\n<file version=\"1.0.0\">\n<setting name=\"volume\" value=\"OLD\"/>\n</file>\n";
static const char NEW[] = "<?xml version=\"1.0\"?>\n<file version=\"1.0.0\">\n<setting name=\"volume\" value=\"NEW\"/>\n</file>\n";

static void P(char *out, const char *name) { snprintf(out, 512, "%s/%s", dir, name); }

static void Put(const char *name, const char *data, size_t size)
{
	char p[512]; P(p, name);
	FILE *f = fopen(p, "wb"); fwrite(data, 1, size, f); fclose(f);
}

static int Has(const char *name) { char p[512]; struct stat st; P(p, name); return stat(p, &st) == 0; }

static void Clean()
{
	const char *n[] = { "settings.xml", "settings.xml.tmp", "settings.xml.bak",
		"restore_points", "restore_points.tmp", "restore_points.bak", NULL };
	char p[512];
	for(int i = 0; n[i]; i++) { P(p, n[i]); remove(p); }
}

static void Check(const char *what, int ok)
{
	checks++;
	if(!ok) { failures++; printf("  FAIL %s\n", what); }
}

// what a start reads: which copy and old or new content
static void Expect(const char *title, SafeFrom from, const char *value)
{
	char p[512], buf[4096];
	SafeFrom got;
	P(p, "settings.xml");
	size_t n = SafeLoadFile(buf, sizeof(buf), p, &got);
	printf("%s -> %s, %s\n", title, SafeFromName(got), n ? (strstr(buf, "OLD") ? "OLD" : "NEW") : "-");
	Check(title, got == from && (value == NULL ? n == 0 : strstr(buf, value) != NULL));
}

static int Save(int cut)
{
	char p[512]; P(p, "settings.xml");
	safesave_cut_at = cut;
	return SafeWriteFile(p, NEW, strlen(NEW));
}

int main(void)
{
	snprintf(dir, sizeof(dir), "/tmp/safesave-%d", (int)getpid());
	mkdir(dir, 0777);

	// a normal save, the first and the next
	Clean();
	Check("first save", Save(0));
	Expect("first save", SAFE_FROM_FILE, "NEW");
	Check("no .tmp after a save", !Has("settings.xml.tmp"));
	Clean(); Put("settings.xml", OLD, strlen(OLD));
	Check("save over an old file", Save(0));
	Expect("save over an old file", SAFE_FROM_FILE, "NEW");
	{
		char p[512], buf[4096]; P(p, "settings.xml.bak");
		FILE *f = fopen(p, "rb"); size_t n = f ? fread(buf, 1, sizeof(buf) - 1, f) : 0; if(f) fclose(f); buf[n] = 0;
		Check("old file kept as .bak", n && strstr(buf, "OLD"));
	}

	// a cut after each step, with an old good file
	const char *t[] = { "", "cut while .tmp is written", "cut with .tmp complete",
		"cut after the old .bak was removed", "cut after the file became .bak" };
	SafeFrom f[] = { 0, SAFE_FROM_FILE, SAFE_FROM_FILE, SAFE_FROM_FILE, SAFE_FROM_TMP };
	const char *v[] = { 0, "OLD", "OLD", "OLD", "NEW" };
	for(int cut = 1; cut <= 4; cut++)
	{
		Clean(); Put("settings.xml", OLD, strlen(OLD)); Put("settings.xml.bak", OLD, strlen(OLD));
		Check(t[cut], !Save(cut));
		Expect(t[cut], f[cut], v[cut]);
		if(cut == 4)
			Check(".tmp renamed to the file", Has("settings.xml") && !Has("settings.xml.tmp"));
		// and the next save works from there
		Check("next save after the cut", Save(0));
		Expect("next save after the cut", SAFE_FROM_FILE, "NEW");
	}

	// a damaged file (written by an old version, cut)
	Clean(); Put("settings.xml", OLD, 30); Put("settings.xml.bak", OLD, strlen(OLD));
	Expect("damaged file, .bak there", SAFE_FROM_BAK, "OLD");
	Check("save over a damaged file", Save(0));
	{
		char p[512], buf[4096]; P(p, "settings.xml.bak");
		FILE *fp = fopen(p, "rb"); size_t n = fp ? fread(buf, 1, sizeof(buf) - 1, fp) : 0; if(fp) fclose(fp); buf[n] = 0;
		Check("the good .bak is not replaced by the damaged file", n == strlen(OLD));
	}
	Clean(); Put("settings.xml", OLD, 30);
	Expect("damaged file, nothing else", SAFE_FROM_NONE, NULL);
	Clean(); Put("settings.xml", "", 0);
	Expect("empty file", SAFE_FROM_NONE, NULL);

	// the first save ever, cut
	Clean();
	Check("first save cut", !Save(1));
	Expect("first save cut while writing", SAFE_FROM_NONE, NULL);

	// a cut file with a complete .tmp and a .bak: the .tmp is newer
	Clean(); Put("settings.xml", NEW, 20); Put("settings.xml.tmp", NEW, strlen(NEW)); Put("settings.xml.bak", OLD, strlen(OLD));
	Expect("damaged file, .tmp and .bak", SAFE_FROM_TMP, "NEW");

	// a half .tmp is never used
	Clean(); Put("settings.xml.tmp", NEW, 40); Put("settings.xml.bak", OLD, strlen(OLD));
	Expect("half .tmp and .bak", SAFE_FROM_BAK, "OLD");

	// restore_points: empty is good, a cut line is not
	{
		char p[512], buf[256]; SafeFrom got;
		Clean(); P(p, "restore_points");
		Check("restore points saved", SafeWriteFile(p, "a.avi\t12\n", 9));
		Check("restore points read", SafeLoadFile(buf, sizeof(buf), p, &got) == 9 && got == SAFE_FROM_FILE);
		Check("empty restore points saved", SafeWriteFile(p, "", 0));
		Check("empty restore points read", SafeLoadFile(buf, sizeof(buf), p, &got) == 0 && got == SAFE_FROM_FILE);
		Clean(); Put("restore_points", "a.avi\t1", 7); Put("restore_points.bak", "b.avi\t5\n", 8);
		Check("cut restore points -> .bak", SafeLoadFile(buf, sizeof(buf), p, &got) == 8 && got == SAFE_FROM_BAK);
	}

	// too big for the buffer: not taken
	{
		char p[512], buf[16]; SafeFrom got;
		Clean(); Put("settings.xml", OLD, strlen(OLD)); P(p, "settings.xml");
		Check("too big", SafeLoadFile(buf, sizeof(buf), p, &got) == 0 && got == SAFE_FROM_NONE);
	}

	Clean(); rmdir(dir);
	printf("\n%d checks, %d failed: %s\n", checks, failures, failures ? "FALLITA" : "PASSATA");
	return failures != 0;
}
