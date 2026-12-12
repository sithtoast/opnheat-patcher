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
    printf(failed ? "%d FAILED\n" : "heatlink: all passed\n", failed);
    return failed ? 1 : 0;
}
