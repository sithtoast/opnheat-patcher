/* Self-test for heatlink.c's and games.c's pure parts: link decoding, the strict address check,
 * the GameSpyMgr.dll and UT3.exe patches, Steam's library files, and the ini edits.
 * ./launcher/test.sh builds and runs it (on Windows, WSL or Wine).
 *
 *   heatlink_test [path\to\GameSpyMgr.dll]   also patches a real copy in memory (never on disk)
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "heatlink.h"
#include "games.h"

static int failed;

static void check(int ok, const char *what)
{
    if (!ok) { printf("FAIL: %s\n", what); failed++; }
}

static void addr(const char *in, int want)
{
    char out[32], what[96];
    sprintf(what, "address \"%s\" should be %s", in, want ? "valid" : "refused");
    check(HeatValidAddr(in, out, sizeof out) == want, what);
    if (want) check(!strcmp(out, in), "address copied");
}

/* A fake DLL: the three host names, NUL-terminated, among other bytes. */
static long fake(unsigned char *buf, int twice)
{
    static const char *names[] = { "%s.available.gamespy.com", "%s.master.gamespy.com", "%s.ms%d.gamespy.com" };
    long n = 0;
    int i;
    memset(buf, 0xCC, 512);
    for (i = 0; i < 3; i++) {
        n += 17;
        strcpy((char *)buf + n, names[i]);
        n += (long)strlen(names[i]) + 1;
    }
    if (twice) { strcpy((char *)buf + n + 5, names[1]); n += 5 + (long)strlen(names[1]) + 1; }
    return n + 17;
}

static char *dup(const char *s) { char *d = (char *)malloc(strlen(s) + 1); strcpy(d, s); return d; }

static void games_tests(void)
{
    char libs[8][MAX_PATH], v[MAX_PATH], *t;
    unsigned char exe[200];
    unsigned char from[17], to[17];
    int i, n;

    /* Steam's library list, new and old formats; the app manifest's install folder. */
    n = VdfLibraries("\"libraryfolders\"\n{\n\t\"0\"\n\t{\n\t\t\"path\"\t\t\"C:\\\\Program Files (x86)\\\\Steam\"\n"
                     "\t\t\"label\"\t\t\"\"\n\t}\n\t\"1\"\n\t{\n\t\t\"path\"\t\t\"D:\\\\SteamLibrary\"\n\t}\n}\n", libs, 8);
    check(n == 2 && !strcmp(libs[0], "C:\\Program Files (x86)\\Steam") && !strcmp(libs[1], "D:\\SteamLibrary"), "vdf: new format");
    n = VdfLibraries("\"LibraryFolders\"\n{\n\t\"TimeNextStatsReport\"\t\t\"1600000000\"\n\t\"1\"\t\t\"E:\\\\Games\\\\Steam\"\n}\n", libs, 8);
    check(n == 1 && !strcmp(libs[0], "E:\\Games\\Steam"), "vdf: old format");
    check(VdfValue("\"AppState\"\n{\n\t\"appid\"\t\t\"13210\"\n\t\"installdir\"\t\t\"Unreal Tournament 3\"\n}", "installdir", v, sizeof v) &&
          !strcmp(v, "Unreal Tournament 3"), "acf: installdir");

    /* UT3's name: 5 copies in, ours (shorter, NUL-padded) out, and back. */
    memset(exe, 0x41, sizeof exe);
    memset(from, 0, sizeof from); memcpy(from, "u3.epicgames.com", 16);
    memset(to, 0, sizeof to); memcpy(to, "u3.opnheat.net", 14);
    for (i = 0; i < 5; i++) memcpy(exe + 10 + i * 36, from, 17);
    check(PatchCount(exe, sizeof exe, from, 17) == 5, "ut3: five copies found");
    check(PatchReplace(exe, sizeof exe, from, to, 17) == 5 && PatchCount(exe, sizeof exe, to, 17) == 5 &&
          PatchCount(exe, sizeof exe, from, 17) == 0, "ut3: all five swapped");
    check(PatchReplace(exe, sizeof exe, to, from, 17) == 5 && PatchCount(exe, sizeof exe, from, 17) == 5, "ut3: and back");

    /* UT2004: ours goes after the masters already listed; Undo removes only ours. */
    t = dup("[Engine.Engine]\r\nX=1\r\n[IpDrv.MasterServerLink]\r\nLANPort=11777\r\n"
            "MasterServerList=(Address=\"ut2004master.333networks.com\",Port=28902)\r\nLANServerPort=10777\r\n\r\n[Next]\r\nY=2\r\n");
    check(!IniHas(t, "IpDrv.MasterServerLink", "utmaster.opnheat.net"), "ue2: not there yet");
    check(IniInsert(&t, "IpDrv.MasterServerLink", "MasterServerList", "MasterServerList=(Address=\"utmaster.opnheat.net\",Port=28902)"), "ue2: insert");
    check(strstr(t, "333networks.com\",Port=28902)\r\nMasterServerList=(Address=\"utmaster.opnheat.net\",Port=28902)\r\nLANServerPort") != NULL, "ue2: right after the others");
    check(IniHas(t, "IpDrv.MasterServerLink", "utmaster.opnheat.net") && !IniHas(t, "Next", "opnheat"), "ue2: found in its section only");
    check(IniRemove(&t, "IpDrv.MasterServerLink", "utmaster.opnheat.net") == 1 && strstr(t, "333networks") && !strstr(t, "opnheat"), "ue2: undo keeps the others");
    free(t);

    /* UT99: the first free ListFactories[n] (the browser stops at a gap); bKeepMasterServer. */
    t = dup("[UBrowserAll]\nListFactories[0]=UBrowser.UBrowserGSpyFact,MasterServerAddress=master.333networks.com,MasterServerTCPPort=28900,GameName=ut\n"
            "ListFactories[1]=UBrowser.UBrowserGSpyFact,MasterServerAddress=master.errorist.eu,MasterServerTCPPort=28900,GameName=ut\n"
            "ListFactories[3]=gap\n[UBrowser.UBrowserMainClientWindow]\nbKeepMasterServer=False\n");
    check(IniNextIndex(t, "UBrowserAll", "ListFactories") == 2, "ut99: next index fills the gap");
    check(IniInsert(&t, "UBrowserAll", "ListFactories", "ListFactories[2]=ours"), "ut99: insert");
    check(strstr(t, "ListFactories[3]=gap\nListFactories[2]=ours\n[UBrowser") != NULL, "ut99: after the last factory, LF kept");
    check(IniGet(t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", v, sizeof v) && !strcmp(v, "False"), "ut99: read keep flag");
    check(IniSet(&t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", "True") &&
          IniGet(t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", v, sizeof v) && !strcmp(v, "True") &&
          !strstr(t, "False"), "ut99: set keep flag in place");
    free(t);

    /* A section that isn't there is made; Unreal 227's unnumbered line. */
    t = dup("[Engine.Engine]\r\nX=1");
    check(IniInsert(&t, "UBrowserServerListWindow UBrowserAll", "ListFactories", "ListFactories=ours") &&
          !strcmp(t, "[Engine.Engine]\r\nX=1\r\n[UBrowserServerListWindow UBrowserAll]\r\nListFactories=ours\r\n"), "ini: new section");
    check(IniSet(&t, "Engine.Engine", "Y", "2") && strstr(t, "[Engine.Engine]\r\nY=2\r\nX=1") != NULL, "ini: new key at section start");
    free(t);
}

/* Write text to dir\rel, making the folder. */
static void put(const char *dir, const char *rel, const char *text)
{
    char p[MAX_PATH * 2], sub[MAX_PATH * 2];
    FILE *f;
    sprintf(sub, "%s\\System", dir);
    CreateDirectory(dir, NULL);
    CreateDirectory(sub, NULL);
    sprintf(p, "%s\\%s", dir, rel);
    f = fopen(p, "wb");
    if (f) { fputs(text, f); fclose(f); }
}

static char *get(const char *dir, const char *rel)
{
    char p[MAX_PATH * 2];
    static char buf[8192];
    FILE *f;
    size_t n = 0;
    sprintf(p, "%s\\%s", dir, rel);
    buf[0] = 0;
    if ((f = fopen(p, "rb")) != NULL) { n = fread(buf, 1, sizeof buf - 1, f); fclose(f); }
    buf[n] = 0;
    return buf;
}

/* This copy of game id, as the launcher sees it, from opnheat.ini's folder key. */
static Game *row(const char *ini, const char *id, const char *dir)
{
    static Game rows[MAX_ROWS];
    int i, n;
    WritePrivateProfileString(id, "folder", dir, ini);
    n = GamesFind(rows, MAX_ROWS, ini);
    for (i = 0; i < n; i++)
        if (!strcmp(rows[i].def->id, id) && !stricmp(rows[i].folder, dir)) return &rows[i];
    return NULL;
}

static int count(const char *text, const char *needle)
{
    int n = 0;
    const char *p = text;
    while ((p = strstr(p, needle)) != NULL) { n++; p++; }
    return n;
}

/* A stand-in copy of UT3: Binaries\UT3.exe with each of the names (NULL-ended list), NUL-terminated,
 * after a gamespy.com name every version holds; and UTGame\CookedPC\Engine.u of a size. */
static void put_ut3(const char *dir, const char **names, long engine)
{
    char p[MAX_PATH * 2];
    FILE *f;
    CreateDirectory(dir, NULL);
    sprintf(p, "%s\\Binaries", dir);
    CreateDirectory(p, NULL);
    strcat(p, "\\UT3.exe");
    if ((f = fopen(p, "wb")) == NULL) return;
    fwrite("http://motd.gamespy.com/motd/motd.asp", 1, 38, f);
    for (; *names; names++) fwrite(*names, 1, strlen(*names) + 1, f);
    fclose(f);
    sprintf(p, "%s\\UTGame", dir);
    CreateDirectory(p, NULL);
    strcat(p, "\\CookedPC");
    CreateDirectory(p, NULL);
    strcat(p, "\\Engine.u");
    if ((f = fopen(p, "wb")) == NULL) return;
    fseek(f, engine - 1, SEEK_SET);
    fputc(0, f);
    fclose(f);
}

/* A stand-in for 2.1's UT3.exe with other names in its five places and web in its eight web
 * addresses: the real size, filler, and four bytes at the end that give it the checksum 2.1's has
 * with those places read as zeros. With altered set, one byte elsewhere differs. */
static void put_ut3_21(const char *exe, const char **names, const char *web, int altered)
{
    static const struct { long at, len; } slot[5] = { { 0x1927DB8L, 28 }, { 0x1929634L, 24 }, { 0x192A738L, 64 }, { 0x192AE70L, 64 }, { 0x192E18CL, 20 } };
    static const long webs[8] = { 0x173D347L, 0x173D3FEL, 0x1927397L, 0x1927AE6L, 0x1927CAFL, 0x1927E34L, 0x1927E9CL, 0x1927F14L };
    const long size = 28505368L;
    unsigned long c = 0xFFFFFFFFUL, want = 0x352BBF5AUL ^ 0xFFFFFFFFUL, table[256];
    unsigned char *b = (unsigned char *)malloc(size);
    long i;
    int k;
    FILE *f;
    check(b != NULL, "memory for a stand-in UT3.exe");
    if (!b) return;
    for (i = 0; i < 256; i++) {
        for (table[i] = (unsigned long)i, k = 0; k < 8; k++) table[i] = table[i] & 1 ? table[i] >> 1 ^ 0xEDB88320UL : table[i] >> 1;
    }
    for (i = 0; i < size; i++) b[i] = (unsigned char)(i * 7 >> 3);
    for (k = 0; k < 5; k++) memset(b + slot[k].at, 0, slot[k].len);
    for (k = 0; k < 8; k++) memset(b + webs[k], 0, 11);
    for (i = 0; i < size - 4; i++) c = table[(c ^ b[i]) & 255] ^ c >> 8;
    for (k = 0; k < 32; k++) want = want & 0x80000000UL ? (want ^ 0xEDB88320UL) << 1 | 1 : want << 1;
    for (k = 0; k < 4; k++) b[size - 4 + k] = (unsigned char)((c ^ want) >> k * 8);
    for (k = 0; k < 5; k++) strcpy((char *)b + slot[k].at, names[k]);
    for (k = 0; k < 8; k++) memcpy(b + webs[k], web, 11);
    if (altered) b[0x500000L] ^= 1;
    if ((f = fopen(exe, "wb")) != NULL) { fwrite(b, 1, size, f); fclose(f); }
    free(b);
}

/* How many bytes two files differ in; -1 if either is missing or their sizes differ. */
static long differ(const char *a, const char *b)
{
    static char x[16384], y[16384];
    FILE *f = fopen(a, "rb"), *g = fopen(b, "rb");
    long d = f && g ? 0 : -1;
    size_t n, m, i;
    while (d >= 0) {
        n = fread(x, 1, sizeof x, f);
        m = fread(y, 1, sizeof y, g);
        if (n != m) { d = -1; break; }
        if (!n) break;
        for (i = 0; i < n; i++) if (x[i] != y[i]) d++;
    }
    if (f) fclose(f);
    if (g) fclose(g);
    return d;
}

static int same(const char *a, const char *b)
{
    return differ(a, b) == 0;
}

/* UT3's copies: Epic's 2014 names (Steam's) or a 2.1 disc copy's GameSpy names are set up and come
 * out the same; an older copy is left alone and told to get 2.1; Epic's names among older game
 * files get a warning. */
static void ut3_tests(void)
{
    static const char *epic[] = { "u3.epicgames.com", "u3.epicgames.com", "u3.epicgames.com", "u3.epicgames.com", "u3.epicgames.com", NULL };
    static const char *disc[] = { "%s.available.gamespy.com", "%s.master.gamespy.com", "gpcm.gamespy.com", "gpsp.gamespy.com", "%s.ms%d.gamespy.com", NULL };
    static const char *four[] = { "%s.available.gamespy.com", "%s.master.gamespy.com", "gpcm.gamespy.com", "gpsp.gamespy.com", NULL };
    static const char *other[] = { "gpcm.openspy.net", "gpsp.openspy.net", NULL };
    const long v21 = 2710258L;
    char tmp[MAX_PATH], dir[MAX_PATH * 2], ini[MAX_PATH * 2], exe[MAX_PATH * 2], keep[MAX_PATH * 2], backup[MAX_PATH * 2], out[4096];
    Game *g;
    GetTempPath(sizeof tmp, tmp);
    sprintf(ini, "%sopnheat-test.ini", tmp);
    DeleteFile(ini);
    sprintf(dir, "%sopnheat-test-ut3", tmp);
    sprintf(exe, "%s\\Binaries\\UT3.exe", dir);
    sprintf(backup, "%s.heat-backup", exe);
    sprintf(keep, "%sopnheat-test-ut3.keep", tmp);
    DeleteFile(backup);

    put_ut3(dir, epic, v21);
    CopyFile(exe, keep, FALSE);
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_ORIGINAL && g->variant == 0, "ut3: five Epic names, ready to set up");
    if (g) GameDescribe(g, 0, out, sizeof out);
    check(g && strstr(out, "u3.epicgames.com -> u3.opnheat.net") && !strstr(out, "UT3Patch5"), "ut3: says what changes");
    out[0] = 0;
    check(g && GameApply(g, 0, ini, out, sizeof out) == 0, "ut3: applied");
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_PATCHED && g->variant == 0 && same(backup, keep), "ut3: set up, original kept");

    /* The game is updated over that: the new exe is a disc copy's, and its backup replaces the old. */
    put_ut3(dir, disc, v21);
    CopyFile(exe, keep, FALSE);
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_ORIGINAL && g->variant == UT3_DISC, "ut3 disc copy at 2.1: ready to set up");
    if (g) GameDescribe(g, 0, out, sizeof out);
    check(g && strstr(out, "%s.ms%d.gamespy.com") && strstr(out, "u3.opnheat.net") && !strstr(out, "UT3Patch5"), "ut3 disc copy: says what changes");
    check(g && GameApply(g, 0, ini, out, sizeof out) == 0 && (g = row(ini, "ut3", dir)) != NULL && g->state == ST_PATCHED && g->variant == 0, "ut3 disc copy: set up");
    check(same(backup, keep), "ut3 disc copy: the backup is the updated file");
    check(g && GameUndo(g, ini, out, sizeof out) == 0 && same(exe, keep) && GetFileAttributes(backup) == 0xFFFFFFFF, "ut3 disc copy: undone exactly");

    put_ut3(dir, disc, 2000000L);
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_UNKNOWN && g->variant == UT3_OLD && strstr(GameStateText(g), "2.1 patch first"), "ut3 older than 2.1: says so");
    if (g) GameDescribe(g, 0, out, sizeof out);
    check(g && strstr(out, "UT3Patch5.exe") && strstr(out, "www.opnheat.net/games/ut3"), "ut3 older than 2.1: says what to install");
    out[0] = 0;
    CopyFile(exe, keep, FALSE);
    check(g && GameApply(g, 0, ini, out, sizeof out) == 1 && same(exe, keep), "ut3 older than 2.1: left alone");

    put_ut3(dir, four, v21);
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_UNKNOWN, "ut3 with a name missing: left alone");

    put_ut3(dir, epic, 2000000L);
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_ORIGINAL && g->variant == UT3_MIXED && strstr(GameStateText(g), "doesn't look like 2.1"), "ut3, 2014 exe on older files: warned");
    if (g) GameDescribe(g, 0, out, sizeof out);
    check(g && strstr(out, "UT3Patch5.exe") && strstr(out, "u3.epicgames.com -> u3.opnheat.net"), "ut3, 2014 exe on older files: warning and change");

    put_ut3(dir, other, v21);
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_UNKNOWN && g->variant == 0 && strstr(GameStateText(g), "doesn't know"), "ut3, some other patch: not known");
    if (g) GameDescribe(g, 0, out, sizeof out);
    check(g && strstr(out, "UT3Patch5.exe") != NULL, "ut3, some other patch: 2.1 suggested");

    /* 2.1's exe, changed for another service in just those places (OpenSpy's patch: all 13): set up. */
    {
        static const char *spy[] = { "%s.available.openspy.net", "%s.master.openspy.net", "gpcm.openspy.net", "gpsp.openspy.net", "%s.ms%d.openspy.net" };
        static const char *mix[] = { "%s.available.gamespy.com", "", "gpcm.example.org", "u3.epicgames.com", "%s.ms%d.gamespy.com" };
        static const char *ours[] = { "u3.opnheat.net", "u3.opnheat.net", "u3.opnheat.net", "u3.opnheat.net", "u3.opnheat.net" };
        char want[MAX_PATH * 2], bytes[32];
        sprintf(want, "%sopnheat-test-ut3.want", tmp);
        put_ut3(dir, other, v21);
        put_ut3_21(want, ours, "gamespy.com", 0);
        put_ut3_21(exe, spy, "openspy.net", 0);
        CopyFile(exe, keep, FALSE);
        g = row(ini, "ut3", dir);
        check(g && g->state == ST_ORIGINAL && g->variant == 0 && g->edited == differ(exe, want) && g->web == 8 && strstr(GameStateText(g), "another patch"), "ut3 changed for OpenSpy: ready to set up");
        if (g) { GameDescribe(g, 0, out, sizeof out); sprintf(bytes, "(%d bytes)", g->edited); }
        check(g && strstr(out, "    %s.ms%d.openspy.net\r\n") && strstr(out, "    gpcm.openspy.net\r\n") && strstr(out, bytes) && strstr(out, "in 8 web addresses") && !strstr(out, "UT3Patch5"), "ut3 changed for OpenSpy: names and bytes shown");
        out[0] = 0;
        check(g && GameApply(g, 0, ini, out, sizeof out) == 0 && same(exe, want) && same(backup, keep), "ut3 changed for OpenSpy: same result as any 2.1, backup kept");
        g = row(ini, "ut3", dir);
        check(g && g->state == ST_PATCHED && g->variant == 0 && !g->edited, "ut3 changed for OpenSpy: set up");
        check(g && GameUndo(g, ini, out, sizeof out) == 0 && same(exe, keep), "ut3 changed for OpenSpy: undone exactly");

        put_ut3_21(exe, mix, "gamespy.com", 0);
        g = row(ini, "ut3", dir);
        check(g && g->state == ST_ORIGINAL && g->variant == 0 && g->edited > 0, "ut3 with a mix of names: ready to set up");
        if (g) GameDescribe(g, 0, out, sizeof out);
        check(g && strstr(out, "    (empty)\r\n") && !strstr(out, "web address"), "ut3 with a mix of names: an empty one shown");
        check(g && GameApply(g, 0, ini, out, sizeof out) == 0 && same(exe, want), "ut3 with a mix of names: set up");

        put_ut3_21(exe, spy, "openspy.net", 1);
        CopyFile(exe, keep, FALSE);
        g = row(ini, "ut3", dir);
        check(g && g->state == ST_UNKNOWN && !g->edited, "ut3 changed elsewhere too: not known");
        check(g && GameApply(g, 0, ini, out, sizeof out) == 1 && same(exe, keep), "ut3 changed elsewhere too: left alone");

        put_ut3(dir, other, 2000000L);
        put_ut3_21(exe, spy, "openspy.net", 0);
        g = row(ini, "ut3", dir);
        check(g && g->state == ST_ORIGINAL && g->variant == UT3_MIXED && g->edited > 0, "ut3 changed for OpenSpy, on older files: warned");
        if (g) GameDescribe(g, 0, out, sizeof out);
        check(g && strstr(out, "UT3Patch5.exe") && strstr(out, "gpcm.openspy.net"), "ut3 changed for OpenSpy, on older files: warning and change");
        DeleteFile(want);
        DeleteFile(exe);
        DeleteFile(backup);
    }

    /* Steam's copies are always 2.1: never warned. */
    sprintf(dir, "%sopnheat-test-steamapps", tmp);
    CreateDirectory(dir, NULL);
    strcat(dir, "\\steamapps");
    CreateDirectory(dir, NULL);
    strcat(dir, "\\ut3");
    put_ut3(dir, epic, 2000000L);
    g = row(ini, "ut3", dir);
    check(g && g->state == ST_ORIGINAL && g->variant == 0, "ut3 on Steam: no 2.1 warning");
    DeleteFile(keep);
}

/* Apply and Undo on real files: both OpnHeat masters added, a copy set up with only the first
 * gets the second, and Undo takes away only what the launcher added. */
static void apply_tests(void)
{
    char tmp[MAX_PATH], dir[MAX_PATH * 2], ini[MAX_PATH * 2], report[2048], *t;
    Game *g;
    GetTempPath(sizeof tmp, tmp);
    sprintf(ini, "%sopnheat-test.ini", tmp);
    DeleteFile(ini);

    /* UT2004, fresh: both masters after the ones there; Undo leaves the others. */
    sprintf(dir, "%sopnheat-test-ut2004", tmp);
    put(dir, "System\\UT2004.ini", "[IpDrv.MasterServerLink]\r\nMasterServerList=(Address=\"ut2004master.333networks.com\",Port=28902)\r\nLANPort=11777\r\n");
    g = row(ini, "ut2004", dir);
    check(g && g->state == ST_ORIGINAL && !g->partial, "ue2 apply: found, not set up");
    report[0] = 0;
    check(g && GameApply(g, 0, ini, report, sizeof report) == 0, "ue2 apply: applied");
    t = get(dir, "System\\UT2004.ini");
    check(strstr(t, "333networks.com\",Port=28902)\r\nMasterServerList=(Address=\"utmaster.opnheat.net\",Port=28902)\r\n"
                    "MasterServerList=(Address=\"utmaster2.opnheat.net\",Port=28902)\r\nLANPort") != NULL, "ue2 apply: both masters, in order");
    g = row(ini, "ut2004", dir);
    check(g && g->state == ST_PATCHED, "ue2 apply: set up");
    check(g && GameUndo(g, ini, report, sizeof report) == 0 && !strstr(get(dir, "System\\UT2004.ini"), "opnheat") &&
          strstr(get(dir, "System\\UT2004.ini"), "333networks"), "ue2 undo: ours gone, theirs kept");

    /* UT2004 with only the first master (an older launcher's, or the player's own: nothing on
     * record here, so Undo must leave it). */
    put(dir, "System\\UT2004.ini", "[IpDrv.MasterServerLink]\r\nMasterServerList=(Address=\"utmaster.opnheat.net\",Port=28902)\r\n");
    g = row(ini, "ut2004", dir);
    check(g && g->state == ST_ORIGINAL && g->partial && !strncmp(GameStateText(g), "set up for one", 14), "ue2 partial: seen as half done");
    check(g && GameApply(g, 0, ini, report, sizeof report) == 0, "ue2 partial: applied");
    t = get(dir, "System\\UT2004.ini");
    check(count(t, "utmaster.opnheat.net") == 1 && count(t, "utmaster2.opnheat.net") == 1, "ue2 partial: second added once");
    check((g = row(ini, "ut2004", dir)) != NULL && GameUndo(g, ini, report, sizeof report) == 0, "ue2 partial: undo");
    t = get(dir, "System\\UT2004.ini");
    check(count(t, "utmaster.opnheat.net") == 1 && !strstr(t, "utmaster2"), "ue2 partial: undo removes only the line it added");

    /* UT99 (436-style): two factories at the next free indexes, two uplinks when hosting. */
    sprintf(dir, "%sopnheat-test-ut99", tmp);
    put(dir, "System\\UnrealTournament.ini",
        "[UBrowserAll]\r\nListFactories[0]=UBrowser.UBrowserGSpyFact,MasterServerAddress=master.333networks.com,MasterServerTCPPort=28900,GameName=ut\r\n"
        "[Engine.GameEngine]\r\nServerActors=IpDrv.UdpBeacon\r\n");
    g = row(ini, "ut99", dir);
    check(g && g->state == ST_ORIGINAL, "ut99 apply: found");
    check(g && GameApply(g, 1, ini, report, sizeof report) == 0, "ut99 apply: applied, hosting");
    t = get(dir, "System\\UnrealTournament.ini");
    check(strstr(t, "ListFactories[1]=UBrowser.UBrowserGSpyFact,MasterServerAddress=master.opnheat.net,") &&
          strstr(t, "ListFactories[2]=UBrowser.UBrowserGSpyFact,MasterServerAddress=master2.opnheat.net,"), "ut99 apply: factories 1 and 2");
    check(count(t, "UdpServerUplink MasterServerAddress=master.opnheat.net") == 1 &&
          count(t, "UdpServerUplink MasterServerAddress=master2.opnheat.net") == 1, "ut99 apply: both uplinks");
    g = row(ini, "ut99", dir);
    check(g && g->state == ST_PATCHED && g->hosting, "ut99 apply: set up, hosting");
    check(g && GameUndo(g, ini, report, sizeof report) == 0 && !strstr(get(dir, "System\\UnrealTournament.ini"), "opnheat") &&
          strstr(get(dir, "System\\UnrealTournament.ini"), "333networks"), "ut99 undo: ours gone, theirs kept");

    DeleteFile(ini);
}


/* THUG Pro's and reTHAWed's hosts lines: the 75 names, adding (twice is still one block),
 * replacing the scripts' block, THUG Pro's old 52 and 0.2.6's 74, removing, and refusing a file
 * with a marker line that has no partner. */
static void hosts_tests(void)
{
    char name[48], ip[32], *t;
    const char *orig = "127.0.0.1 localhost\r\n::1 localhost";
    int i, n;
    HostsName(0, name);  check(!strcmp(name, "gpcm.openspy.net"), "hosts: first name");
    HostsName(8, name);  check(!strcmp(name, "master.openspy.net"), "hosts: master (reTHAWed's heartbeats)");
    HostsName(9, name);  check(!strcmp(name, "thugpro.available.openspy.net"), "hosts: thugpro.available");
    HostsName(10, name); check(!strcmp(name, "thugpro.master.openspy.net"), "hosts: thugpro.master");
    HostsName(30, name); check(!strcmp(name, "thugpro.ms19.openspy.net"), "hosts: thugpro.ms19");
    HostsName(31, name); check(!strcmp(name, "thps6pc.available.openspy.net"), "hosts: thps6pc.available");
    HostsName(52, name); check(!strcmp(name, "thps6pc.ms19.openspy.net"), "hosts: thps6pc.ms19");
    HostsName(53, name); check(!strcmp(name, "rethawed.available.openspy.net"), "hosts: rethawed.available");
    HostsName(54, name); check(!strcmp(name, "rethawed.master.openspy.net"), "hosts: rethawed.master");
    HostsName(HOSTS_NAMES - 1, name); check(HOSTS_NAMES == 75 && !strcmp(name, "rethawed.ms19.openspy.net"), "hosts: last name");

    t = (char *)malloc(strlen(orig) + 1);
    strcpy(t, orig);
    check(!HostsBlockIp(t, ip, sizeof ip), "hosts: no block yet");
    check(HostsEdit(&t, "192.0.2.5", 1) && HostsEdit(&t, "192.0.2.5", 1), "hosts: add twice");
    for (n = 0, i = 0; t[i]; i++) n += t[i] == '\n';
    check(n == 2 + HOSTS_NAMES + 2, "hosts: one block of 75 lines and its markers");
    check(!strncmp(t, "127.0.0.1 localhost\r\n::1 localhost\r\n# >>> OpnHeat THUG Pro and reTHAWed (", 72), "hosts: block after the old lines");
    check(strstr(t, "192.0.2.5 peerchat.openspy.net\r\n") && strstr(t, "192.0.2.5 motd.openspy.net\r\n192.0.2.5 master.openspy.net\r\n") && strstr(t, "192.0.2.5 thps6pc.ms19.openspy.net\r\n192.0.2.5 rethawed.available") &&
          strstr(t, "192.0.2.5 rethawed.ms19.openspy.net\r\n# <<< OpnHeat THUG Pro and reTHAWed\r\n"), "hosts: lines and end marker");
    check(HostsBlockIp(t, ip, sizeof ip) == 2 && !strcmp(ip, "192.0.2.5"), "hosts: block's address, every name");
    check(HostsEdit(&t, "198.51.100.7", 1) && HostsBlockIp(t, ip, sizeof ip) && !strcmp(ip, "198.51.100.7") &&
          !strstr(t, "192.0.2.5"), "hosts: re-add replaces the address");
    check(HostsEdit(&t, "", 0) && !strcmp(t, "127.0.0.1 localhost\r\n::1 localhost\r\n"), "hosts: remove leaves the rest");
    free(t);

    /* The scripts' block (another first marker line, LF endings) is replaced too. */
    orig = "a b\n# >>> OpnHeat THUG Pro (sh thugpro-hosts.sh remove takes this out)\n1.2.3.4 gpcm.openspy.net\n# <<< OpnHeat THUG Pro\nc d\n";
    t = (char *)malloc(strlen(orig) + 1);
    strcpy(t, orig);
    check(HostsBlockIp(t, ip, sizeof ip) == 1 && !strcmp(ip, "1.2.3.4"), "hosts: THUG Pro's old block lacks reTHAWed's names");
    check(HostsEdit(&t, "", 0) && !strcmp(t, "a b\nc d\n"), "hosts: the script's block removed");
    free(t);

    /* THUG Pro's old 52-line block: Apply replaces it with all 75. */
    t = (char *)calloc(1, 1);
    check(HostsEdit(&t, "192.0.2.5", 1), "hosts: make a block");
    {
        char *r = strstr(t, "192.0.2.5 rethawed.available"), *e = strstr(t, "# <<< ");
        if (r && e) memmove(r, e, strlen(e) + 1);
    }
    check(HostsBlockIp(t, ip, sizeof ip) == 1, "hosts: without reTHAWed's names, THUG Pro's only");
    check(HostsEdit(&t, "192.0.2.5", 1) && HostsBlockIp(t, ip, sizeof ip) == 2 && strstr(t, "rethawed.ms7.openspy.net"),
          "hosts: Apply adds reTHAWed's");

    /* 0.2.6's 74 lines, without plain master: older, and Apply adds it. */
    {
        char *r = strstr(t, "192.0.2.5 master.openspy.net\r\n");
        if (r) memmove(r, r + 30, strlen(r + 30) + 1);
    }
    check(!strstr(t, " master.openspy.net") && HostsBlockIp(t, ip, sizeof ip) == 3, "hosts: without plain master, an older set");
    check(HostsEdit(&t, "192.0.2.5", 1) && HostsBlockIp(t, ip, sizeof ip) == 2, "hosts: Apply adds plain master");
    free(t);

    orig = "a b\r\n# >>> OpnHeat THUG Pro\r\n1.2.3.4 gpcm.openspy.net\r\n";
    t = (char *)malloc(strlen(orig) + 1);
    strcpy(t, orig);
    check(!HostsEdit(&t, "192.0.2.5", 1) && !strcmp(t, orig), "hosts: a marker without its partner changes nothing");
    free(t);
}

int main(int argc, char **argv)
{
    char out[256];
    unsigned char buf[512];
    long len;
    int already;

    check(HeatDecode("heat://join/swrc/203.0.113.24%3A7777", out, sizeof out) && !strcmp(out, "heat://join/swrc/203.0.113.24:7777"), "decode %3A");
    check(!HeatDecode("bad%G1", out, sizeof out), "refuse bad escape");
    check(!HeatDecode("nul%00here", out, sizeof out), "refuse NUL");
    check(!HeatDecode("trail%4", out, sizeof out), "refuse short escape");

    addr("203.0.113.24:7777", 1);
    addr("1.2.3.4:1", 1);
    addr("255.255.255.255:65535", 1);
    addr("0.0.0.0:7777", 1);
    addr("1.2.3.4", 0);
    addr("1.2.3.4:", 0);
    addr("1.2.3.4:0", 0);
    addr("1.2.3.4:65536", 0);
    addr("1.2.3.256:7777", 0);
    addr("01.2.3.4:7777", 0);
    addr("1.2.3.4:07777", 0);
    addr("1.2.3:7777", 0);
    addr("1.2.3.4.5:7777", 0);
    addr("a.b.c.d:7777", 0);
    addr("1.2.3.4:7777 -server", 0);
    addr("1.2.3.4:7777?game=x", 0);
    addr("1.2.3.4:7777\"", 0);
    addr("-log=x.log", 0);
    addr("", 0);

    len = fake(buf, 0);
    check(HeatPatch(buf, len, &already) == 3 && already == 0, "patch the three names");
    check(memchr(buf, 'o', len) != NULL && strstr((char *)buf + 17, "opnheat.net") != NULL, "patched in place");
    check(HeatPatch(buf, len, &already) == 3 && already == 3, "patching twice changes nothing");
    len = fake(buf, 1);
    check(HeatPatch(buf, len, &already) == -1, "refuse a file with a name twice");
    memset(buf, 0, sizeof buf);
    check(HeatPatch(buf, sizeof buf, &already) == -1, "refuse a file without the names");

    if (argc > 1) {
        HANDLE f = CreateFile(argv[1], GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        DWORD size, got, i, diff = 0;
        unsigned char *real, *orig;
        check(f != INVALID_HANDLE_VALUE, "open the real GameSpyMgr.dll");
        if (f != INVALID_HANDLE_VALUE) {
            size = GetFileSize(f, NULL);
            real = (unsigned char *)malloc(size);
            orig = (unsigned char *)malloc(size);
            ReadFile(f, real, size, &got, NULL);
            CloseHandle(f);
            memcpy(orig, real, size);
            check(HeatPatch(real, (long)size, &already) == 3 && already == 0, "patch the real file in memory");
            for (i = 0; i < size; i++) if (real[i] != orig[i]) diff++;
            printf("real file: %lu bytes, %lu changed\n", (unsigned long)size, (unsigned long)diff);
            check(diff > 0 && diff <= 33, "only the three domains changed");
            free(real);
            free(orig);
        }
    }

    games_tests();
    apply_tests();
    ut3_tests();
    hosts_tests();
    printf(failed ? "%d FAILED\n" : "heatlink: all passed\n", failed);
    return failed ? 1 : 0;
}
