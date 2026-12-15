/* OpnHeat Patcher, the public build (opnheat.exe): patches GameSpy-era games to use OpnHeat and
 * opens HEAT's heat:// Join links. Windows 95 and later; KERNEL32, USER32, GDI32 and ADVAPI32 only.
 *
 *   opnheat                                        set up heat:// links, open "Patch games for OpnHeat"
 *   opnheat /setup                                 just open the window
 *   opnheat /url:"heat://join/swrc/1.2.3.4:7777"   join a Republic Commando server
 *   opnheat /url:"heat://setup"                    open the window (heat://host/swrc: RC's hosting ticked)
 *   opnheat /undo:<id>   (or /unhost:swrc)          undo every copy of one game: swrc, ut3, ut2004,
 *                                                  ut2003, ut99, unreal, thugpro
 *   opnheat /thughosts:add (or :remove)            THUG Pro's hosts lines; the patcher runs itself
 *                                                  so, as administrator, from Apply and Undo
 *   opnheat /register                              set up heat:// links and say so
 *
 * Settings live in opnheat.ini beside the exe. See README.md for every change it can make.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "heatlink.h"
#include "games.h"
#include "setup.h"

#define APPNAME "OpnHeat Patcher"

static char g_ini[MAX_PATH];

static int UndoOne(const char *id)
{
    static Game games[MAX_ROWS];
    char report[2048];
    int i, n, any = 0, failed = 0;
    n = GamesFind(games, MAX_ROWS, g_ini);
    report[0] = 0;
    for (i = 0; i < n; i++) {
        if (stricmp(games[i].def->id, id)) continue;
        any = 1;
        if (games[i].state != ST_MISSING) failed |= GameUndo(&games[i], g_ini, report, sizeof report);
    }
    if (!any) {
        MessageBox(NULL, "That isn't a game OpnHeat Patcher knows: swrc, ut3, ut2004, ut2003, ut99, unreal or thugpro.", APPNAME, MB_ICONWARNING);
        return 1;
    }
    if (!report[0]) strcpy(report, "That game wasn't found.");
    MessageBox(NULL, report, APPNAME, MB_OK | (failed ? MB_ICONWARNING : MB_ICONINFORMATION));
    return failed;
}

int PASCAL WinMain(HINSTANCE inst, HINSTANCE prev, LPSTR cmd, int show)
{
    char url[256], undo[16], arg[256], hosts[16];
    const char *p = cmd;
    char *slash;
    int setup = 0, reg = 0, explicitSetup = 0;
    url[0] = undo[0] = hosts[0] = 0;
    (void)inst; (void)prev; (void)show;
    GetModuleFileName(NULL, g_ini, sizeof g_ini);
    slash = strrchr(g_ini, '\\');
    strcpy(slash ? slash + 1 : g_ini, "opnheat.ini");
    while (*p) {
        int n = 0, quoted = 0;
        while (*p == ' ') p++;
        if (!*p) break;
        while (*p && (quoted || *p != ' ') && n < (int)sizeof arg - 1) {
            if (*p == '"') quoted = !quoted; else arg[n++] = *p;
            p++;
        }
        arg[n] = 0;
        if (arg[0] != '/' && arg[0] != '-') continue;
        if (!strnicmp(arg + 1, "url:", 4)) { strncpy(url, arg + 5, sizeof url - 1); url[sizeof url - 1] = 0; }
        else if (!stricmp(arg + 1, "setup")) explicitSetup = 1;
        else if (!stricmp(arg + 1, "register")) reg = 1;
        else if (!stricmp(arg + 1, "unhost:swrc")) strcpy(undo, "swrc");
        else if (!strnicmp(arg + 1, "undo:", 5)) { strncpy(undo, arg + 6, sizeof undo - 1); undo[sizeof undo - 1] = 0; }
        else if (!strnicmp(arg + 1, "thughosts:", 10)) { strncpy(hosts, arg + 11, sizeof hosts - 1); hosts[sizeof hosts - 1] = 0; }
    }
    if (hosts[0]) return GamesHostsCommand(hosts);  /* run as administrator by Apply or Undo */
    if (url[0]) {                                  /* a heat:// link: a Join starts the game */
        int r = HeatUrl(url, g_ini, &setup);
        if (!setup) return r;
        return SetupRun(NULL, g_ini, setup == HEAT_SETUP_HOST_SWRC ? "swrc" : NULL, setup == HEAT_SETUP_HOST_SWRC);
    }
    if (undo[0]) return UndoOne(undo);
    if (reg) {
        int ok = HeatRegister();
        MessageBox(NULL, ok ? "HEAT's Join links now open OpnHeat Patcher." : "Couldn't set up HEAT's Join links.",
                   APPNAME, MB_OK | (ok ? MB_ICONINFORMATION : MB_ICONERROR));
        return ok ? 0 : 1;
    }
    if (!explicitSetup) HeatRegister();            /* running it is how players set up Join links */
    return SetupRun(NULL, g_ini, NULL, 0);
}
