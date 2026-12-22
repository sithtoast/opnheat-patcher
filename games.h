/* Games OpnHeat Patcher can point at OpnHeat (games.c): finding them, saying exactly what it would
 * change, changing it with a backup, and undoing it. */
#ifndef GAMES_H
#define GAMES_H

#include <windows.h>

enum { GK_BYTES, GK_INI, GK_HOSTS };       /* how a game is pointed at OpnHeat */
enum { ST_MISSING, ST_ORIGINAL, ST_PATCHED, ST_UNKNOWN };

/* A UT3 copy's variant: 0, Epic's 2014 UT3.exe (Steam's, or a disc copy with that patch); DISC, 2.1
 * without it, set up the same way; OLD, a GameSpy-era UT3.exe that isn't 2.1's, left alone; MIXED,
 * Epic's 2014 UT3.exe (or one another patch changed) among game files that aren't 2.1's, set up
 * with a warning. */
enum { UT3_DISC = 1, UT3_OLD, UT3_MIXED };

typedef struct {
    const char *id;         /* opnheat.ini section and command-line name: swrc, ut3, ut2004... */
    const char *title;
    int kind;
    const char *file;       /* relative to the game's folder */
    const char *gogName;    /* matched against GOG's gameName, or NULL */
    const char *steamApp;   /* Steam app id, or NULL */
    const char *retailKey;  /* HKLM key with a Folder value, or NULL */
    const char *hostText;   /* the "also host" checkbox's label, or NULL */
    const char *localDir;   /* a folder under the player's LOCALAPPDATA it installs to, or NULL */
    const char *altFile;    /* another game this row serves (hosts lines): its file, or NULL */
    const char *rootDir;    /* a folder at the top of the Windows drive it installs to, or NULL */
} GameDef;

typedef struct {
    const GameDef *def;
    char folder[MAX_PATH];
    char source[16];        /* GOG, Steam, retail, opnheat.ini */
    int slot;               /* its opnheat.ini folder key (1: folder, 2: folder2...), 0 if detected */
    int state;
    int hosting;            /* the host part is already done */
    int variant;            /* ut99: 469 (rewrites its master list); unreal: 227; ut3: below */
    int partial;            /* ini games: OpnHeat's first master is there, its second isn't yet;
                               hosts: 1 our lines are there, for an old address; 2 THUG Pro's
                               lines only, without reTHAWed's; 3 an older set of both */
    int edited;             /* ut3: 2.1's UT3.exe, but another patch changed its five server names:
                               how many bytes setting it up changes, or 0 */
    int web;                /* ...how many web addresses that patch changed too, put back */
    char was[5][40];        /* ...and those names */
} Game;

extern const GameDef gameDefs[];
#define GAME_COUNT 7
#define MAX_COPIES 8        /* folders per game in opnheat.ini */
#define MAX_ROWS   32

/* Look for every copy of every game in the catalog. Each game gets at least one row (a missing
 * one says so). Returns how many rows. */
int GamesFind(Game *out, int max, const char *ini);

/* Set row `row`'s folder ("" removes it) or, with row -1, add a copy of d; saved to opnheat.ini,
 * which then lists every copy of d. Returns 1 if the folder doesn't hold the game's file. */
int GamesSetFolder(const Game *games, int count, int row, const GameDef *d, const char *folder, const char *ini);

/* What Apply would do to this game, in plain words, with every name and byte count. */
void GameDescribe(const Game *g, int host, char *out, int size);

/* Point the game at OpnHeat (and set it up to host, if asked and it can). Appends a line to
 * report; returns 0 on success. */
int GameApply(const Game *g, int host, const char *ini, char *report, int size);

/* Write the changed file(s) under outdir\<id>\ instead of into the game, for players who'd rather
 * move them over themselves. Adds where each goes to readme. Returns 0 on success. */
int GameSaveCopy(const Game *g, int host, const char *outdir, char *readme, int rsize, char *report, int size);

/* Put the game back as it was. Appends a line to report; returns 0 on success. */
int GameUndo(const Game *g, const char *ini, char *report, int size);

const char *GameStateText(const Game *g);

/* THUG Pro and reTHAWed (GK_HOSTS, one row): their lobbies, lists and joins use OpenSpy's names,
 * which one block of lines in the hosts file sends to OpnHeat's master for both (docs/THUGPRO.md,
 * docs/RETHAWED.md). The patcher runs itself with
 * /thughosts:add or /thughosts:remove, as administrator, to change the hosts file where Windows
 * needs that; GamesHostsCommand is that run. Returns its exit code: 0 done, 1 the file has a
 * marker line without its partner, 2 can't write it. */
int GamesHostsCommand(const char *mode);

/* Pure helpers, exposed for the self-test. Text helpers work on a NUL-terminated buffer that
 * IniInsert/IniSet/IniRemove may reallocate. */
long PatchCount(const unsigned char *buf, long len, const unsigned char *pat, long n);
long PatchReplace(unsigned char *buf, long len, const unsigned char *from, const unsigned char *to, long n);
int  VdfLibraries(const char *text, char (*out)[MAX_PATH], int max);
int  VdfValue(const char *text, const char *key, char *out, int size);
int  IniHas(const char *text, const char *section, const char *needle);
int  IniGet(const char *text, const char *section, const char *key, char *out, int size);
int  IniNextIndex(const char *text, const char *section, const char *key);
int  IniInsert(char **text, const char *section, const char *afterKey, const char *line);
int  IniSet(char **text, const char *section, const char *key, const char *value);
int  IniRemove(char **text, const char *section, const char *needle);
#define HOSTS_NAMES 75
void HostsName(int i, char *out);          /* the i'th OpenSpy name THUG Pro or reTHAWed asks for */
int  HostsEdit(char **text, const char *ip, int add);   /* 0: a marker without its partner */
int  HostsBlockIp(const char *text, char *ip, int size); /* 0 no block; 1 one without reTHAWed's names
                                                            (THUG Pro's old 52); 2 all of them; 3
                                                            reTHAWed's but not every name (patcher
                                                            0.2.6's 74). ip: the address its lines
                                                            point at */

#endif
