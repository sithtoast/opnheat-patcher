/* heat:// links for OpnHeat Launcher (clean-room).
 *
 * HEAT's lobby (Kibitz) lists game servers from OpnHeat, HEAT's master server, and each has a Join
 * button: a heat:// link that the browser hands to this launcher, which finds the player's own copy
 * of the game and starts it connected to the server. Patching games to use OpnHeat (their own
 * server browsers, hosting) is games.c and the setup window, which a link can only open: nothing
 * changes until the player clicks Apply there.
 *
 * Any web page can make a heat:// link, so a link is never trusted: the address must be a plain
 * IPv4 address and port, and the game is started with that and nothing else.
 *
 * Windows 95-era functions only (KERNEL32, USER32, ADVAPI32), like the rest of the launcher.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "heatlink.h"

#define APPNAME "OpnHeat Launcher"

/* Republic Commando's ids: GOG's product id and Steam's app id. */
#define RC_GOG   "Software\\GOG.com\\Games\\1421405135"
#define RC_STEAM "Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Steam App 6000"
#define RC_EXE   "GameData\\System\\SWRepublicCommando.exe"
#define RC_DLL   "GameData\\System\\GameSpyMgr.dll"
#define RC_INI   "GameData\\System\\System.ini"
#define RC_BACKUP "GameData\\System\\GameSpyMgr.dll.heat-backup"

static int Exists(const char *path) { return GetFileAttributes(path) != 0xFFFFFFFF; }

static void Say(const char *text, UINT icon) { MessageBox(NULL, text, APPNAME, MB_OK | icon | MB_SETFOREGROUND); }

static int RegRead(HKEY root, const char *sub, const char *name, char *out, DWORD size)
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

static void TrimSlash(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\\' || s[n - 1] == '/')) s[--n] = 0;
}

/* ------------------------------------------------------------ links */

static int SetKey(HKEY root, const char *sub, const char *name, const char *value)
{
    HKEY k;
    DWORD disp;
    int ok;
    if (RegCreateKeyEx(root, sub, 0, NULL, 0, KEY_WRITE, NULL, &k, &disp) != ERROR_SUCCESS) return 0;
    ok = RegSetValueEx(k, name, 0, REG_SZ, (const BYTE *)value, (DWORD)strlen(value) + 1) == ERROR_SUCCESS;
    RegCloseKey(k);
    return ok;
}

static int Register(HKEY root, const char *base, const char *command)
{
    char sub[96];
    sprintf(sub, "%sheat", base);
    if (!SetKey(root, sub, NULL, "URL:HEAT link") || !SetKey(root, sub, "URL Protocol", "")) return 0;
    sprintf(sub, "%sheat\\shell\\open\\command", base);
    return SetKey(root, sub, NULL, command);
}

int HeatRegister(void)
{
    char exe[MAX_PATH], command[MAX_PATH + 32], check[MAX_PATH + 32];
    GetModuleFileName(NULL, exe, sizeof exe);
    sprintf(command, "\"%s\" /url:\"%%1\"", exe);
    Register(HKEY_CURRENT_USER, "Software\\Classes\\", command);
    /* Windows 95/98 don't merge the user's classes in: write the machine's too, then check. */
    if (!RegRead(HKEY_CLASSES_ROOT, "heat\\shell\\open\\command", NULL, check, sizeof check) || stricmp(check, command))
        Register(HKEY_CLASSES_ROOT, "", command);
    return RegRead(HKEY_CLASSES_ROOT, "heat\\shell\\open\\command", NULL, check, sizeof check) && !stricmp(check, command);
}

static int Hex(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

int HeatDecode(const char *in, char *out, int size)
{
    int n = 0;
    while (*in) {
        int c = (unsigned char)*in++;
        if (c == '%') {
            int hi = Hex(in[0]), lo = hi < 0 ? -1 : Hex(in[1]);
            if (lo < 0) return 0;
            c = hi * 16 + lo;
            in += 2;
        }
        if (c == 0 || n >= size - 1) return 0;
        out[n++] = (char)c;
    }
    out[n] = 0;
    return 1;
}

/* Exactly "a.b.c.d:port": four numbers 0-255 without leading zeros, a port 1-65535. Nothing else
 * reaches the game's command line. */
int HeatValidAddr(const char *in, char *out, int size)
{
    const char *p = in;
    int part, port;
    for (part = 0; part < 4; part++) {
        int v = 0, digits = 0;
        if (part && *p++ != '.') return 0;
        while (*p >= '0' && *p <= '9') {
            if (digits && v == 0) return 0;          /* no leading zeros */
            v = v * 10 + (*p++ - '0');
            if (++digits > 3 || v > 255) return 0;
        }
        if (!digits) return 0;
    }
    if (*p++ != ':') return 0;
    port = 0;
    {
        int digits = 0;
        while (*p >= '0' && *p <= '9') {
            if (digits && port == 0) return 0;
            port = port * 10 + (*p++ - '0');
            if (++digits > 5 || port > 65535) return 0;
        }
        if (!digits || port < 1) return 0;
    }
    if (*p) return 0;
    if ((int)strlen(in) >= size) return 0;
    strcpy(out, in);
    return 1;
}

/* ------------------------------------------------- Republic Commando */

/* Where the game is: opnheat.ini's [swrc] folder=, else GOG's record, else Steam's. *steam says
 * whether it's the Steam copy (which must be started through Steam). */
static int FindRC(const char *ini, char *folder, int size, int *steam)
{
    char path[MAX_PATH];
    *steam = 0;
    GetPrivateProfileString("swrc", "folder", "", folder, size, ini);
    TrimSlash(folder);
    sprintf(path, "%s\\%s", folder, RC_EXE);
    if (folder[0] && Exists(path)) return 1;
    if (RegRead(HKEY_LOCAL_MACHINE, RC_GOG, "path", folder, size)) {
        TrimSlash(folder);
        sprintf(path, "%s\\%s", folder, RC_EXE);
        if (Exists(path)) return 1;
    }
    if (RegRead(HKEY_LOCAL_MACHINE, RC_STEAM, "InstallLocation", folder, size)) {
        TrimSlash(folder);
        sprintf(path, "%s\\%s", folder, RC_EXE);
        if (Exists(path)) { *steam = 1; return 1; }
    }
    folder[0] = 0;
    return 0;
}

static void NotFound(const char *ini)
{
    char msg[MAX_PATH + 300];
    sprintf(msg, "Star Wars: Republic Commando wasn't found.\n\n"
                 "OpnHeat Launcher looks for the GOG and Steam versions. If yours is somewhere else, "
                 "use Patch games for OpnHeat's Set folder..., or add this to\n%s\n\n[swrc]\nfolder=C:\\path\\to\\Republic Commando", ini);
    Say(msg, MB_ICONWARNING);
}

static int Start(char *cmd, const char *dir)
{
    STARTUPINFO si;
    PROCESS_INFORMATION pi;
    memset(&si, 0, sizeof si);
    si.cb = sizeof si;
    if (!CreateProcess(NULL, cmd, NULL, NULL, FALSE, 0, NULL, dir, &si, &pi)) return 0;
    CloseHandle(pi.hThread);
    CloseHandle(pi.hProcess);
    return 1;
}

static int JoinRC(const char *addr, const char *ini)
{
    char folder[MAX_PATH], dir[MAX_PATH], cmd[MAX_PATH * 2], msg[MAX_PATH + 64];
    int steam;
    if (!FindRC(ini, folder, sizeof folder, &steam)) { NotFound(ini); return 1; }
    if (steam) {
        char exe[MAX_PATH];
        char *s;
        if (!RegRead(HKEY_CURRENT_USER, "Software\\Valve\\Steam", "SteamExe", exe, sizeof exe)) {
            Say("This is the Steam version of Republic Commando, but Steam wasn't found.", MB_ICONWARNING);
            return 1;
        }
        for (s = exe; *s; s++) if (*s == '/') *s = '\\';
        sprintf(cmd, "\"%s\" -applaunch 6000 %s", exe, addr);
        strcpy(dir, folder);
    } else {
        sprintf(dir, "%s\\GameData\\System", folder);
        sprintf(cmd, "\"%s\\%s\" %s", folder, RC_EXE, addr);
    }
    if (!Start(cmd, dir)) {
        sprintf(msg, "Couldn't start Republic Commando (error %lu).", GetLastError());
        Say(msg, MB_ICONERROR);
        return 1;
    }
    return 0;
}

/* The game's GameSpy host names, as GameSpyMgr.dll holds them. Same length, so they swap in place. */
static const char *rcHosts[] = { "%s.available.", "%s.master.", "%s.ms%d.", NULL };

int HeatPatch(unsigned char *buf, long len, int *already)
{
    int i, done = 0;
    *already = 0;
    for (i = 0; rcHosts[i]; i++) {
        char from[48], to[48];
        long j, at = -1, n;
        int count = 0, patched = 0;
        sprintf(from, "%sgamespy.com", rcHosts[i]);
        sprintf(to, "%sopnheat.net", rcHosts[i]);
        n = (long)strlen(from) + 1;                  /* with its NUL */
        for (j = 0; j + n <= len; j++) {
            if (!memcmp(buf + j, from, n)) { count++; at = j; }
            else if (!memcmp(buf + j, to, n)) patched++;
        }
        if (count == 1) { memcpy(buf + at, to, n); done++; }
        else if (count == 0 && patched == 1) (*already)++;
        else return -1;                              /* not the file we know */
    }
    return done + *already;
}

int HeatUrl(const char *url, const char *ini, int *setup)
{
    char u[256], addr[32];
    const char *p;
    int n;
    if (!HeatDecode(url, u, sizeof u) || strnicmp(u, "heat://", 7)) goto bad;
    p = u + 7;
    n = (int)strlen(u);
    if (n > 7 && u[n - 1] == '/') u[n - 1] = 0;      /* browsers may add one */
    if (!strnicmp(p, "join/swrc/", 10)) {
        if (!HeatValidAddr(p + 10, addr, sizeof addr)) goto bad;
        return JoinRC(addr, ini);
    }
    if (!stricmp(p, "setup")) { *setup = HEAT_SETUP; return 0; }
    if (!stricmp(p, "host/swrc")) { *setup = HEAT_SETUP_HOST_SWRC; return 0; }
bad:
    Say("That HEAT link isn't one this launcher knows. Try updating OpnHeat Launcher.", MB_ICONWARNING);
    return 1;
}
