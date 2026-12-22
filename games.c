/* Games OpnHeat Patcher can point at OpnHeat (clean-room).
 *
 * Two kinds of change:
 *   - bytes: a server name inside one of the game's files is swapped for OpnHeat's, the same
 *     length or shorter, after copying the file to <name>.heat-backup. Republic Commando's
 *     GameSpyMgr.dll (gamespy.com -> opnheat.net) and UT3's UT3.exe (u3.epicgames.com, the five
 *     GameSpy names a disc copy still has, or whatever another patch put in those five places, ->
 *     u3.opnheat.net). A file that isn't exactly a version we know is left alone.
 *   - ini: OpnHeat's master is added to the game's list of masters, after the ones already there,
 *     after copying the ini to <name>.heat-backup once. Undo removes only our lines.
 *   - hosts (THUG Pro and reTHAWed, one row): THUG Pro's updater puts its files back at every
 *     start, so instead lines in the hosts file send OpenSpy's names, which both games ask for, to
 *     OpnHeat's master, between two marker lines that the site's scripts (opnheat-hosts.ps1 and
 *     .sh, once thugpro-hosts) use too. Undo removes the block. Windows NT
 *     needs administrator rights for it: the patcher runs itself with /thughosts:add or :remove
 *     through ShellExecuteEx's "runas", and Windows asks the player first.
 * README.md lists every change, game by game.
 *
 * Games are found from opnheat.ini's [<id>] folder=, folder2= ... (folders the player set win), or
 * else GOG's records, Steam's libraries and the retail installer's record, every copy found. Undo's
 * records are kept per copy, in a section named "<id> <folder>". Windows 95-era functions only (KERNEL32, USER32,
 * ADVAPI32), like the rest of the launcher; SHELL32's ShellExecuteEx and WSOCK32's gethostbyname
 * are loaded when needed (LoadLibrary), so they're no import of the exe.
 */
#include <windows.h>
#include <winsock.h>
#include <shellapi.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "games.h"
#include "heatlink.h"

#define UT3_FROM "u3.epicgames.com"
#define UT3_TO   "u3.opnheat.net"
#define UT3_COPIES 5
/* The same five places in 2.1's UT3.exe as Epic's 2.1 patch installs it, which is what disc copies
 * have. Epic's 2014 patch is exactly these names swapped for UT3_FROM, NUL-padded, and nothing
 * else (compared byte for byte, docs/UT3.md), so a disc copy doesn't need it: ours go straight in. */
static const char *ut3GameSpy[UT3_COPIES] = { "%s.available.gamespy.com", "%s.master.gamespy.com",
    "gpcm.gamespy.com", "gpsp.gamespy.com", "%s.ms%d.gamespy.com" };
/* How 2.1 is told from older versions: UT3.exe's CRC-32 and the size of a file that patch
 * replaces, both from the patch itself. The exe has no version resource. */
#define UT3_21_CRC    0x47E41B06UL
#define UT3_21_ENGINE 2710258L          /* UTGame\CookedPC\Engine.u */
/* The five places themselves, each up to the next data after it, and eight web addresses (stats,
 * storage, login and news services) whose "gamespy.com" OpenSpy's patch changed as well. With all
 * of them read as zeros, 2.1's UT3.exe and Epic's 2014 one have this same CRC-32, so a file that
 * has it too is 2.1 with other names there, as a patch for another service leaves it. */
#define UT3_21_SIZE   28505368L
#define UT3_21_REST   0x352BBF5AUL
#define UT3_PLACES    13
#define UT3_WEB       "gamespy.com"
static const struct { long at, len; int web; } ut3Place[UT3_PLACES] = {
    { 0x173D347L, 11, 1 }, { 0x173D3FEL, 11, 1 }, { 0x1927397L, 11, 1 }, { 0x1927AE6L, 11, 1 },
    { 0x1927CAFL, 11, 1 }, { 0x1927DB8L, 28, 0 }, { 0x1927E34L, 11, 1 }, { 0x1927E9CL, 11, 1 },
    { 0x1927F14L, 11, 1 }, { 0x1929634L, 24, 0 }, { 0x192A738L, 64, 0 }, { 0x192AE70L, 64, 0 },
    { 0x192E18CL, 20, 0 } };
/* OpnHeat runs two masters (UTMASTER.md, "Second master"); these games list both, so either keeps
 * them going if the other is down. Their names, with these addresses as markers, are what Inspect
 * and Undo look for: neither of a pair is part of the other. */
#define UE2_ADDR  "utmaster.opnheat.net"
#define UE2_ADDR2 "utmaster2.opnheat.net"
#define UE2_LINE  "MasterServerList=(Address=\"utmaster.opnheat.net\",Port=28902)"
#define UE2_LINE2 "MasterServerList=(Address=\"utmaster2.opnheat.net\",Port=28902)"
#define UB_ADDR  "master.opnheat.net"
#define UB_ADDR2 "master2.opnheat.net"
#define UT99_FACT  "UBrowser.UBrowserGSpyFact,MasterServerAddress=master.opnheat.net,MasterServerTCPPort=28900,GameName=ut"
#define UT99_FACT2 "UBrowser.UBrowserGSpyFact,MasterServerAddress=master2.opnheat.net,MasterServerTCPPort=28900,GameName=ut"
#define UNR_FACT   "UBrowser.UBrowserGSpyFact,MasterServerAddress=master.opnheat.net,MasterServerTCPPort=28900,GameName=unreal"
#define UNR_FACT2  "UBrowser.UBrowserGSpyFact,MasterServerAddress=master2.opnheat.net,MasterServerTCPPort=28900,GameName=unreal"
#define UT99_UPLINK  "ServerActors=IpServer.UdpServerUplink MasterServerAddress=master.opnheat.net MasterServerPort=27900"
#define UT99_UPLINK2 "ServerActors=IpServer.UdpServerUplink MasterServerAddress=master2.opnheat.net MasterServerPort=27900"

const GameDef gameDefs[GAME_COUNT] = {
    { "swrc",   "Star Wars: Republic Commando", GK_BYTES, "GameData\\System\\GameSpyMgr.dll", "Republic Commando", "6000",  NULL,
      "Also set it up to host servers" },
    { "ut3",    "Unreal Tournament 3",          GK_BYTES, "Binaries\\UT3.exe",               NULL,                "13210", NULL, NULL },
    { "ut2004", "Unreal Tournament 2004",       GK_INI,   "System\\UT2004.ini",              "Unreal Tournament 2004", "13230",
      "Software\\Unreal Technology\\Installed Apps\\UT2004", NULL },
    { "ut2003", "Unreal Tournament 2003",       GK_INI,   "System\\UT2003.ini",              NULL,                NULL,
      "Software\\Unreal Technology\\Installed Apps\\UT2003", NULL },
    { "ut99",   "Unreal Tournament (UT99)",     GK_INI,   "System\\UnrealTournament.ini",    "Unreal Tournament", "13240",
      "Software\\Unreal Technology\\Installed Apps\\UnrealTournament", "Also announce servers from this copy" },
    { "unreal", "Unreal / Unreal Gold",         GK_INI,   "System\\Unreal.ini",              "Unreal Gold",       "13250",
      "Software\\Unreal Technology\\Installed Apps\\Unreal Gold", NULL },
    { "thugpro", "THUG Pro and reTHAWed",       GK_HOSTS, "THUGPro.exe",                     NULL,                NULL,    NULL, NULL,
      "THUG Pro", "Game\\reTHAWed.exe", "THAW" },
};

/* THUG Pro's and reTHAWed's master: the one OpnHeat master with their lobby rooms and NAT
 * negotiation. Looked up as natneg1.opnheat.net when the patcher runs; this if that fails. The
 * site's pages and scripts use the same (master/web/games.go). The markers start as THUG Pro's
 * did, so every version of the patcher and the scripts finds and replaces the others' block. */
#define THUG_MASTER  "192.211.55.181"
#define THUG_LOOKUP  "natneg1.opnheat.net"
#define HOSTS_BEGIN  "# >>> OpnHeat THUG Pro"
#define HOSTS_END    "# <<< OpnHeat THUG Pro"
#define HOSTS_BEGIN_LINE HOSTS_BEGIN " and reTHAWed (OpnHeat Patcher's Undo takes this out)"
#define HOSTS_END_LINE   HOSTS_END " and reTHAWed"
static void HostsPath(char *out);
static const char *ThugIp(void);

/* ------------------------------------------------------------ small helpers */

static int Exists(const char *path) { return GetFileAttributes(path) != 0xFFFFFFFF; }

static void Append(char *out, int size, const char *s)
{
    int n = (int)strlen(out);
    if (n < size - 1) { strncpy(out + n, s, size - 1 - n); out[size - 1] = 0; }
}

static int RegStr(HKEY root, const char *sub, const char *name, char *out, DWORD size)
{
    HKEY k;
    DWORD type, n = size;
    out[0] = 0;
    if (RegOpenKeyEx(root, sub, 0, KEY_READ, &k) != ERROR_SUCCESS) return 0;
    if (RegQueryValueEx(k, name, NULL, &type, (BYTE *)out, &n) != ERROR_SUCCESS || type != REG_SZ) out[0] = 0;
    out[size - 1] = 0;
    RegCloseKey(k);
    return out[0] != 0;
}

static void Tidy(char *s)
{
    size_t n;
    char *p;
    for (p = s; *p; p++) if (*p == '/') *p = '\\';
    n = strlen(s);
    while (n > 0 && s[n - 1] == '\\') s[--n] = 0;
}

static const char *StrStrI(const char *hay, const char *needle)
{
    size_t n = strlen(needle);
    if (!n) return hay;
    for (; *hay; hay++) if (!strnicmp(hay, needle, n)) return hay;
    return NULL;
}

static char *ReadText(const char *path, long *len)
{
    HANDLE f = CreateFile(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    char *buf;
    DWORD got, size;
    if (f == INVALID_HANDLE_VALUE) return NULL;
    size = GetFileSize(f, NULL);
    buf = size == 0xFFFFFFFF ? NULL : (char *)malloc(size + 1);
    if (buf && (!ReadFile(f, buf, size, &got, NULL) || got != size)) { free(buf); buf = NULL; }
    CloseHandle(f);
    if (buf) { buf[size] = 0; if (len) *len = (long)size; }
    return buf;
}

static int WriteBytes(const char *path, const void *buf, long len)
{
    HANDLE f = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD put;
    int ok;
    if (f == INVALID_HANDLE_VALUE) return 0;
    ok = WriteFile(f, buf, (DWORD)len, &put, NULL) && (long)put == len;
    CloseHandle(f);
    return ok;
}

/* ------------------------------------------------------------ byte patches */

long PatchCount(const unsigned char *buf, long len, const unsigned char *pat, long n)
{
    long i, count = 0;
    for (i = 0; i + n <= len; i++) if (buf[i] == pat[0] && !memcmp(buf + i, pat, n)) count++;
    return count;
}

long PatchReplace(unsigned char *buf, long len, const unsigned char *from, const unsigned char *to, long n)
{
    long i, count = 0;
    for (i = 0; i + n <= len; i++)
        if (buf[i] == from[0] && !memcmp(buf + i, from, n)) { memcpy(buf + i, to, n); count++; i += n - 1; }
    return count;
}

/* UT3's name, NUL-terminated, and ours padded with NULs to the same length. */
static void Ut3Names(unsigned char *from, unsigned char *to)
{
    memset(from, 0, sizeof UT3_FROM);
    memset(to, 0, sizeof UT3_FROM);
    memcpy(from, UT3_FROM, sizeof UT3_FROM);
    memcpy(to, UT3_TO, sizeof UT3_TO);
}

/* How many of GameSpy's five names the file has, each exactly once; -1 if any is there twice. */
static int Ut3GameSpyNames(const unsigned char *buf, long len)
{
    int i, n = 0;
    for (i = 0; i < UT3_COPIES; i++) {
        long c = PatchCount(buf, len, (const unsigned char *)ut3GameSpy[i], (long)strlen(ut3GameSpy[i]) + 1);
        if (c > 1) return -1;
        n += (int)c;
    }
    return n;
}

/* CRC-32 of more data (NULL: that many zeros), carrying on from c, which starts at 0. */
static unsigned long Crc32(unsigned long c, const unsigned char *buf, long len)
{
    static unsigned long table[256];
    unsigned long start = c;
    long i;
    int k;
    if (!table[1])
        for (i = 0; i < 256; i++) {
            for (c = (unsigned long)i, k = 0; k < 8; k++) c = c & 1 ? c >> 1 ^ 0xEDB88320UL : c >> 1;
            table[i] = c;
        }
    c = start ^ 0xFFFFFFFFUL;
    for (i = 0; i < len; i++) c = table[(c ^ (buf ? buf[i] : 0)) & 255] ^ c >> 8;
    return c ^ 0xFFFFFFFFUL;
}

/* Is this 2.1's UT3.exe in everything but those places? */
static int Ut3Is21(const unsigned char *buf, long len)
{
    unsigned long c = 0;
    long at = 0;
    int i;
    if (len != UT3_21_SIZE) return 0;
    for (i = 0; i < UT3_PLACES; i++) {
        c = Crc32(c, buf + at, ut3Place[i].at - at);
        c = Crc32(c, NULL, ut3Place[i].len);
        at = ut3Place[i].at + ut3Place[i].len;
    }
    return Crc32(c, buf + at, len - at) == UT3_21_REST;
}

/* What place i holds in a copy that's set up: OpnHeat's name, NUL-padded, or a web address's
 * gamespy.com as Epic left it. So every 2.1 copy ends up the same, whatever was there. */
static void Ut3Want(int i, char *want)
{
    memset(want, 0, 64);
    strcpy(want, ut3Place[i].web ? UT3_WEB : UT3_TO);
}

/* Put OpnHeat's name in the five places, whichever names are there. */
static void Ut3Set(unsigned char *buf, long len)
{
    unsigned char from[sizeof UT3_FROM], to[sizeof UT3_FROM], ours[64];
    int i;
    if (Ut3Is21(buf, len)) {
        for (i = 0; i < UT3_PLACES; i++) {
            Ut3Want(i, (char *)ours);
            memcpy(buf + ut3Place[i].at, ours, ut3Place[i].len);
        }
        return;
    }
    memset(ours, 0, sizeof ours);
    strcpy((char *)ours, UT3_TO);
    Ut3Names(from, to);
    PatchReplace(buf, len, from, to, sizeof UT3_FROM);
    for (i = 0; i < UT3_COPIES; i++)
        PatchReplace(buf, len, (const unsigned char *)ut3GameSpy[i], ours, (long)strlen(ut3GameSpy[i]) + 1);
}

/* State of a byte-patched file. */
static int BytesState(const Game *g, const unsigned char *buf, long len)
{
    if (!strcmp(g->def->id, "swrc")) {
        unsigned char *copy = (unsigned char *)malloc(len > 0 ? len : 1);
        int already, r;
        if (!copy) return ST_UNKNOWN;
        memcpy(copy, buf, len);
        r = HeatPatch(copy, len, &already);
        free(copy);
        if (r != 3) return ST_UNKNOWN;
        if (already == 3) return ST_PATCHED;
        return already == 0 ? ST_ORIGINAL : ST_UNKNOWN;
    } else {
        unsigned char from[sizeof UT3_FROM], to[sizeof UT3_FROM];
        long a, b;
        Ut3Names(from, to);
        a = PatchCount(buf, len, from, sizeof UT3_FROM);
        b = PatchCount(buf, len, to, sizeof UT3_FROM);
        if (a == UT3_COPIES && b == 0) return ST_ORIGINAL;
        if (a == 0 && b == UT3_COPIES) return ST_PATCHED;
        if (a == 0 && b == 0 && Ut3GameSpyNames(buf, len) == UT3_COPIES) return ST_ORIGINAL;
        return Ut3Is21(buf, len) ? ST_ORIGINAL : ST_UNKNOWN;
    }
}

/* What another patch put in 2.1's UT3.exe, for the window: the five names, how many web addresses
 * it changed, and how many bytes setting it up changes. */
static void Ut3Edited(Game *g, const unsigned char *buf)
{
    char want[64];
    int i, n = 0;
    long k;
    for (i = 0; i < UT3_PLACES; i++) {
        const unsigned char *at = buf + ut3Place[i].at;
        Ut3Want(i, want);
        for (k = 0; k < ut3Place[i].len; k++) if (at[k] != (unsigned char)want[k]) g->edited++;
        if (ut3Place[i].web) { if (memcmp(at, UT3_WEB, ut3Place[i].len)) g->web++; continue; }
        for (k = 0; k < ut3Place[i].len && k < (long)sizeof g->was[n] - 1 && at[k]; k++)
            g->was[n][k] = at[k] >= 32 && at[k] < 127 ? (char)at[k] : '?';
        g->was[n++][k] = 0;
    }
}

/* Is this copy of UT3 2.1, which is what OpnHeat's servers run? Sets variant, and leaves an older
 * disc copy alone. The game files are only a hint where the exe is Epic's later one or another
 * patch's (both patches replace just the exe), so that's a warning, and not for Steam's copies,
 * which are always 2.1. */
static void Ut3Version(Game *g, const unsigned char *buf, long len)
{
    char path[MAX_PATH * 2];
    unsigned char epic[sizeof UT3_FROM], to[sizeof UT3_FROM];
    HANDLE f;
    long engine = -1;
    int spy = Ut3GameSpyNames(buf, len);
    Ut3Names(epic, to);
    if (g->state == ST_ORIGINAL && spy != UT3_COPIES && PatchCount(buf, len, epic, sizeof epic) != UT3_COPIES) Ut3Edited(g, buf);
    sprintf(path, "%s\\UTGame\\CookedPC\\Engine.u", g->folder);
    f = CreateFile(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (f != INVALID_HANDLE_VALUE) { engine = (long)GetFileSize(f, NULL); CloseHandle(f); }
    if (spy > 0 && !g->edited) {
        if (g->state == ST_ORIGINAL && (engine == UT3_21_ENGINE || Crc32(0, buf, len) == UT3_21_CRC)) g->variant = UT3_DISC;
        else { g->state = ST_UNKNOWN; g->variant = UT3_OLD; }
    } else if (g->state != ST_UNKNOWN && engine >= 0 && engine != UT3_21_ENGINE && !StrStrI(g->folder, "\\steamapps\\"))
        g->variant = UT3_MIXED;
}

/* ------------------------------------------------------------ ini text */

/* The section's body: from the line after its header to the next header (or the end). */
static int Section(const char *text, const char *section, long *start, long *end)
{
    const char *p = text;
    size_t n = strlen(section);
    while (*p) {
        const char *line = p, *q = p;
        while (*q == ' ' || *q == '\t') q++;
        while (*p && *p != '\n') p++;
        if (*p) p++;
        if (*q == '[' && !strnicmp(q + 1, section, n) && q[1 + n] == ']') {
            const char *b = p;
            *start = (long)(b - text);
            while (*p) {
                const char *r = p;
                while (*r == ' ' || *r == '\t') r++;
                if (*r == '[') break;
                while (*p && *p != '\n') p++;
                if (*p) p++;
            }
            *end = (long)(p - text);
            (void)line;
            return 1;
        }
    }
    return 0;
}

/* Calls fn for each line of the section; fn returns nonzero to stop. */
static int LineStarts(const char *line, const char *key)
{
    size_t n = strlen(key);
    while (*line == ' ' || *line == '\t') line++;
    return !strnicmp(line, key, n);
}

int IniHas(const char *text, const char *section, const char *needle)
{
    long s, e, i;
    if (!Section(text, section, &s, &e)) return 0;
    for (i = s; i < e;) {
        long j = i;
        while (j < e && text[j] != '\n') j++;
        {
            char line[1024];
            long n = j - i < (long)sizeof line - 1 ? j - i : (long)sizeof line - 1;
            memcpy(line, text + i, n);
            line[n] = 0;
            if (StrStrI(line, needle)) return 1;
        }
        i = j + 1;
    }
    return 0;
}

int IniGet(const char *text, const char *section, const char *key, char *out, int size)
{
    long s, e, i;
    size_t kn = strlen(key);
    out[0] = 0;
    if (!Section(text, section, &s, &e)) return 0;
    for (i = s; i < e;) {
        long j = i, k = i;
        while (j < e && text[j] != '\n') j++;
        while (k < j && (text[k] == ' ' || text[k] == '\t')) k++;
        if (j - k > (long)kn && !strnicmp(text + k, key, kn) && text[k + kn] == '=') {
            long v = k + kn + 1, w = j, n;
            while (w > v && (text[w - 1] == '\r' || text[w - 1] == ' ')) w--;
            n = w - v < size - 1 ? w - v : size - 1;
            memcpy(out, text + v, n);
            out[n] = 0;
            return 1;
        }
        i = j + 1;
    }
    return 0;
}

/* The first n with no "key[n]=" line in the section: UT99's browser reads [0] upward and stops at
 * the first gap, so that's the one it will see. */
int IniNextIndex(const char *text, const char *section, const char *key)
{
    int n;
    for (n = 0; n < 64; n++) {
        char k[64], v[8];
        sprintf(k, "%s[%d]", key, n);
        if (!IniGet(text, section, k, v, sizeof v) && !IniHas(text, section, k)) return n;
    }
    return -1;
}

static const char *Eol(const char *text) { return strstr(text, "\r\n") || !strchr(text, '\n') ? "\r\n" : "\n"; }

static int Splice(char **text, long at, long cut, const char *ins)
{
    long len = (long)strlen(*text), n = (long)strlen(ins);
    char *t = (char *)malloc(len - cut + n + 1);
    if (!t) return 0;
    memcpy(t, *text, at);
    memcpy(t + at, ins, n);
    memcpy(t + at + n, *text + at + cut, len - at - cut + 1);
    free(*text);
    *text = t;
    return 1;
}

/* Put line in the section after its last line starting with afterKey (or at the section's start),
 * making the section if it isn't there. */
int IniInsert(char **text, const char *section, const char *afterKey, const char *line)
{
    const char *eol = Eol(*text);
    char ins[1200];
    long s, e, i, at;
    if (strlen(line) > 1000) return 0;
    if (!Section(*text, section, &s, &e)) {
        long len = (long)strlen(*text);
        sprintf(ins, "%s[%s]%s%s%s", len && (*text)[len - 1] != '\n' ? eol : "", section, eol, line, eol);
        return Splice(text, len, 0, ins);
    }
    at = s;
    for (i = s; i < e;) {
        long j = i;
        while (j < e && (*text)[j] != '\n') j++;
        if (afterKey && LineStarts(*text + i, afterKey)) at = j < e ? j + 1 : j;
        i = j + 1;
    }
    if (at > 0 && (*text)[at - 1] != '\n') { sprintf(ins, "%s%s", eol, line); return Splice(text, at, 0, ins); }
    sprintf(ins, "%s%s", line, eol);
    return Splice(text, at, 0, ins);
}

/* Set key=value in the section: replace its line, or add one. */
int IniSet(char **text, const char *section, const char *key, const char *value)
{
    long s, e, i;
    size_t kn = strlen(key);
    char line[512];
    if (strlen(key) + strlen(value) > 500) return 0;
    sprintf(line, "%s=%s", key, value);
    if (Section(*text, section, &s, &e)) {
        for (i = s; i < e;) {
            long j = i, k = i;
            while (j < e && (*text)[j] != '\n') j++;
            while (k < j && ((*text)[k] == ' ' || (*text)[k] == '\t')) k++;
            if (j - k > (long)kn && !strnicmp(*text + k, key, kn) && (*text)[k + kn] == '=') {
                long w = j;
                if (w > i && (*text)[w - 1] == '\r') w--;
                return Splice(text, i, w - i, line);
            }
            i = j + 1;
        }
    }
    return IniInsert(text, section, NULL, line);
}

/* Remove every line in the section that contains needle. Returns how many. */
int IniRemove(char **text, const char *section, const char *needle)
{
    int removed = 0;
    for (;;) {
        long s, e, i, hit = -1, hitEnd = 0;
        if (!Section(*text, section, &s, &e)) return removed;
        for (i = s; i < e && hit < 0;) {
            long j = i;
            char line[1024];
            long n;
            while (j < e && (*text)[j] != '\n') j++;
            n = j - i < (long)sizeof line - 1 ? j - i : (long)sizeof line - 1;
            memcpy(line, *text + i, n);
            line[n] = 0;
            if (StrStrI(line, needle)) { hit = i; hitEnd = j < e ? j + 1 : j; }
            i = j + 1;
        }
        if (hit < 0 || !Splice(text, hit, hitEnd - hit, "")) return removed;
        removed++;
    }
}

/* ------------------------------------------------------------ finding games */

/* Steam's library folders from libraryfolders.vdf: each "path" value (and the old format's
 * numbered values) that looks like a folder. */
int VdfLibraries(const char *text, char (*out)[MAX_PATH], int max)
{
    char prev[MAX_PATH], tok[MAX_PATH];
    int count = 0;
    const char *p = text;
    prev[0] = 0;
    while ((p = strchr(p, '"')) != NULL) {
        int n = 0;
        p++;
        while (*p && *p != '"' && n < MAX_PATH - 1) {
            if (*p == '\\' && p[1]) p++;
            tok[n++] = *p++;
        }
        tok[n] = 0;
        if (*p == '"') p++;
        if (n > 2 && tok[1] == ':' && (!stricmp(prev, "path") || (prev[0] >= '0' && prev[0] <= '9' && strspn(prev, "0123456789") == strlen(prev)))) {
            int i, dup = 0;
            Tidy(tok);
            for (i = 0; i < count; i++) if (!stricmp(out[i], tok)) dup = 1;
            if (!dup && count < max) strcpy(out[count++], tok);
        }
        strcpy(prev, tok);
    }
    return count;
}

/* The quoted value after "key" in a Steam .acf or .vdf. */
int VdfValue(const char *text, const char *key, char *out, int size)
{
    char pat[80];
    const char *p;
    int n = 0;
    out[0] = 0;
    if (strlen(key) > 70) return 0;
    sprintf(pat, "\"%s\"", key);
    if (!(p = StrStrI(text, pat))) return 0;
    p += strlen(pat);
    if (!(p = strchr(p, '"'))) return 0;
    p++;
    while (*p && *p != '"' && n < size - 1) {
        if (*p == '\\' && p[1]) p++;
        out[n++] = *p++;
    }
    out[n] = 0;
    return n > 0;
}

static int FindSteam(const char *app, char *folder, int size)
{
    char steam[MAX_PATH], path[MAX_PATH * 2], libs[16][MAX_PATH];
    char *vdf;
    int i, n = 0;
    if (!RegStr(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamPath", steam, sizeof steam)) return 0;
    Tidy(steam);
    strcpy(libs[n++], steam);
    sprintf(path, "%s\\steamapps\\libraryfolders.vdf", steam);
    if ((vdf = ReadText(path, NULL)) != NULL) {
        n += VdfLibraries(vdf, libs + n, 16 - n);
        free(vdf);
    }
    for (i = 0; i < n; i++) {
        char *acf, dir[MAX_PATH];
        sprintf(path, "%s\\steamapps\\appmanifest_%s.acf", libs[i], app);
        if (!(acf = ReadText(path, NULL))) continue;
        if (VdfValue(acf, "installdir", dir, sizeof dir) && strlen(libs[i]) + strlen(dir) + 20 < (size_t)size) {
            sprintf(folder, "%s\\steamapps\\common\\%s", libs[i], dir);
            free(acf);
            return 1;
        }
        free(acf);
    }
    return 0;
}

static int FindGog(const char *name, char *folder, int size)
{
    HKEY root;
    char sub[64], key[128], title[128];
    DWORD i;
    int found = 0;
    if (RegOpenKeyEx(HKEY_LOCAL_MACHINE, "Software\\GOG.com\\Games", 0, KEY_READ, &root) != ERROR_SUCCESS) return 0;
    for (i = 0; !found && RegEnumKey(root, i, sub, sizeof sub) == ERROR_SUCCESS; i++) {
        sprintf(key, "Software\\GOG.com\\Games\\%s", sub);
        if (RegStr(HKEY_LOCAL_MACHINE, key, "gameName", title, sizeof title) && StrStrI(title, name) &&
            RegStr(HKEY_LOCAL_MACHINE, key, "path", folder, (DWORD)size))
            found = 1;
    }
    RegCloseKey(root);
    return found;
}

/* Whether folder holds d's file, or the other game the row serves. */
static int HasIn(const char *folder, const GameDef *d)
{
    char path[MAX_PATH * 2];
    if (!folder[0]) return 0;
    sprintf(path, "%s\\%s", folder, d->file);
    if (Exists(path)) return 1;
    if (!d->altFile) return 0;
    sprintf(path, "%s\\%s", folder, d->altFile);
    return Exists(path);
}

static int Has(const Game *g) { return HasIn(g->folder, g->def); }

static void Inspect(Game *g);

/* opnheat.ini's folder keys for a game: folder, folder2 ... folder8. */
static void FolderKey(int slot, char *key) { if (slot <= 1) strcpy(key, "folder"); else sprintf(key, "folder%d", slot); }

/* Add a copy of game d at folder unless it's already listed. */
static int AddCopy(Game *out, int n, int max, const GameDef *d, const char *folder, const char *source, int slot)
{
    int i;
    Game *g;
    char f[MAX_PATH];
    if (n >= max || !folder[0]) return n;
    strncpy(f, folder, sizeof f - 1);
    f[sizeof f - 1] = 0;
    Tidy(f);
    for (i = 0; i < n; i++) if (out[i].def == d && !stricmp(out[i].folder, f)) return n;
    g = &out[n];
    memset(g, 0, sizeof *g);
    g->def = d;
    strcpy(g->folder, f);
    strcpy(g->source, source);
    g->slot = slot;
    if (Has(g)) Inspect(g);
    else if (slot) g->state = ST_MISSING;        /* one the player set that's gone: show it */
    else return n;                               /* a stale record elsewhere: not this game */
    return n + 1;
}

int GamesFind(Game *out, int max, const char *ini)
{
    int i, n = 0;
    for (i = 0; i < GAME_COUNT; i++) {
        const GameDef *d = &gameDefs[i];
        int first = n, slot;
        char folder[MAX_PATH], key[16];
        /* Folders the player set win; without any, every copy found is listed. */
        for (slot = 1; slot <= MAX_COPIES; slot++) {
            FolderKey(slot, key);
            GetPrivateProfileString(d->id, key, "", folder, sizeof folder, ini);
            n = AddCopy(out, n, max, d, folder, "opnheat.ini", slot);
        }
        if (n == first) {
            if (d->gogName && FindGog(d->gogName, folder, sizeof folder)) n = AddCopy(out, n, max, d, folder, "GOG", 0);
            if (d->steamApp && FindSteam(d->steamApp, folder, sizeof folder)) n = AddCopy(out, n, max, d, folder, "Steam", 0);
            if (d->retailKey && RegStr(HKEY_LOCAL_MACHINE, d->retailKey, "Folder", folder, sizeof folder)) n = AddCopy(out, n, max, d, folder, "retail", 0);
            if (d->localDir) {
                char base[MAX_PATH];
                DWORD got = GetEnvironmentVariable("LOCALAPPDATA", base, sizeof base);
                if (got && got < sizeof base && strlen(base) + strlen(d->localDir) + 2 < sizeof folder) {
                    sprintf(folder, "%s\\%s", base, d->localDir);
                    n = AddCopy(out, n, max, d, folder, "AppData", 0);
                }
            }
            if (d->rootDir && GetWindowsDirectory(folder, sizeof folder) >= 3 && strlen(d->rootDir) < 12) {
                sprintf(folder + 3, "%s", d->rootDir);        /* C:\ and the folder */
                n = AddCopy(out, n, max, d, folder, folder, 0);
            }
        }
        if (n == first && n < max) {             /* not found: one row to say so */
            memset(&out[n], 0, sizeof out[n]);
            out[n].def = d;
            out[n].state = ST_MISSING;
            n++;
        }
    }
    return n;
}

/* Write the game's folder list to opnheat.ini: the copies listed now (rows first..last of games),
 * with row `row` changed to folder ("" removes it), or folder added when row is -1. Once a game
 * has a list there, detection is skipped for it. Returns 0, or 1 if the folder doesn't hold the
 * game's file. */
int GamesSetFolder(const Game *games, int count, int row, const GameDef *d, const char *folder, const char *ini)
{
    char key[16], f[MAX_PATH], path[MAX_PATH * 2];
    int i, slot = 1;
    strncpy(f, folder, sizeof f - 1);
    f[sizeof f - 1] = 0;
    Tidy(f);
    if (f[0] && !HasIn(f, d)) return 1;
    for (i = 0; i < count && slot <= MAX_COPIES; i++) {
        const char *keep;
        if (games[i].def != d) continue;
        keep = i == row ? f : games[i].folder;
        if (!keep[0]) continue;
        FolderKey(slot++, key);
        WritePrivateProfileString(d->id, key, keep, ini);
    }
    if (row < 0 && f[0] && slot <= MAX_COPIES) { FolderKey(slot++, key); WritePrivateProfileString(d->id, key, f, ini); }
    for (; slot <= MAX_COPIES; slot++) { FolderKey(slot, key); WritePrivateProfileString(d->id, key, NULL, ini); }
    return 0;
}

/* Where the file is, and (for byte games) its backup. */
static void Paths(const Game *g, char *file, char *backup)
{
    sprintf(file, "%s\\%s", g->folder, g->def->file);
    sprintf(backup, "%s.heat-backup", file);
}

static const char *UbSection(const Game *g)
{
    return g->variant == 227 ? "UBrowserServerListWindow UBrowserAll" : "UBrowserAll";
}

static int HostsState(Game *g);

static void Inspect(Game *g)
{
    char file[MAX_PATH * 2], backup[MAX_PATH * 2 + 16];
    Paths(g, file, backup);
    if (g->def->kind == GK_HOSTS) {
        g->state = HostsState(g);
    } else if (g->def->kind == GK_BYTES) {
        HANDLE f = CreateFile(file, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
        DWORD size, got;
        unsigned char *buf;
        g->state = ST_UNKNOWN;
        if (f == INVALID_HANDLE_VALUE) return;
        size = GetFileSize(f, NULL);
        buf = size == 0xFFFFFFFF ? NULL : (unsigned char *)malloc(size ? size : 1);
        if (buf && ReadFile(f, buf, size, &got, NULL) && got == size) {
            g->state = BytesState(g, buf, (long)size);
            if (!strcmp(g->def->id, "ut3")) Ut3Version(g, buf, (long)size);
        }
        free(buf);
        CloseHandle(f);
        if (!strcmp(g->def->id, "swrc")) {
            char sysini[MAX_PATH * 2], v[8];
            sprintf(sysini, "%s\\GameData\\System\\System.ini", g->folder);
            GetPrivateProfileString("IpDrv.MasterServerUplink", "AdvertiseServer", "", v, sizeof v, sysini);
            g->hosting = g->state == ST_PATCHED && !strcmp(v, "2");
        }
    } else {
        char *t = ReadText(file, NULL), v[16];
        long s, e;
        if (!t) { g->state = ST_UNKNOWN; return; }
        if (!strcmp(g->def->id, "ut99") && IniGet(t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", v, sizeof v))
            g->variant = 469;
        if (!strcmp(g->def->id, "unreal") && Section(t, "UBrowserServerListWindow UBrowserAll", &s, &e))
            g->variant = 227;
        {
            const char *sec = !strncmp(g->def->id, "ut200", 5) ? "IpDrv.MasterServerLink" : UbSection(g);
            const char *a1 = !strncmp(g->def->id, "ut200", 5) ? UE2_ADDR : UB_ADDR;
            const char *a2 = !strncmp(g->def->id, "ut200", 5) ? UE2_ADDR2 : UB_ADDR2;
            int has1 = IniHas(t, sec, a1), has2 = IniHas(t, sec, a2);
            g->state = has1 && has2 ? ST_PATCHED : ST_ORIGINAL;
            g->partial = has1 != has2;
        }
        if (!strcmp(g->def->id, "ut99")) {
            g->hosting = IniHas(t, "Engine.GameEngine", UB_ADDR) && IniHas(t, "Engine.GameEngine", UB_ADDR2);
            if (g->state == ST_PATCHED && g->variant == 469 &&
                (!IniGet(t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", v, sizeof v) || stricmp(v, "True")))
                g->state = ST_ORIGINAL;          /* 469 would replace the list at the next start */
        }
        free(t);
    }
}

const char *GameStateText(const Game *g)
{
    switch (g->state) {
    case ST_MISSING:  return "not found";
    case ST_ORIGINAL: return g->variant == UT3_MIXED ? "not set up, and it doesn't look like 2.1: see below"
                           : g->edited ? "not set up (another patch changed its server names)"
                           : !g->partial ? "not set up"
                           : g->def->kind != GK_HOSTS ? "set up for one OpnHeat master: Apply adds the other"
                           : g->partial == 2 ? "set up for THUG Pro only: Apply adds reTHAWed's"
                           : g->partial == 3 ? "set up with older lines: Apply adds the missing ones"
                           : "set up for an old OpnHeat address: Apply updates it";
    case ST_PATCHED:  return g->variant == UT3_MIXED ? "set up for OpnHeat, but it doesn't look like 2.1: see below"
                           : g->hosting ? "set up for OpnHeat, hosting too" : "set up for OpnHeat";
    default:          return g->variant == UT3_OLD ? "needs Epic's 2.1 patch first: see below"
                           : "a version OpnHeat Patcher doesn't know: left alone";
    }
}

/* ------------------------------------------------------------ describe */

static const char ut3Get21[] =
    "    1. Install Epic's 2.1 patch (UT3Patch5.exe): the link is on www.opnheat.net/games/ut3\r\n"
    "    2. Open OpnHeat Patcher again.\r\n";

void GameDescribe(const Game *g, int host, char *out, int size)
{
    char line[MAX_PATH * 2 + 200];
    const char *id = g->def->id;
    host = host && g->def->hostText;           /* only games with a hosting option */
    out[0] = 0;
    sprintf(line, "%s\r\n", g->def->title);
    Append(out, size, line);
    if (g->state == ST_UNKNOWN) {
        if (strcmp(id, "ut3"))
            Append(out, size, "  Left alone: its file isn't a version this patcher knows.\r\n");
        else {
            Append(out, size, g->variant == UT3_OLD
                ? "  Left alone for now: this copy is older than 2.1, or its UT3.exe has been changed.\r\n"
                : "  Left alone: its UT3.exe isn't one this patcher knows. Epic's 2.1 patch replaces it.\r\n");
            Append(out, size, ut3Get21);
        }
        return;
    }
    if (g->variant == UT3_MIXED) {
        Append(out, size, "  Its game files don't look like 2.1's, so it may not work with 2.1 servers. To fix that:\r\n");
        Append(out, size, ut3Get21);
    }
    if (g->state == ST_PATCHED && !(host && !g->hosting)) { Append(out, size, "  Already set up. Nothing to do.\r\n"); return; }
    if (g->def->kind == GK_HOSTS) {
        char path[MAX_PATH + 32], name[48];
        int i;
        HostsPath(path);
        sprintf(line, "  In the hosts file (%s), %sadd these %d lines,\r\n"
                      "  sending OpenSpy's names to OpnHeat's master for THUG Pro and reTHAWed:\r\n",
                path, g->partial == 2 ? "replace THUG Pro's lines with both games': "
                      : g->partial == 3 ? "replace OpnHeat's older lines: "
                      : g->partial ? "replace OpnHeat's old lines: " : "", HOSTS_NAMES);
        Append(out, size, line);
        sprintf(line, "    %s\r\n", HOSTS_BEGIN_LINE);
        Append(out, size, line);
        for (i = 0; i < HOSTS_NAMES; i++) {
            HostsName(i, name);
            sprintf(line, "    %s %s\r\n", ThugIp(), name);
            Append(out, size, line);
        }
        sprintf(line, "    %s\r\n", HOSTS_END_LINE);
        Append(out, size, line);
        Append(out, size, "  The hosts file is copied to hosts.heat-backup first (once). Nothing in either\r\n"
                          "  game's folder changes. Windows asks for administrator rights for this step.\r\n");
        return;
    }
    if (!strcmp(id, "swrc")) {
        if (g->state != ST_PATCHED) {
            Append(out, size,
                "  Copy GameData\\System\\GameSpyMgr.dll to GameSpyMgr.dll.heat-backup\r\n"
                "  In GameSpyMgr.dll, change 3 server names (30 bytes):\r\n"
                "    %s.available.gamespy.com -> %s.available.opnheat.net\r\n"
                "    %s.master.gamespy.com    -> %s.master.opnheat.net\r\n"
                "    %s.ms%d.gamespy.com      -> %s.ms%d.opnheat.net\r\n"
                "  The in-game server list then shows OpnHeat's servers.\r\n");
        }
        if (host && !g->hosting)
            Append(out, size, "  In GameData\\System\\System.ini, [IpDrv.MasterServerUplink]:\r\n"
                              "    AdvertiseServer=2 (servers announce themselves to OpnHeat)\r\n");
    } else if (!strcmp(id, "ut3")) {
        Append(out, size,
            "  Copy Binaries\\UT3.exe to UT3.exe.heat-backup (about 28 MB)\r\n"
            "  In UT3.exe, change ");
        if (g->edited) {
            int i;
            sprintf(line, "the 5 server names another patch put there (%d bytes) to u3.opnheat.net:\r\n", g->edited);
            Append(out, size, line);
            for (i = 0; i < UT3_COPIES; i++) {
                sprintf(line, "    %s\r\n", g->was[i][0] ? g->was[i] : "(empty)");
                Append(out, size, line);
            }
            if (g->web) {
                sprintf(line, "  Those bytes include putting gamespy.com back in %d web address%s that patch changed\r\n"
                              "  too, as in Epic's own file. The game doesn't need them.\r\n", g->web, g->web == 1 ? "" : "es");
                Append(out, size, line);
            }
            Append(out, size, "  The rest of it is exactly 2.1's. Undo puts this same file back, with those names.\r\n");
        } else Append(out, size, g->variant == UT3_DISC
            ? "GameSpy's 5 server names (91 bytes) to u3.opnheat.net:\r\n"
              "    %s.available.gamespy.com, %s.master.gamespy.com, %s.ms%d.gamespy.com,\r\n"
              "    gpcm.gamespy.com, gpsp.gamespy.com\r\n"
            : "5 copies of one server name (55 bytes):\r\n"
              "    u3.epicgames.com -> u3.opnheat.net\r\n");
        Append(out, size,
            "  Signing in then uses OpnHeat: any name, and the password opnheat.\r\n"
            "  Servers start with -login=<name> -password=opnheat (the name is what the list shows);\r\n"
            "  on a PC with WSL, Hyper-V or a VPN, add -multihome=<the PC's LAN address>.\r\n");
    } else if (!strncmp(id, "ut200", 5)) {
        sprintf(line,
            "  Copy %s to %s.heat-backup (once)\r\n"
            "  In it, [IpDrv.MasterServerLink], add after the masters already listed (any not there yet):\r\n"
            "    %s\r\n"
            "    %s\r\n"
            "  Masters already there stay. Servers from this copy announce to them too.\r\n",
            g->def->file, strrchr(g->def->file, '\\') + 1, UE2_LINE, UE2_LINE2);
        Append(out, size, line);
    } else if (!strcmp(id, "ut99")) {
        sprintf(line,
            "  Copy System\\UnrealTournament.ini to UnrealTournament.ini.heat-backup (once)\r\n"
            "  In it, [UBrowserAll], add after the masters already listed (any not there yet):\r\n"
            "    ListFactories[n]=%s\r\n"
            "    ListFactories[n+1]=%s\r\n", UT99_FACT, UT99_FACT2);
        if (g->state != ST_PATCHED || g->variant == 469) Append(out, size, line);
        if (g->variant == 469)
            Append(out, size, "  OldUnreal's patch (469) replaces this list from its own online list at every start,\r\n"
                              "  so also set bKeepMasterServer=True in [UBrowser.UBrowserMainClientWindow].\r\n"
                              "  OldUnreal's later changes to its list then won't reach this copy.\r\n");
        if (host && !g->hosting) {
            sprintf(line, "  In [Engine.GameEngine], add (any not there yet):\r\n    %s\r\n    %s\r\n", UT99_UPLINK, UT99_UPLINK2);
            Append(out, size, line);
        }
    } else {
        if (g->variant == 227)
            sprintf(line, "  Copy System\\Unreal.ini to Unreal.ini.heat-backup (once)\r\n"
                          "  In it, [UBrowserServerListWindow UBrowserAll], add (any not there yet):\r\n"
                          "    ListFactories=%s\r\n    ListFactories=%s\r\n", UNR_FACT, UNR_FACT2);
        else
            sprintf(line, "  Copy System\\Unreal.ini to Unreal.ini.heat-backup (once)\r\n"
                          "  In it, [UBrowserAll], add after the masters already listed (any not there yet):\r\n"
                          "    ListFactories[n]=%s\r\n    ListFactories[n+1]=%s\r\n", UNR_FACT, UNR_FACT2);
        Append(out, size, line);
    }
}

/* ------------------------------------------------------------ apply and undo */

static void Report(char *report, int size, const Game *g, const char *what)
{
    char line[400];
    sprintf(line, "%s: %s\r\n", g->def->title, what);
    Append(report, size, line);
}

/* Undo's records for one copy of a game live in opnheat.ini's "[<id> <folder>]" section. */
static void Rec(const Game *g, char *sec) { sprintf(sec, "%s %s", g->def->id, g->folder); }

static void Remember(const char *ini, const Game *g, const char *key, const char *value)
{
    char was[16], sec[MAX_PATH + 16];
    Rec(g, sec);
    GetPrivateProfileString(sec, key, "", was, sizeof was, ini);
    if (!was[0]) WritePrivateProfileString(sec, key, value[0] ? value : "(none)", ini);
}

static void Recall(const char *ini, const Game *g, const char *key, char *out, int size)
{
    char sec[MAX_PATH + 16];
    Rec(g, sec);
    GetPrivateProfileString(sec, key, "", out, size, ini);
}

static void Forget(const char *ini, const Game *g, const char *key)
{
    char sec[MAX_PATH + 16];
    Rec(g, sec);
    WritePrivateProfileString(sec, key, NULL, ini);
}

/* ------------------------------------------------------------ hosts (THUG Pro and reTHAWed) */

/* The OpenSpy names THUG Pro and reTHAWed ask for: nine services (reTHAWed's heartbeats go to plain
 * master), then each gamename's (THUG Pro's two, then reTHAWed's) available, master and ms0-ms19
 * names. */
void HostsName(int i, char *out)
{
    static const char *first[] = { "gpcm", "gpsp", "peerchat", "natneg1", "natneg2", "natneg3", "gamestats", "motd", "master" };
    static const char *game[] = { "thugpro", "thps6pc", "rethawed" };
    if (i < 9) { sprintf(out, "%s.openspy.net", first[i]); return; }
    i -= 9;
    if (i % 22 == 0) sprintf(out, "%s.available.openspy.net", game[i / 22]);
    else if (i % 22 == 1) sprintf(out, "%s.master.openspy.net", game[i / 22]);
    else sprintf(out, "%s.ms%d.openspy.net", game[i / 22], i % 22 - 2);
}

static int LineIs(const char *line, const char *prefix) { return !strncmp(line, prefix, strlen(prefix)); }

/* Our block's lines out of text (every block, and the scripts' and tests' too, which share the
 * markers), and with add, a new block at the end pointing at ip. 0 if a marker line has no
 * partner: then nothing changes. */
int HostsEdit(char **text, const char *ip, int add)
{
    char *t = *text, *out, *o, *p, *from = NULL;
    int opens = 0, closes = 0, i;
    size_t need;
    for (p = t; *p; ) {
        if (LineIs(p, HOSTS_BEGIN)) opens++;
        else if (LineIs(p, HOSTS_END)) closes++;
        p = strchr(p, '\n');
        if (!p) break;
        p++;
    }
    if (opens != closes) return 0;
    need = strlen(t) + 3 + (add ? (size_t)(HOSTS_NAMES + 2) * 64 : 0);
    if (!(out = (char *)malloc(need))) return 0;
    o = out;
    for (p = t; *p; ) {
        char *next = strchr(p, '\n');
        size_t len = next ? (size_t)(next - p + 1) : strlen(p);
        if (!from && LineIs(p, HOSTS_BEGIN)) from = p;
        if (!from) { memcpy(o, p, len); o += len; }
        else if (LineIs(p, HOSTS_END)) from = NULL;
        p += len;
    }
    *o = 0;
    if (add) {
        char name[48];
        if (o > out && o[-1] != '\n') { strcpy(o, "\r\n"); o += 2; }
        o += sprintf(o, "%s\r\n", HOSTS_BEGIN_LINE);
        for (i = 0; i < HOSTS_NAMES; i++) {
            HostsName(i, name);
            o += sprintf(o, "%s %s\r\n", ip, name);
        }
        o += sprintf(o, "%s\r\n", HOSTS_END_LINE);
    }
    free(t);
    *text = out;
    return 1;
}

/* Whether a block's line names name: "<address> <name>". */
static int LineNames(const char *q, const char *name)
{
    size_t n = strlen(name);
    while (*q && *q != ' ' && *q != '\t' && *q != '\n') q++;
    while (*q == ' ' || *q == '\t') q++;
    return !strncmp(q, name, n) && (q[n] == '\r' || q[n] == '\n' || !q[n]);
}

/* Whether our block is in text (2 with every name; 1 without reTHAWed's: THUG Pro's old block; 3
 * with reTHAWed's but not every name), and the address its lines point at. */
int HostsBlockIp(const char *text, char *ip, int size)
{
    const char *p = text;
    while (p && *p) {
        if (LineIs(p, HOSTS_BEGIN)) {
            const char *q = strchr(p, '\n'), *e;
            char name[48], seen[HOSTS_NAMES];
            int n, i, all = 1, rt = 0;
            ip[0] = 0;
            if (!q) return 1;
            q++;
            for (e = q; *e && *e != ' ' && *e != '\t' && *e != '\r' && *e != '\n'; e++) ;
            n = (int)(e - q);
            if (n < size) { memcpy(ip, q, n); ip[n] = 0; }
            memset(seen, 0, sizeof seen);
            for (; q && *q && !LineIs(q, HOSTS_END); q = strchr(q, '\n'), q = q ? q + 1 : NULL)
                for (i = 0; i < HOSTS_NAMES; i++) {
                    HostsName(i, name);
                    if (!seen[i] && LineNames(q, name)) { seen[i] = 1; break; }
                }
            for (i = 0; i < HOSTS_NAMES; i++) {
                HostsName(i, name);
                if (!seen[i]) all = 0;
                else if (!strncmp(name, "rethawed.", 9)) rt = 1;
            }
            return all ? 2 : rt ? 3 : 1;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    return 0;
}

static int IsNT(void) { return !(GetVersion() & 0x80000000); }

/* The hosts file: drivers\etc in the system folder on NT (32-bit programs see the real one: it's
 * outside 64-bit Windows' file redirection), the Windows folder on 95, 98 and ME. */
static void HostsPath(char *out)
{
    if (IsNT()) { GetSystemDirectory(out, MAX_PATH); strcat(out, "\\drivers\\etc\\hosts"); }
    else { GetWindowsDirectory(out, MAX_PATH); strcat(out, "\\hosts"); }
}

/* THUG Pro's master's address, looked up once (WSOCK32, loaded only for this). */
static const char *ThugIp(void)
{
    static char ip[16];
    typedef int (PASCAL *Startup)(WORD, WSADATA *);
    typedef struct hostent *(PASCAL *ByName)(const char *);
    typedef int (PASCAL *Cleanup)(void);
    HMODULE ws;
    if (ip[0]) return ip;
    strcpy(ip, THUG_MASTER);
    if ((ws = LoadLibrary("wsock32.dll")) != NULL) {
        Startup start = (Startup)GetProcAddress(ws, "WSAStartup");
        ByName byName = (ByName)GetProcAddress(ws, "gethostbyname");
        Cleanup clean = (Cleanup)GetProcAddress(ws, "WSACleanup");
        WSADATA wsa;
        if (start && byName && clean && start(MAKEWORD(1, 1), &wsa) == 0) {
            struct hostent *h = byName(THUG_LOOKUP);
            if (h && h->h_addrtype == AF_INET && h->h_length == 4 && h->h_addr_list[0]) {
                unsigned char *a = (unsigned char *)h->h_addr_list[0];
                sprintf(ip, "%u.%u.%u.%u", a[0], a[1], a[2], a[3]);
            }
            clean();
        }
        FreeLibrary(ws);
    }
    return ip;
}

/* Change the hosts file here and now: 0 done, 1 a marker without its partner, 2 can't write. */
static int HostsWrite(int add)
{
    char path[MAX_PATH + 32], backup[MAX_PATH + 48], *t;
    HostsPath(path);
    t = ReadText(path, NULL);
    if (!t && !(t = (char *)calloc(1, 1))) return 2;
    if (!HostsEdit(&t, ThugIp(), add)) { free(t); return 1; }
    sprintf(backup, "%s.heat-backup", path);
    if (add && Exists(path)) CopyFile(path, backup, TRUE);    /* once: the hosts file as it was first */
    if (!WriteBytes(path, t, (long)strlen(t))) { free(t); return 2; }
    free(t);
    return 0;
}

int GamesHostsCommand(const char *mode)
{
    return HostsWrite(!stricmp(mode, "add"));
}

/* Run this program again as administrator with args, and wait for it. Windows asks the player
 * first. Its exit code, or -1 if it didn't run (the player said no). */
static int RunElevated(const char *args)
{
    typedef BOOL (WINAPI *Exec)(SHELLEXECUTEINFO *);
    SHELLEXECUTEINFO sei;
    char exe[MAX_PATH];
    HMODULE sh;
    Exec exec;
    DWORD code = (DWORD)-1;
    if (!(sh = LoadLibrary("shell32.dll"))) return -1;
    if (!(exec = (Exec)GetProcAddress(sh, "ShellExecuteExA"))) { FreeLibrary(sh); return -1; }
    GetModuleFileName(NULL, exe, sizeof exe);
    memset(&sei, 0, sizeof sei);
    sei.cbSize = sizeof sei;
    sei.fMask = SEE_MASK_NOCLOSEPROCESS;
    sei.lpVerb = "runas";
    sei.lpFile = exe;
    sei.lpParameters = args;
    sei.nShow = SW_HIDE;
    if (exec(&sei) && sei.hProcess) {
        WaitForSingleObject(sei.hProcess, INFINITE);
        GetExitCodeProcess(sei.hProcess, &code);
        CloseHandle(sei.hProcess);
    }
    FreeLibrary(sh);
    return (int)code;
}

/* Whether the hosts file sends THUG Pro and reTHAWed to OpnHeat now. */
static int HostsState(Game *g)
{
    char path[MAX_PATH + 32], ip[32], *t;
    int there;
    HostsPath(path);
    g->partial = 0;
    if (!(t = ReadText(path, NULL))) return ST_ORIGINAL;
    there = HostsBlockIp(t, ip, sizeof ip);
    free(t);
    if (!there) return ST_ORIGINAL;
    if (strcmp(ip, ThugIp())) { g->partial = 1; return ST_ORIGINAL; }
    if (there != 2) { g->partial = there == 1 ? 2 : 3; return ST_ORIGINAL; }
    return ST_PATCHED;
}

/* Add or remove the lines, as administrator if Windows needs that. */
static int HostsChange(const Game *g, int add, char *report, int size)
{
    int r = HostsWrite(add);
    if (r == 2 && IsNT()) r = RunElevated(add ? "/thughosts:add" : "/thughosts:remove");
    switch (r) {
    case 0:  Report(report, size, g, add ? "the hosts file now sends both games to OpnHeat." : "OpnHeat's lines are out of the hosts file."); return 0;
    case 1:  Report(report, size, g, "the hosts file has an OpnHeat marker line without its partner: fix it by hand. Nothing changed."); return 1;
    case -1: Report(report, size, g, "Windows didn't give administrator rights. Nothing changed."); return 1;
    default: Report(report, size, g, "can't write the hosts file (is security software guarding it?). Nothing changed."); return 1;
    }
}

/* The game's file as it should be: bytes patched, or the ini with our lines. ini (opnheat.ini)
 * gets the values Undo will put back; NULL when only saving copies. *added says which lines were
 * added (ADDED_LIST, ADDED_HOST), so Undo removes only those, never ones the player had. */
#define ADDED_LIST  1
#define ADDED_HOST  2
#define ADDED_LIST2 4  /* the second master's line(s) */
#define ADDED_HOST2 8

/* Add a UBrowser factory line for fact to sec unless addr is already there: numbered at the first
 * free index, or unnumbered for Unreal 227. */
static int AddFactory(char **t, const Game *g, const char *addr, const char *fact, int flag, int *added)
{
    char line[512];
    const char *sec = UbSection(g);
    if (IniHas(*t, sec, addr)) return 1;
    if (g->variant == 227) {
        sprintf(line, "ListFactories=%s", fact);
    } else {
        int n = IniNextIndex(*t, sec, "ListFactories");
        if (n < 0) return 0;
        sprintf(line, "ListFactories[%d]=%s", n, fact);
    }
    *added |= flag;
    return IniInsert(t, sec, "ListFactories", line);
}
static int Build(const Game *g, int host, const char *ini, char **out, long *outLen, int *added, char *report, int size)
{
    char file[MAX_PATH * 2], backup[MAX_PATH * 2 + 16], v[16];
    char *t;
    long len;
    int ok = 1;
    *added = 0;
    Paths(g, file, backup);
    if (!(t = ReadText(file, &len))) { Report(report, size, g, "can't read its file. Nothing changed."); return 1; }
    if (g->def->kind == GK_BYTES) {
        int st = BytesState(g, (unsigned char *)t, len);
        if (st == ST_ORIGINAL) {
            if (!strcmp(g->def->id, "swrc")) {
                int already;
                HeatPatch((unsigned char *)t, len, &already);
            } else Ut3Set((unsigned char *)t, len);
        } else if (st != ST_PATCHED) {
            free(t);
            Report(report, size, g, "not a version this patcher knows. Nothing changed.");
            return 1;
        }
        *out = t;
        *outLen = len;
        return 0;
    }
    if (!strncmp(g->def->id, "ut200", 5)) {
        if (!IniHas(t, "IpDrv.MasterServerLink", UE2_ADDR)) {
            ok = IniInsert(&t, "IpDrv.MasterServerLink", "MasterServerList", UE2_LINE);
            *added |= ADDED_LIST;
        }
        if (ok && !IniHas(t, "IpDrv.MasterServerLink", UE2_ADDR2)) {
            ok = IniInsert(&t, "IpDrv.MasterServerLink", "MasterServerList", UE2_LINE2);
            *added |= ADDED_LIST2;
        }
    } else if (!strcmp(g->def->id, "ut99")) {
        ok = AddFactory(&t, g, UB_ADDR, UT99_FACT, ADDED_LIST, added) &&
             AddFactory(&t, g, UB_ADDR2, UT99_FACT2, ADDED_LIST2, added);
        if (ok && g->variant == 469) {
            IniGet(t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", v, sizeof v);
            if (ini) Remember(ini, g, "keepmaster_was", v);
            ok = IniSet(&t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", "True");
        }
        if (ok && host && !IniHas(t, "Engine.GameEngine", UB_ADDR)) {
            ok = IniInsert(&t, "Engine.GameEngine", "ServerActors", UT99_UPLINK);
            *added |= ADDED_HOST;
        }
        if (ok && host && !IniHas(t, "Engine.GameEngine", UB_ADDR2)) {
            ok = IniInsert(&t, "Engine.GameEngine", "ServerActors", UT99_UPLINK2);
            *added |= ADDED_HOST2;
        }
    } else {
        ok = AddFactory(&t, g, UB_ADDR, UNR_FACT, ADDED_LIST, added) &&
             AddFactory(&t, g, UB_ADDR2, UNR_FACT2, ADDED_LIST2, added);
    }
    if (!ok) { free(t); Report(report, size, g, "its ini isn't laid out as expected. Nothing changed."); return 1; }
    *out = t;
    *outLen = (long)strlen(t);
    return 0;
}

/* Republic Commando's System.ini with AdvertiseServer=2, for hosting. */
static char *RcHostIni(const Game *g, const char *ini, char *path, long *len)
{
    char v[16], *t;
    sprintf(path, "%s\\GameData\\System\\System.ini", g->folder);
    if (!(t = ReadText(path, NULL))) return NULL;
    IniGet(t, "IpDrv.MasterServerUplink", "AdvertiseServer", v, sizeof v);
    if (ini) Remember(ini, g, "advertise_was", v);
    if (!IniSet(&t, "IpDrv.MasterServerUplink", "AdvertiseServer", "2")) { free(t); return NULL; }
    *len = (long)strlen(t);
    return t;
}

int GameApply(const Game *g, int host, const char *ini, char *report, int size)
{
    char file[MAX_PATH * 2], backup[MAX_PATH * 2 + 16];
    char *buf;
    long len;
    int added;
    host = host && g->def->hostText;
    if (g->state == ST_MISSING || g->state == ST_UNKNOWN) { Report(report, size, g, "left alone."); return 1; }
    if (g->state == ST_PATCHED && !(host && !g->hosting)) { Report(report, size, g, "already set up."); return 0; }
    if (g->def->kind == GK_HOSTS) return HostsChange(g, 1, report, size);
    if (Build(g, host, ini, &buf, &len, &added, report, size)) return 1;
    Paths(g, file, backup);
    /* A byte game's file that isn't set up is an original, so it replaces any older backup: the
     * game may have been updated since (UT3's 2.1 patch puts in a new UT3.exe). */
    if (g->def->kind == GK_BYTES && g->state == ST_ORIGINAL ? !CopyFile(file, backup, FALSE)
                                                            : !Exists(backup) && !CopyFile(file, backup, TRUE)) {
        free(buf);
        Report(report, size, g, "can't make the backup (is the folder read-only?). Nothing changed.");
        return 1;
    }
    if (!WriteBytes(file, buf, len)) {
        free(buf);
        if (g->def->kind == GK_BYTES) CopyFile(backup, file, FALSE);
        Report(report, size, g, "can't write its file. Is the game running? Nothing changed.");
        return 1;
    }
    free(buf);
    if (added & ADDED_LIST)  Remember(ini, g, "added_list", "1");
    if (added & ADDED_HOST)  Remember(ini, g, "added_host", "1");
    if (added & ADDED_LIST2) Remember(ini, g, "added_list2", "1");
    if (added & ADDED_HOST2) Remember(ini, g, "added_host2", "1");
    if (!strcmp(g->def->id, "swrc") && host && !g->hosting) {
        char sysini[MAX_PATH * 2];
        char *t = RcHostIni(g, ini, sysini, &len);
        if (!t || !WriteBytes(sysini, t, len)) {
            free(t);
            Report(report, size, g, "set up to join, but System.ini couldn't be changed for hosting.");
            return 1;
        }
        free(t);
    }
    Report(report, size, g, "set up for OpnHeat.");
    return 0;
}

/* Make every folder on the way to path. */
static void MakeDirs(const char *path)
{
    char p[MAX_PATH * 2];
    char *s;
    strcpy(p, path);
    for (s = p + 3; *s; s++) if (*s == '\\') { *s = 0; CreateDirectory(p, NULL); *s = '\\'; }
}

int GameSaveCopy(const Game *g, int host, const char *outdir, char *readme, int rsize, char *report, int size)
{
    char dest[MAX_PATH * 3], line[MAX_PATH * 4];
    char *buf;
    long len;
    int added;
    host = host && g->def->hostText;
    if (g->state == ST_MISSING || g->state == ST_UNKNOWN) { Report(report, size, g, "left alone."); return 1; }
    if (g->def->kind == GK_HOSTS) {
        char hosts[MAX_PATH + 32];
        if (!(buf = (char *)calloc(1, 1)) || !HostsEdit(&buf, ThugIp(), 1)) { free(buf); Report(report, size, g, "can't make its lines."); return 1; }
        sprintf(dest, "%s\\thugpro\\hosts-lines.txt", outdir);
        MakeDirs(dest);
        if (!WriteBytes(dest, buf, (long)strlen(buf))) { free(buf); Report(report, size, g, "can't write the copy."); return 1; }
        free(buf);
        HostsPath(hosts);
        sprintf(line, "%s\r\n  Add the lines in thugpro\\hosts-lines.txt to the end of\r\n  %s\r\n"
                      "  (open Notepad as administrator to save it there)\r\n\r\n", g->def->title, hosts);
        Append(readme, rsize, line);
        Report(report, size, g, "its hosts lines saved.");
        return 0;
    }
    if (Build(g, host, NULL, &buf, &len, &added, report, size)) return 1;
    sprintf(dest, "%s\\%s\\%s", outdir, g->def->id, g->def->file);
    MakeDirs(dest);
    if (!WriteBytes(dest, buf, len)) { free(buf); Report(report, size, g, "can't write the copy."); return 1; }
    free(buf);
    sprintf(line, "%s\r\n  Copy %s\\%s\r\n  over %s\\%s\r\n  (keep the original somewhere first)\r\n",
            g->def->title, g->def->id, g->def->file, g->folder, g->def->file);
    Append(readme, rsize, line);
    if (!strcmp(g->def->id, "swrc") && host) {
        char sysini[MAX_PATH * 2];
        char *t = RcHostIni(g, NULL, sysini, &len);
        sprintf(dest, "%s\\swrc\\GameData\\System\\System.ini", outdir);
        if (t && WriteBytes(dest, t, len)) {
            sprintf(line, "  and swrc\\GameData\\System\\System.ini over %s (for hosting)\r\n", sysini);
            Append(readme, rsize, line);
        }
        free(t);
    }
    Append(readme, rsize, "\r\n");
    Report(report, size, g, "copy saved.");
    return 0;
}

int GameUndo(const Game *g, const char *ini, char *report, int size)
{
    char file[MAX_PATH * 2], backup[MAX_PATH * 2 + 16], was[16];
    const char *id = g->def->id;
    if (g->state == ST_MISSING) { Report(report, size, g, "not found."); return 1; }
    if (g->def->kind == GK_HOSTS) {
        if (g->state != ST_PATCHED && !g->partial) { Report(report, size, g, "nothing to undo."); return 0; }
        return HostsChange(g, 0, report, size);
    }
    Paths(g, file, backup);
    if (g->def->kind == GK_BYTES) {
        if (Exists(backup)) {
            if (!CopyFile(backup, file, FALSE)) { Report(report, size, g, "can't put the backup back. Is the game running?"); return 1; }
            DeleteFile(backup);
        } else if (g->state == ST_PATCHED) {
            unsigned char *buf;
            long len;
            if (!(buf = (unsigned char *)ReadText(file, &len))) { Report(report, size, g, "can't read the file."); return 1; }
            if (!strcmp(id, "swrc")) {
                static const char *n[] = { "%s.available.", "%s.master.", "%s.ms%d.", NULL };
                int i;
                for (i = 0; n[i]; i++) {
                    char a[48], b[48];
                    sprintf(a, "%sopnheat.net", n[i]);
                    sprintf(b, "%sgamespy.com", n[i]);
                    PatchReplace(buf, len, (unsigned char *)a, (unsigned char *)b, (long)strlen(a) + 1);
                }
            } else {
                unsigned char from[sizeof UT3_FROM], to[sizeof UT3_FROM];
                Ut3Names(from, to);
                PatchReplace(buf, len, to, from, sizeof UT3_FROM);
            }
            if (!WriteBytes(file, buf, len)) { free(buf); Report(report, size, g, "can't write the file. Is the game running?"); return 1; }
            free(buf);
        } else { Report(report, size, g, "nothing to undo."); return 0; }
        if (!strcmp(id, "swrc")) {
            char sysini[MAX_PATH * 2];
            Recall(ini, g, "advertise_was", was, sizeof was);
            if (was[0]) {
                sprintf(sysini, "%s\\GameData\\System\\System.ini", g->folder);
                WritePrivateProfileString("IpDrv.MasterServerUplink", "AdvertiseServer", strcmp(was, "(none)") ? was : NULL, sysini);
                Forget(ini, g, "advertise_was");
            }
        }
    } else {
        char *t;
        long len;
        int n = 0;
        if (!(t = ReadText(file, &len))) { Report(report, size, g, "can't read its ini."); return 1; }
        Recall(ini, g, "added_list", was, sizeof was);
        if (was[0]) {
            if (!strncmp(id, "ut200", 5)) n += IniRemove(&t, "IpDrv.MasterServerLink", UE2_ADDR);
            else n += IniRemove(&t, UbSection(g), UB_ADDR);
        }
        Forget(ini, g, "added_list");
        Recall(ini, g, "added_list2", was, sizeof was);
        if (was[0]) {
            if (!strncmp(id, "ut200", 5)) n += IniRemove(&t, "IpDrv.MasterServerLink", UE2_ADDR2);
            else n += IniRemove(&t, UbSection(g), UB_ADDR2);
        }
        Forget(ini, g, "added_list2");
        if (!strcmp(id, "ut99")) {
            Recall(ini, g, "added_host", was, sizeof was);
            if (was[0]) n += IniRemove(&t, "Engine.GameEngine", UB_ADDR);
            Forget(ini, g, "added_host");
            Recall(ini, g, "added_host2", was, sizeof was);
            if (was[0]) n += IniRemove(&t, "Engine.GameEngine", UB_ADDR2);
            Forget(ini, g, "added_host2");
            Recall(ini, g, "keepmaster_was", was, sizeof was);
            if (was[0] && strcmp(was, "(none)")) { IniSet(&t, "UBrowser.UBrowserMainClientWindow", "bKeepMasterServer", was); n++; }
            Forget(ini, g, "keepmaster_was");
        }
        if (n && !WriteBytes(file, t, (long)strlen(t))) { free(t); Report(report, size, g, "can't write its ini."); return 1; }
        free(t);
        if (!n) {
            Report(report, size, g, g->state == ST_PATCHED ? "OpnHeat was in its list before this patcher changed anything: left as it is."
                                                         : "nothing to undo.");
            return 0;
        }
    }
    Report(report, size, g, "put back as it was.");
    return 0;
}
