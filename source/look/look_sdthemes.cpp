/****************************************************************************
 * WiiMC+ new look: themes on the SD (docs/themes/theme.xml, docs/LOOK.md)
 *
 * A theme is a folder <app folder>/themes/<folder>/ with a theme.xml in it
 * (English names, user 21/11; it was temi/<folder>/tema.xml with Italian names).
 * Settings > Theme lists them after the built-in ones (the setting themeSd
 * keeps the folder). A theme may have variants (user 26/11: the colours of
 * the old WiiMC): <variant name="Blue"> with its own <colors> and <images>
 * over the theme's; the list shows each as a theme ("WiiMC Classic Blue"),
 * themeSd keeps "folder/Blue". Read now: the name, the colours (#rrggbb or
 * #rrggbbaa), the logo, the background picture, the corners of the rows
 * (<sizes radius>) and the pictures of the folder named as ours
 * (look_images.h). The structure must be "modern" (the only one so far);
 * the other parts of the file (other sizes, animations, players) are
 * written in the log as not used yet. A colour that is missing or not
 * valid keeps the colour of the built-in theme under it (Default).
 ***************************************************************************/

#include <gccore.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <sys/stat.h>
#include <mxml.h>

#include "wiimc.h"     // appPath
#include "look.h"
#include "look_sdthemes.h"
#include "look_logo.h"
#include "look_images.h" // the pictures and the background of the folder

#define TEMA_MAX (32 * 1024) // a theme.xml is small; bigger: not read

// the colours of theme.xml, in the order of struct LookColors
static const char *colorNames[] = {
	"background", "bar", "barLine", "row", "rowAlt", "selection", "selectionRing",
	"text", "text2", "accent", "panel", "track", "fill", "logo1", "logo2", "bottomBar",
	// 26/11: one job each (look_roles.h); not given: the colour it came from
	"popup", "popupLine", "button", "buttonRing", "areaOn", "roundButton", "key", "keyOn", "field",
	// 27/11: the pills
	"pill", "pillAlt", "pillRing", "pillOn", "pillRingOn",
	"roundOn", "mainRing", "mainRingOn", "capsule", "panelRing", "buttonAlt", "roundBg", "nextStrip", "nextRing", "stripHover"
};


// a theme of the list: "folder" or "folder/variant"
static void SplitSpec(const char *spec, char *folder, int folderLen, const char **variant)
{
	const char *slash = strchr(spec, '/');
	int n = slash ? (int)(slash - spec) : (int)strlen(spec);
	snprintf(folder, folderLen, "%.*s", n, spec);
	*variant = slash ? slash + 1 : NULL;
}

static void ThemeFile(const char *folder, char *path, int len)
{
	snprintf(path, len, "%s/themes/%s/theme.xml", appPath, folder);
}

// a part right under <theme> or <variant> (not the ones of the variants)
static mxml_node_t *Part(mxml_node_t *parent, const char *name)
{
	return parent ? mxmlFindElement(parent, parent, name, NULL, NULL, MXML_DESCEND_FIRST) : NULL;
}

// the theme.xml of a folder, read; *tema its <theme> (NULL: not a theme)
static mxml_node_t *ReadTheme(const char *folder, mxml_node_t **tema, bool say)
{
	*tema = NULL;
	char path[1200];
	ThemeFile(folder, path, sizeof(path));
	FILE *f = fopen(path, "rb");
	if(!f)
	{
		if(say) printf("theme: %s: not found\n", path);
		return NULL;
	}
	char *buf = (char *)malloc(TEMA_MAX + 1);
	int len = buf ? (int)fread(buf, 1, TEMA_MAX + 1, f) : 0;
	fclose(f);
	if(!buf || len <= 0 || len > TEMA_MAX)
	{
		if(say) printf("theme: %s: %s\n", path, !buf ? "no memory" : len <= 0 ? "empty" : "too big (more than 32 KB)");
		free(buf);
		return NULL;
	}
	buf[len] = 0;
	mxml_node_t *xml = mxmlLoadString(NULL, buf, MXML_OPAQUE_CALLBACK);
	free(buf);
	*tema = xml ? mxmlFindElement(xml, xml, "theme", NULL, NULL, MXML_DESCEND) : NULL;
	if(!*tema && say)
		printf("theme: %s: not a theme.xml (no <theme>)\n", path);
	return xml;
}

// the variant of that name, or NULL
static mxml_node_t *Variant(mxml_node_t *tema, const char *name)
{
	for(mxml_node_t *v = Part(tema, "variant"); v && name; v = mxmlFindElement(v, tema, "variant", NULL, NULL, MXML_NO_DESCEND))
	{
		const char *vn = mxmlElementGetAttr(v, "name");
		if(vn && strcmp(vn, name) == 0)
			return v;
	}
	return NULL;
}

// the colours of a <colors> into c; how many set, *bad how many not valid,
// *given (if not NULL) a bit for each colour given
static int ReadColours(mxml_node_t *n, GXColor *c, int *bad, bool say, unsigned long long *given = NULL)
{
	int set = 0;
	for(int i = 0; n && i < LOOK_COLOR_COUNT && i < (int)(sizeof(colorNames) / sizeof(colorNames[0])); i++)
	{
		const char *v = mxmlElementGetAttr(n, colorNames[i]);
		if(!v)
			continue;
		GXColor c2;
		u8 dir;
		if(LookParseColour(v, &c[i], &c2, &dir))
		{
			if(c == (GXColor *)&look) // the colours in use: its fading too
			{
				lookGrad[i] = c2;
				lookGradDir[i] = dir;
			}
			set++;
			if(given)
				*given |= 1ull << i;
		}
		else
		{
			(*bad)++;
			if(say) printf("theme: colour %s=\"%s\" is not #rrggbb, #rrggbbaa or two of them: kept the default\n", colorNames[i], v);
		}
	}
	return set;
}

// "Name" or "Name Variant" (the theme's name, or the folder)
static void Title(mxml_node_t *tema, const char *folder, const char *variant, char *title, int titleLen)
{
	if(!title || titleLen <= 0)
		return;
	const char *name = tema ? mxmlElementGetAttr(tema, "name") : NULL;
	if(!name || !name[0])
		name = folder;
	if(variant)
		snprintf(title, titleLen, "%s %s", name, variant);
	else
		snprintf(title, titleLen, "%s", name);
}

int LookSdThemeList(char names[][LOOK_SDTHEME_NAME], int max)
{
	char dirPath[1100];
	snprintf(dirPath, sizeof(dirPath), "%s/themes", appPath);
	DIR *d = appPath[0] ? opendir(dirPath) : NULL;
	if(!d)
		return 0;
	int n = 0;
	struct dirent *e;
	while(n < max && (e = readdir(d)) != NULL)
	{
		if(e->d_name[0] == '.' || strlen(e->d_name) >= LOOK_SDTHEME_NAME || strchr(e->d_name, '/'))
			continue;
		char path[1200];
		struct stat st;
		ThemeFile(e->d_name, path, sizeof(path));
		if(stat(path, &st) != 0 || st.st_size <= 0)
			continue;
		snprintf(names[n++], LOOK_SDTHEME_NAME, "%s", e->d_name);
	}
	closedir(d);
	// in alphabetical order, as the user sees them in Settings
	for(int i = 1; i < n; i++)
		for(int j = i; j > 0 && strcasecmp(names[j - 1], names[j]) > 0; j--)
		{
			char t[LOOK_SDTHEME_NAME];
			strcpy(t, names[j]); strcpy(names[j], names[j - 1]); strcpy(names[j - 1], t);
		}
	// each theme followed by its variants, in the order of its theme.xml
	for(int i = 0; i < n; i++)
	{
		if(strchr(names[i], '/'))
			continue; // a variant just added
		char folder[LOOK_SDTHEME_NAME];
		snprintf(folder, sizeof(folder), "%s", names[i]);
		mxml_node_t *tema, *xml = ReadTheme(folder, &tema, false);
		int at = i + 1;
		for(mxml_node_t *v = Part(tema, "variant"); v && n < max; v = mxmlFindElement(v, tema, "variant", NULL, NULL, MXML_NO_DESCEND))
		{
			const char *vn = mxmlElementGetAttr(v, "name");
			if(!vn || !vn[0] || strchr(vn, '/') || strlen(folder) + 1 + strlen(vn) >= LOOK_SDTHEME_NAME)
				continue;
			for(int k = n; k > at; k--)
				strcpy(names[k], names[k - 1]);
			snprintf(names[at], LOOK_SDTHEME_NAME, "%s/%s", folder, vn);
			at++;
			n++;
		}
		if(xml)
			mxmlDelete(xml);
	}
	return n;
}

bool LookSdThemeLoad(const char *spec, char *title, int titleLen)
{
	char folder[LOOK_SDTHEME_NAME];
	const char *variant;
	SplitSpec(spec, folder, sizeof(folder), &variant);
	Title(NULL, folder, variant, title, titleLen);
	mxml_node_t *tema, *xml = ReadTheme(folder, &tema, true);
	if(!tema)
	{
		if(xml) mxmlDelete(xml);
		return false;
	}
	mxml_node_t *var = Variant(tema, variant);
	if(variant && !var)
		printf("theme: %s has no variant \"%s\": the theme is used\n", folder, variant);
	Title(tema, folder, var ? variant : NULL, title, titleLen);

	mxml_node_t *n = Part(tema, "structure");
	const char *structure = n ? mxmlElementGetAttr(n, "name") : NULL;
	if(structure && strcmp(structure, "modern") != 0)
		printf("theme: structure \"%s\" does not exist yet: \"modern\" is used\n", structure);
	const char *topBar = n ? mxmlElementGetAttr(n, "topBar") : NULL;
	lookTopBarHidden = topBar && strcmp(topBar, "none") == 0;
	// noteBox: the boxes of the notes (the help of a setting, the radio of
	// Non-stop music): "ring" (default), "flat" (one colour, the strip's),
	// "stripe" (flat with the accent on the left); noteOpacity in % for the
	// last two (WiiMC Classic: flat 40, user 28/11 on a CRT)
	const char *noteBox = n ? mxmlElementGetAttr(n, "noteBox") : NULL;
	const char *noteOp = n ? mxmlElementGetAttr(n, "noteOpacity") : NULL;
	lookNoteStyle = !noteBox ? 0 : strcmp(noteBox, "flat") == 0 ? 1 : strcmp(noteBox, "stripe") == 0 ? 2 : 0;
	lookNoteAlpha = 255;
	if(noteOp && atoi(noteOp) > 0 && atoi(noteOp) <= 100)
		lookNoteAlpha = atoi(noteOp) * 255 / 100;

	// the colours: the theme's, then the variant's over them
	int bad = 0;
	unsigned long long given = 0;
	int set = ReadColours(Part(tema, "colors"), (GXColor *)&look, &bad, true, &given);
	set += ReadColours(Part(var, "colors"), (GXColor *)&look, &bad, true, &given);
	LookDeriveColours((GXColor *)&look, given); // popup as its bar if it gives no popup...

	// the pictures: logo (user 25/11) and background, files of the theme's
	// folder; the variant's one if it gives it
	mxml_node_t *im = Part(tema, "images"), *vim = Part(var, "images");
	const char *logo = vim && mxmlElementGetAttr(vim, "logo") ? mxmlElementGetAttr(vim, "logo") : im ? mxmlElementGetAttr(im, "logo") : NULL;
	const char *bgFile = vim && mxmlElementGetAttr(vim, "background") ? mxmlElementGetAttr(vim, "background") : im ? mxmlElementGetAttr(im, "background") : NULL;
	const char *logoSize = vim && mxmlElementGetAttr(vim, "logoSize") ? mxmlElementGetAttr(vim, "logoSize") : im ? mxmlElementGetAttr(im, "logoSize") : NULL;
	LookLogoSize(logoSize && logoSize[0] ? atoi(logoSize) : 100);
	if(logo && logo[0] && !strchr(logo, '/') && !strstr(logo, ".."))
	{
		char logoPath[1200];
		snprintf(logoPath, sizeof(logoPath), "%s/themes/%s/%s", appPath, folder, logo);
		LookLogoUse(logoPath);
	}
	else if(logo && logo[0])
		printf("theme: logo \"%s\": only a file of the theme's folder\n", logo);
	if(bgFile && bgFile[0] && !strchr(bgFile, '/') && !strstr(bgFile, ".."))
	{
		char bgPath[1200];
		snprintf(bgPath, sizeof(bgPath), "%s/themes/%s/%s", appPath, folder, bgFile);
		LookBackgroundUse(bgPath);
	}
	else if(bgFile && bgFile[0])
		printf("theme: background \"%s\": only a file of the theme's folder\n", bgFile);

	// the pictures of the folder named as ours (area_video.png...): look_images.h
	char dirPath[1200];
	snprintf(dirPath, sizeof(dirPath), "%s/themes/%s", appPath, folder);
	LookImagesUse(dirPath);

	// the sizes: only the corners of the rows for now (radius="0": square, as
	// the lists of the old WiiMC, 26/11)
	n = Part(tema, "sizes");
	const char *radius = n ? mxmlElementGetAttr(n, "radius") : NULL;
	if(radius && radius[0])
	{
		int r = atoi(radius);
		lookRowRadius = r < 0 ? 0 : (r > 30 ? 30 : r);
	}
	if(n && (mxmlElementGetAttr(n, "margin") || mxmlElementGetAttr(n, "text") || mxmlElementGetAttr(n, "row")))
		printf("theme: <sizes> only radius is used for now\n");

	static const char *later[] = { "animations", "player", "volume" };
	for(unsigned i = 0; i < sizeof(later) / sizeof(later[0]); i++)
		if(Part(tema, later[i]))
			printf("theme: <%s> not used yet\n", later[i]);

	char path[1200];
	ThemeFile(folder, path, sizeof(path));
	printf("theme: \"%s\" from %s: %d colours%s\n", title && titleLen > 0 ? title : folder, path, set,
		bad ? " (some not valid)" : "");
	mxmlDelete(xml);
	return true;
}

// the colours of a theme of the SD into out (what it does not give stays as
// out was: the caller fills it with the default first); the screen untouched
// (the list of the themes, user 26/11)
bool LookSdThemeColours(const char *spec, GXColor out[], char *title, int titleLen)
{
	char folder[LOOK_SDTHEME_NAME];
	const char *variant;
	SplitSpec(spec, folder, sizeof(folder), &variant);
	Title(NULL, folder, variant, title, titleLen);
	mxml_node_t *tema, *xml = ReadTheme(folder, &tema, false);
	if(!tema)
	{
		if(xml) mxmlDelete(xml);
		return false;
	}
	mxml_node_t *var = Variant(tema, variant);
	Title(tema, folder, var ? variant : NULL, title, titleLen);
	int bad = 0;
	unsigned long long given = 0;
	ReadColours(Part(tema, "colors"), out, &bad, false, &given);
	ReadColours(Part(var, "colors"), out, &bad, false, &given);
	LookDeriveColours(out, given);
	mxmlDelete(xml);
	return true;
}
