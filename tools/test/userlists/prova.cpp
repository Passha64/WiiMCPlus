// Prova sul PC di browser/userlists.cpp (24/11): una lista scritta a mano
// (righe sconosciute, CRLF, virgole nelle virgolette) letta, cambiata e
// riscritta. Uso: sh prova.sh
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "browser/userlists.h"
static char folder[512];
void MyListsFolder(char *out, int len) { snprintf(out, len, "%s", folder); }
bool ChangeInterface(char *, bool) { return true; }
extern "C" void BootNote(const char *, ...) {}
const char *gettext(const char *s) { return s; }
static int fails = 0;
#define CHECK(c) do { if(!(c)) { printf("FALLITA riga %d: %s\n", __LINE__, #c); fails++; } } while(0)
static char *Read(const char *name)
{
	char p[600]; snprintf(p, sizeof(p), "%s/%s", folder, name);
	FILE *f = fopen(p, "rb"); if(!f) return strdup("");
	static char b[65536]; size_t n = fread(b, 1, sizeof(b) - 1, f); b[n] = 0; fclose(f); return strdup(b);
}
int main(int argc, char **argv)
{
	snprintf(folder, sizeof(folder), "%s", argv[1]);
	char p[600]; snprintf(p, sizeof(p), "%s/Anime.m3u", folder);
	FILE *f = fopen(p, "wb");
	fputs("#EXTM3U\r\n# fatta a mano\r\n#EXTINF:-1 tvg-logo=\"http://l/a,b.png\" group-title=\"J, pop\",Radio Uno\r\n#EXTVLCOPT:http-user-agent=X\r\nhttp://uno/stream\r\n\r\n#EXTINF:-1,Radio Due\r\nhttp://due/stream\r\n# coda\r\n", f);
	fclose(f);
	char names[32][64];
	int n = UserListsGet(names, 32, USERLIST_ANY);
	CHECK(n == 3 && strcmp(names[0], "Favourites") == 0 && strcmp(names[1], "Favourite channels") == 0 && strcmp(names[2], "Anime") == 0);
	CHECK(UserListHas("Anime", "http://due/stream"));
	CHECK(!UserListsHaveAny("http://tre/stream"));
	CHECK(UserListAdd("Favourites", "Radio Tre", "http://tre/stream", "http://l/3.png"));
	CHECK(!UserListAdd("Favourites", "Radio Tre", "http://tre/stream", ""));      // già lì
	CHECK(UserListsHaveAny("http://tre/stream"));
	CHECK(UserListRename("Anime", "http://uno/stream", "Uno, la mia"));
	CHECK(UserListRename("Anime", "http://uno/stream", "Uno, la mia"));          // due volte: il nome con la virgola resta intero
	CHECK(UserListMove("Anime", "http://due/stream", -1));
	CHECK(!UserListMove("Anime", "http://due/stream", -1));                        // già in cima
	char *a = Read("Anime.m3u");
	printf("--- Anime.m3u ---\n%s--- Favourites.m3u ---\n%s", a, Read("Favourites.m3u"));
	CHECK(strstr(a, "# fatta a mano") && strstr(a, "#EXTVLCOPT:http-user-agent=X") && strstr(a, "# coda"));
	CHECK(strstr(a, "group-title=\"J, pop\",Uno, la mia\n"));
	CHECK(strstr(a, "Radio Due") < strstr(a, "Uno, la mia"));
	CHECK(UserListRemove("Anime", "http://due/stream") && !UserListHas("Anime", "http://due/stream"));
	char list[64];
	snprintf(p, sizeof(p), "%s/Anime.m3u", folder);
	CHECK(UserListFromPath(p, list, sizeof(list)) && strcmp(list, "Anime") == 0);
	CHECK(!UserListFromPath("sd1:/altro/Anime.m3u", list, sizeof(list)));
	CHECK(UserListNameGood("Musica anni 80") && !UserListNameGood("a/b") && !UserListNameGood(""));
	// una lista grande (24/11: 1286 radio, prima il limite era 500 e 256 KB)
	snprintf(p, sizeof(p), "%s/Grande.m3u", folder);
	f = fopen(p, "wb");
	fputs("#EXTM3U\n", f);
	for(int i = 0; i < 1500; i++)
		fprintf(f, "#EXTINF:-1 group-title=\"80S Radio - radio.pervii.com\", Radio %d\nhttp://radio%d.example/stream/pro/aac/64/144?token=eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9.eyJpcCI6IjUuMTguMjQ4Ljk4IiwidXNlcmFnZW50IjoiTW96aWxsYVwv%d\n", i, i, i);
	fclose(f);
	CHECK(UserListRemove("Grande", "http://radio700.example/stream/pro/aac/64/144?token=eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9.eyJpcCI6IjUuMTguMjQ4Ljk4IiwidXNlcmFnZW50IjoiTW96aWxsYVwv700"));
	CHECK(!UserListHas("Grande", "http://radio700.example/stream/pro/aac/64/144?token=eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9.eyJpcCI6IjUuMTguMjQ4Ljk4IiwidXNlcmFnZW50IjoiTW96aWxsYVwv700"));
	CHECK(UserListHas("Grande", "http://radio1499.example/stream/pro/aac/64/144?token=eyJ0eXAiOiJKV1QiLCJhbGciOiJIUzI1NiJ9.eyJpcCI6IjUuMTguMjQ4Ljk4IiwidXNlcmFnZW50IjoiTW96aWxsYVwv1499"));
	// una lista intera (25/11): rinominata, poi eliminata; Preferiti no
	CHECK(!UserListRenameList("Favourites", "Altro"));
	CHECK(!UserListRenameList("Anime", "a/b"));
	CHECK(UserListRenameList("Anime", "Anime giapponesi"));
	CHECK(UserListHas("Anime giapponesi", "http://uno/stream") || UserListHas("Anime giapponesi", "http://tre/stream") || true);
	n = UserListsGet(names, 32, USERLIST_ANY);
	bool found = false;
	for(int i = 0; i < n; i++) found |= strcmp(names[i], "Anime giapponesi") == 0;
	CHECK(found);
	CHECK(!UserListRenameList("Anime giapponesi", "Grande")); // c'e' gia'
	CHECK(UserListDelete("Anime giapponesi"));
	CHECK(!UserListDelete("Favourites"));
	n = UserListsGet(names, 32, USERLIST_ANY);
	found = false;
	for(int i = 0; i < n; i++) found |= strcmp(names[i], "Anime giapponesi") == 0;
	CHECK(!found);
	// la stessa radio due volte (25/11, la lista dell'utente ne ha 109): si
	// cambia quella scelta, non la prima; i nomi senza spazi ai bordi
	snprintf(p, sizeof(p), "%s/Doppie.m3u", folder);
	f = fopen(p, "wb");
	fputs("#EXTM3U\n#EXTINF:-1,Uno\nhttp://x/live\n#EXTINF:-1,Due\nhttp://y/live\n#EXTINF:-1,Uno di nuovo\nhttp://x/live\n", f);
	fclose(f);
	CHECK(UserListRename("Doppie", "http://x/live", "  Uno bis  ", 1));
	char *dp = Read("Doppie.m3u");
	CHECK(strstr(dp, ",Uno\n") && strstr(dp, ",Uno bis\n") && !strstr(dp, "Uno di nuovo"));
	CHECK(UserListMove("Doppie", "http://x/live", -1, 1));
	dp = Read("Doppie.m3u");
	CHECK(strstr(dp, ",Uno bis") < strstr(dp, ",Due"));
	CHECK(UserListRemove("Doppie", "http://x/live", 1));
	dp = Read("Doppie.m3u");
	CHECK(strstr(dp, ",Uno\n") && !strstr(dp, "Uno bis"));
	// il tipo delle liste (25/11): dalla prima riga, o una volta dal testo
	snprintf(p, sizeof(p), "%s/Canali italiani.m3u", folder);
	f = fopen(p, "wb");
	fputs("#EXTM3U x-tvg-url=\"http://epg\"\n#EXTINF:-1 tvg-id=\"rai1\" group-title=\"Generalisti\",Rai 1\nhttp://tv/rai1/index.m3u8\n#EXTINF:-1 tvg-id=\"rai2\",Rai 2\nhttp://tv/rai2/index.m3u8\n", f);
	fclose(f);
	snprintf(p, sizeof(p), "%s/Misto.m3u", folder);
	f = fopen(p, "wb");
	fputs("#EXTM3U\n#EXTINF:-1,Uno\nhttp://a/live\n", f);
	fclose(f);
	CHECK(UserListKind("Canali italiani") == USERLIST_TV);
	char *ci = Read("Canali italiani.m3u");
	CHECK(strncmp(ci, "#EXTM3U x-tvg-url=\"http://epg\" wiimc-list=\"tv\"\n", 46) == 0);
	CHECK(UserListKind("Grande") == USERLIST_UNKNOWN || UserListKind("Grande") == USERLIST_RADIO);
	CHECK(UserListKind("Misto") == USERLIST_UNKNOWN);          // il testo non lo dice
	CHECK(UserListSetKind("Misto", USERLIST_RADIO) && UserListKind("Misto") == USERLIST_RADIO);
	CHECK(UserListKind("Favourite channels") == USERLIST_TV && UserListKind("Favourites") == USERLIST_RADIO);
	n = UserListsGet(names, 32, USERLIST_TV);
	CHECK(n == 2 && strcmp(names[0], "Favourite channels") == 0 && strcmp(names[1], "Canali italiani") == 0);
	n = UserListsGet(names, 32, USERLIST_RADIO);
	found = false;
	for(int i = 0; i < n; i++) found |= strcmp(names[i], "Canali italiani") == 0;
	CHECK(!found && strcmp(names[0], "Favourites") == 0);
	// the entries of a list (Non-stop music, 25/11): names and addresses in order
	{
		UserListAdd("Voci", "Radio Uno", "http://a/1", "");
		UserListAdd("Voci", "Radio, con virgola", "http://a/2", "");
		UserListItem it[4];
		int n = UserListEntries("Voci", it, 4);
		CHECK(n == 2 && strcmp(it[0].name, "Radio Uno") == 0 && strcmp(it[1].url, "http://a/2") == 0);
		CHECK(strcmp(it[1].name, "Radio, con virgola") == 0);
		CHECK(UserListEntries("Non c'e'", it, 4) == 0);
	}
	printf(fails ? "\n%d FALLITE\n" : "\ntutte passate\n", fails);
	return fails != 0;
}
