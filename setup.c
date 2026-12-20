/* OpnHeat Patcher's "Patch games for OpnHeat" window (clean-room).
 *
 * Lists every copy of the games games.c knows, found or not, with a checkbox each; spells out every
 * change the ticked ones would get before anything happens; then applies them, saves changed
 * copies to a folder for the player to move over themselves, or undoes them. Each row's Folder...
 * button points it somewhere else, and Add copy... adds another copy of that game; both are saved
 * in opnheat.ini. Plain USER32 controls only, so it runs on Windows 95.
 */
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "games.h"
#include "setup.h"

#define APPNAME "OpnHeat Patcher"
#define TITLE   APPNAME " - Patch games for OpnHeat"

enum { ID_GAME = 1000, ID_HOST = 1100, ID_FOLDER = 1200, ID_ADD = 1300, ID_INFO = 1400, ID_DETAILS,
       ID_APPLY = 1500, ID_UNDO, ID_COPY, ID_CLOSE, ID_ASK_EDIT = 1600 };

static Game games[MAX_ROWS];
static int rows;
static const char *s_ini;
static int s_preset = -1, s_presetHost;   /* a game to tick on opening, from heat://host/swrc */
static HWND s_wnd, s_details;
/* The rows ticked when Apply, Undo or Save copies ran, ticked again in the rebuilt window, so the
 * player can undo (or redo) the same games without ticking them again. */
typedef struct { const GameDef *def; char folder[MAX_PATH]; int host; } Keep;
static Keep s_keep[MAX_ROWS];
static int s_kept = -1;   /* how many; -1: none kept, the usual ticks */
static HFONT s_font, s_fixed;

static int Ticked(int id) { HWND c = GetDlgItem(s_wnd, id); return c && SendMessage(c, BM_GETCHECK, 0, 0) == BST_CHECKED; }
static int Host(int i) { return Ticked(ID_HOST + i); }

/* Why any copy that can't be ticked is left alone, or is set up but looks wrong (first, so it's
 * seen without scrolling), then
 * what Apply will do to each ticked game. */
static void Describe(void)
{
    static char text[12288];
    char one[4096];
    int i, n, any = 0;
    text[0] = 0;
    for (n = 0; n < rows * 2; n++) {
        int left = n < rows;
        i = n % rows;
        if (left ? games[i].state != ST_UNKNOWN &&
                   !(games[i].def->kind == GK_BYTES && games[i].variant == UT3_MIXED && !Ticked(ID_GAME + i))
                 : !Ticked(ID_GAME + i)) continue;
        GameDescribe(&games[i], Host(i), one, sizeof one);
        if (strlen(text) + strlen(games[i].folder) + strlen(one) + 16 < sizeof text) {
            char *rest = strstr(one, "\r\n");
            int copies = (i > 0 && games[i - 1].def == games[i].def) || (i + 1 < rows && games[i + 1].def == games[i].def);
            if (copies && rest) {             /* name the copy when there's more than one */
                *rest = 0;
                strcat(text, one);
                strcat(text, "  (");
                strcat(text, games[i].folder);
                strcat(text, ")\r\n");
                strcat(text, rest + 2);
            } else strcat(text, one);
            strcat(text, "\r\n");
        }
        if (!left) any = 1;
    }
    if (!any) strcat(text, "Tick a game to see exactly what would change.\r\n");
    else if (strlen(text) + 200 < sizeof text)
        strcat(text, "Steam's \"Verify integrity of game files\" undoes changes to Steam games.\r\n"
                     "Undo selected puts every backup back and removes the lines added.\r\n");
    SetWindowText(s_details, text);
}

static HWND Make(HWND parent, const char *cls, const char *text, DWORD style, int x, int y, int w, int h, int id)
{
    HWND c = CreateWindowEx(!strcmp(cls, "EDIT") ? WS_EX_CLIENTEDGE : 0, cls, text, WS_CHILD | WS_VISIBLE | style,
                            x, y, w, h, parent, (HMENU)id, NULL, NULL);
    SendMessage(c, WM_SETFONT, (WPARAM)(id == ID_DETAILS ? s_fixed : s_font), 0);
    return c;
}

/* ------------------------------------------------------------ the folder box */

static char s_ask[MAX_PATH];
static int s_askDone;

static LRESULT CALLBACK AskProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_COMMAND:
        if (LOWORD(wp) == IDOK) { GetDlgItemText(w, ID_ASK_EDIT, s_ask, sizeof s_ask); s_askDone = 1; DestroyWindow(w); return 0; }
        if (LOWORD(wp) == IDCANCEL) { s_askDone = -1; DestroyWindow(w); return 0; }
        break;
    case WM_CLOSE: s_askDone = -1; DestroyWindow(w); return 0;
    }
    return DefWindowProc(w, m, wp, lp);
}

/* Ask for a folder: a label, an edit box with the current one, OK and Cancel. Returns 1 with the
 * text in out (maybe empty), 0 if cancelled. */
static int AskFolder(const char *prompt, const char *initial, char *out)
{
    WNDCLASS wc;
    MSG msg;
    HWND w, e;
    RECT r;
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = AskProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "OpnHeatFolder";
    RegisterClass(&wc);
    r.left = 0; r.top = 0; r.right = 520; r.bottom = 132;
    AdjustWindowRect(&r, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE);
    w = CreateWindow(wc.lpszClassName, "Game folder", WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                     CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top, s_wnd, NULL, wc.hInstance, NULL);
    {
        RECT o;
        GetWindowRect(s_wnd, &o);
        SetWindowPos(w, NULL, o.left + 50, o.top + 120, 0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }
    Make(w, "STATIC", prompt, SS_NOPREFIX, 12, 10, 496, 48, -1);
    e = Make(w, "EDIT", initial, ES_AUTOHSCROLL | WS_TABSTOP, 12, 62, 496, 22, ID_ASK_EDIT);
    Make(w, "BUTTON", "OK", BS_DEFPUSHBUTTON | WS_TABSTOP, 352, 96, 74, 26, IDOK);
    Make(w, "BUTTON", "Cancel", WS_TABSTOP, 434, 96, 74, 26, IDCANCEL);
    SendMessage(e, EM_SETSEL, 0, -1);
    SetFocus(e);
    EnableWindow(s_wnd, FALSE);
    s_askDone = 0;
    while (!s_askDone && GetMessage(&msg, NULL, 0, 0)) {
        if (!IsDialogMessage(w, &msg)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    }
    EnableWindow(s_wnd, TRUE);
    SetForegroundWindow(s_wnd);
    if (s_askDone != 1) return 0;
    strcpy(out, s_ask);
    return 1;
}

/* The game's file as the player is told it: with the other game's, for a row that serves two. */
static void FileNames(const GameDef *d, char *out)
{
    if (d->altFile) sprintf(out, "%s or %s", d->file, d->altFile);
    else strcpy(out, d->file);
}

static void ChangeFolder(int row, const GameDef *d)
{
    char prompt[MAX_PATH + 300], folder[MAX_PATH], files[MAX_PATH];
    const char *now = row >= 0 ? games[row].folder : "";
    FileNames(d, files);
    for (;;) {
        sprintf(prompt, "%s %s: paste the folder that holds %s%s", row >= 0 ? "Folder for" : "Another copy of", d->title, files,
                row >= 0 && games[row].state != ST_MISSING ? ". Leave it empty to stop listing this copy." : ".");
        if (!AskFolder(prompt, now, folder)) return;
        if (!folder[0] && row < 0) return;
        if (!GamesSetFolder(games, rows, row, d, folder, s_ini)) return;
        sprintf(prompt, "That folder doesn't have %s in it.", files);
        MessageBox(s_wnd, prompt, TITLE, MB_ICONWARNING);
        now = folder;
    }
}

/* ------------------------------------------------------------ the window */

/* The kept tick for this row's game and folder, or NULL. */
static const Keep *Kept(const Game *g)
{
    int k;
    for (k = 0; k < s_kept; k++) if (s_keep[k].def == g->def && !stricmp(s_keep[k].folder, g->folder)) return &s_keep[k];
    return NULL;
}

static void Build(void)
{
    HWND c;
    int i, y = 10;
    while ((c = GetWindow(s_wnd, GW_CHILD)) != NULL) DestroyWindow(c);
    rows = GamesFind(games, MAX_ROWS, s_ini);
    Make(s_wnd, "STATIC", "These games can play online through OpnHeat. Tick the ones to set up. Nothing changes "
                          "until you click Apply, and every change keeps a backup.", 0, 12, y, 600, 32, ID_INFO);
    y += 38;
    for (i = 0; i < rows; i++) {
        const Game *g = &games[i];
        const Keep *keep;
        char label[200], where[MAX_PATH + 120], files[MAX_PATH];
        int found = g->state != ST_MISSING, usable = found && g->state != ST_UNKNOWN;
        int last = i + 1 >= rows || games[i + 1].def != g->def;
        FileNames(g->def, files);
        /* The hosts lines are one change for every copy: one tick, on the first row, and the
         * other copies' folders under it. */
        if (g->def->kind == GK_HOSTS && i > 0 && games[i - 1].def == g->def) {
            if (found) sprintf(where, "%s  -  %s", g->folder, GameStateText(g));
            else sprintf(where, "%s  -  %s isn't there any more", g->folder, files);
            Make(s_wnd, "STATIC", where, SS_NOPREFIX, 32, y, 400, 16, -1);
            Make(s_wnd, "BUTTON", "Folder...", WS_TABSTOP, 440, y - 2, 80, 22, ID_FOLDER + i);
            if (last) Make(s_wnd, "BUTTON", "Add copy...", WS_TABSTOP, 526, y - 2, 86, 22, ID_ADD + (int)(g->def - gameDefs));
            y += 22;
            continue;
        }
        if (found) {
            int j;
            sprintf(label, "%s  (%s", g->def->title, g->source);
            for (j = i + 1; g->def->kind == GK_HOSTS && j < rows && games[j].def == g->def; j++)
                if (games[j].state != ST_MISSING && strlen(label) + strlen(games[j].source) + 4 < sizeof label) {
                    strcat(label, ", ");
                    strcat(label, games[j].source);
                }
            strcat(label, ")");
        } else strcpy(label, g->def->title);
        c = Make(s_wnd, "BUTTON", label, BS_AUTOCHECKBOX | WS_TABSTOP, 14, y, 420, 18, ID_GAME + i);
        keep = Kept(g);
        if (!usable) EnableWindow(c, FALSE);
        else if (s_kept >= 0 ? keep != NULL : g->state == ST_ORIGINAL || (s_preset >= 0 && g->def == &gameDefs[s_preset]))
            SendMessage(c, BM_SETCHECK, BST_CHECKED, 0);
        Make(s_wnd, "BUTTON", g->folder[0] ? "Folder..." : "Set folder...", WS_TABSTOP, 440, y - 2, 80, 22, ID_FOLDER + i);
        if (last && g->folder[0]) Make(s_wnd, "BUTTON", "Add copy...", WS_TABSTOP, 526, y - 2, 86, 22, ID_ADD + (int)(g->def - gameDefs));
        y += 20;
        if (found) sprintf(where, "%s  -  %s", g->folder, GameStateText(g));
        else if (g->folder[0]) sprintf(where, "%s  -  %s isn't there any more", g->folder, files);
        else strcpy(where, "not found: Set folder... if it's installed somewhere else");
        Make(s_wnd, "STATIC", where, SS_NOPREFIX, 32, y, 580, 16, -1);
        y += 18;
        if (g->def->hostText && usable) {
            c = Make(s_wnd, "BUTTON", g->def->hostText, BS_AUTOCHECKBOX | WS_TABSTOP, 32, y, 400, 18, ID_HOST + i);
            if (s_kept >= 0 ? keep && keep->host : g->hosting || (s_preset >= 0 && g->def == &gameDefs[s_preset] && s_presetHost))
                SendMessage(c, BM_SETCHECK, BST_CHECKED, 0);
            y += 20;
        }
        y += 4;
    }
    Make(s_wnd, "STATIC", "What Apply will do:", 0, 12, y + 2, 300, 16, -1);
    y += 20;
    s_details = Make(s_wnd, "EDIT", "", ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL | WS_VSCROLL, 12, y, 600, 200, ID_DETAILS);
    y += 210;
    Make(s_wnd, "STATIC", "Close the games first.", 0, 12, y + 6, 200, 16, -1);
    Make(s_wnd, "BUTTON", "Apply", BS_DEFPUSHBUTTON | WS_TABSTOP, 250, y, 80, 26, ID_APPLY);
    Make(s_wnd, "BUTTON", "Save copies instead", WS_TABSTOP, 336, y, 120, 26, ID_COPY);
    Make(s_wnd, "BUTTON", "Undo selected", WS_TABSTOP, 462, y, 90, 26, ID_UNDO);
    Make(s_wnd, "BUTTON", "Close", WS_TABSTOP, 558, y, 54, 26, ID_CLOSE);
    y += 34;
    {
        RECT r;
        r.left = 0; r.top = 0; r.right = 626; r.bottom = y;
        AdjustWindowRect(&r, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU, FALSE);
        SetWindowPos(s_wnd, NULL, 0, 0, r.right - r.left, r.bottom - r.top, SWP_NOMOVE | SWP_NOZORDER);
    }
    s_preset = -1;
    s_kept = -1;
    Describe();
}

static void Act(int what)
{
    static char report[4096], readme[8192];
    char outdir[MAX_PATH], path[MAX_PATH + 32];
    int i, any = 0, failed = 0;
    report[0] = 0;
    readme[0] = 0;
    if (what == ID_COPY) {
        char *s;
        GetModuleFileName(NULL, outdir, sizeof outdir);
        s = strrchr(outdir, '\\');
        strcpy(s ? s + 1 : outdir, "OpnHeat copies");
        CreateDirectory(outdir, NULL);
        strcpy(readme, "OpnHeat Patcher saved these changed files instead of changing your games.\r\n"
                       "Each one replaces a file in your game's folder. Keep the originals somewhere safe.\r\n\r\n");
    }
    s_kept = 0;
    for (i = 0; i < rows; i++) {
        if (!Ticked(ID_GAME + i)) continue;
        any = 1;
        s_keep[s_kept].def = games[i].def;
        strcpy(s_keep[s_kept].folder, games[i].folder);
        s_keep[s_kept++].host = Host(i);
        if (what == ID_APPLY) failed |= GameApply(&games[i], Host(i), s_ini, report, sizeof report);
        else if (what == ID_UNDO) failed |= GameUndo(&games[i], s_ini, report, sizeof report);
        else failed |= GameSaveCopy(&games[i], Host(i), outdir, readme, sizeof readme, report, sizeof report);
    }
    if (!any) { s_kept = -1; MessageBox(s_wnd, "Tick at least one game first.", TITLE, MB_ICONINFORMATION); return; }
    if (what == ID_COPY) {
        HANDLE f;
        DWORD put;
        sprintf(path, "%s\\README.txt", outdir);
        f = CreateFile(path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
        if (f != INVALID_HANDLE_VALUE) { WriteFile(f, readme, (DWORD)strlen(readme), &put, NULL); CloseHandle(f); }
        if (strlen(report) + strlen(outdir) + 60 < sizeof report) {
            strcat(report, "\r\nThe copies and a README saying where each goes are in\r\n");
            strcat(report, outdir);
        }
    }
    MessageBox(s_wnd, report, TITLE, MB_OK | (failed ? MB_ICONWARNING : MB_ICONINFORMATION));
    if (what == ID_COPY) {
        sprintf(path, "explorer.exe \"%s\"", outdir);
        WinExec(path, SW_SHOWNORMAL);
    }
    Build();
}

static LRESULT CALLBACK SetupProc(HWND w, UINT m, WPARAM wp, LPARAM lp)
{
    switch (m) {
    case WM_CREATE: s_wnd = w; Build(); return 0;
    case WM_COMMAND:
        if (HIWORD(wp) == BN_CLICKED) {
            int id = LOWORD(wp);
            if (id == ID_APPLY || id == ID_UNDO || id == ID_COPY) { Act(id); return 0; }
            if (id == ID_CLOSE) { DestroyWindow(w); return 0; }
            if (id >= ID_FOLDER && id < ID_FOLDER + rows) { ChangeFolder(id - ID_FOLDER, games[id - ID_FOLDER].def); Build(); return 0; }
            if (id >= ID_ADD && id < ID_ADD + GAME_COUNT) { ChangeFolder(-1, &gameDefs[id - ID_ADD]); Build(); return 0; }
            if ((id >= ID_GAME && id < ID_GAME + rows) || (id >= ID_HOST && id < ID_HOST + rows)) {
                if (id >= ID_HOST && Ticked(id)) SendMessage(GetDlgItem(w, ID_GAME + id - ID_HOST), BM_SETCHECK, BST_CHECKED, 0);
                Describe();
                return 0;
            }
        }
        break;
    case WM_DESTROY: s_wnd = NULL; return 0;   /* SetupRun's loop ends; an owner's loop goes on */
    }
    return DefWindowProc(w, m, wp, lp);
}

int SetupRun(HWND owner, const char *ini, const char *preset, int presetHost)
{
    WNDCLASS wc;
    MSG msg;
    int i;
    s_ini = ini;
    s_preset = -1;
    s_presetHost = presetHost;
    for (i = 0; preset && i < GAME_COUNT; i++) if (!stricmp(preset, gameDefs[i].id)) s_preset = i;
    s_font = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    s_fixed = (HFONT)GetStockObject(ANSI_FIXED_FONT);
    memset(&wc, 0, sizeof wc);
    wc.lpfnWndProc = SetupProc;
    wc.hInstance = GetModuleHandle(NULL);
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hIcon = LoadIcon(NULL, IDI_APPLICATION);
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.lpszClassName = "OpnHeatSetup";
    RegisterClass(&wc);
    if (owner) EnableWindow(owner, FALSE);
    CreateWindow(wc.lpszClassName, TITLE, WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU,
                 CW_USEDEFAULT, CW_USEDEFAULT, 640, 600, owner, NULL, wc.hInstance, NULL);
    ShowWindow(s_wnd, SW_SHOW);
    SetForegroundWindow(s_wnd);
    while (s_wnd && GetMessage(&msg, NULL, 0, 0)) {
        if (!IsDialogMessage(s_wnd, &msg)) { TranslateMessage(&msg); DispatchMessage(&msg); }
    }
    if (owner) { EnableWindow(owner, TRUE); SetForegroundWindow(owner); }
    return 0;
}
