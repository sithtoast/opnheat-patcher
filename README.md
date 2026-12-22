# OpnHeat Patcher

Points classic online PC games at [OpnHeat](https://opnheat.net), a community master server, now
that GameSpy, Epic's old masters and OpenSpy are gone. It also opens the Join links in
[HEAT's lobby](https://kibitz.games), starting your own copy of the game connected to the server.

- **It shows exactly what it will change before it changes anything:** every file, line and byte
  count.
- **It keeps a backup of everything it changes**, and Undo puts it back.
- **It never downloads or ships game files.** It changes a few bytes or lines in your own copy, or,
  with "Save copies instead", writes the changed files to a folder for you to move over yourself.
- **Every release is built by GitHub Actions from this source**, with its SHA-256 alongside, and
  the build is reproducible: you can rebuild a release yourself and get the same bytes.

Runs on Windows 95 and every later Windows. One small exe, no installer: `opnheat.exe`.

## Games

| Game | What it changes | Undo |
|---|---|---|
| Star Wars: Republic Commando | In `GameData\System\GameSpyMgr.dll`, 3 server names, 30 bytes: `%s.available.gamespy.com`, `%s.master.gamespy.com` and `%s.ms%d.gamespy.com` become `….opnheat.net`. The in-game server list then shows OpnHeat's servers. | the backup `GameSpyMgr.dll.heat-backup` |
| …and to host servers | `AdvertiseServer=2` under `[IpDrv.MasterServerUplink]` in `GameData\System\System.ini` | the old value |
| Unreal Tournament 3 | In `Binaries\UT3.exe`, 5 copies of `u3.epicgames.com` become `u3.opnheat.net` (55 bytes); in a disc copy on 2.1, GameSpy's 5 names do instead (91 bytes); in a 2.1 copy patched for another service, such as OpenSpy, whatever names that patch put in the same 5 places do, and up to 8 web addresses it changed go back to `gamespy.com`. Signing in then uses OpnHeat: any name, and the password `opnheat`. | the backup `UT3.exe.heat-backup` |
| Unreal Tournament 2004 / 2003 | `MasterServerList=(Address="utmaster.opnheat.net",Port=28902)` and the same for `utmaster2.opnheat.net` (OpnHeat runs two masters, so either keeps the list going) added under `[IpDrv.MasterServerLink]` in `System\UT2004.ini` / `UT2003.ini`, after the masters already listed | the lines it added removed |
| Unreal Tournament (UT99) | `ListFactories[n]=UBrowser.UBrowserGSpyFact,MasterServerAddress=master.opnheat.net,MasterServerTCPPort=28900,GameName=ut` and the same for `master2.opnheat.net` under `[UBrowserAll]` in `System\UnrealTournament.ini`, at the first free indexes (the browser stops at a gap) | the lines it added removed |
| …with OldUnreal's patch 469 | also `bKeepMasterServer=True` under `[UBrowser.UBrowserMainClientWindow]`; otherwise 469 replaces the list from OldUnreal's online list at every start | the old value |
| …and to announce servers | `ServerActors=IpServer.UdpServerUplink MasterServerAddress=master.opnheat.net MasterServerPort=27900` and the same for `master2.opnheat.net` under `[Engine.GameEngine]` | the lines it added removed |
| Unreal / Unreal Gold | `ListFactories[n]=…GameName=unreal` for both masters under `[UBrowserAll]` in `System\Unreal.ini` (226), or unnumbered `ListFactories=` lines under `[UBrowserServerListWindow UBrowserAll]` (227) | the lines it added removed |
| THUG Pro and reTHAWed | 75 lines in the hosts file sending OpenSpy's names to OpnHeat's master for both games, between two marker lines (THUG Pro's updater would undo a change to its own files). Windows asks for administrator rights for this step only | the lines removed |

INI files are also copied once to `<name>.heat-backup`. Masters already listed stay. If OpnHeat
was already in a game's list before the launcher touched it, Undo leaves that line alone. A file
that isn't exactly a version the launcher knows is left alone. Steam's "Verify integrity of game
files" also undoes changes to Steam games' files.

**Unreal Tournament 3 from a disc** has to be on 2.1, its last version. If it isn't, OpnHeat Patcher
leaves it alone and says so: install Epic's 2.1 patch (`UT3Patch5.exe`) from
[Unreal Archive](https://unrealarchive.org/unreal-tournament-3/patches-updates/patches/patch-5-21/index.html), then run OpnHeat Patcher again. It doesn't
need Epic's 2014 patch: that one only swapped the same five names. Steam copies are always 2.1.

**A copy patched for OpenSpy** can be set up as it is: the window lists the names it found. If anything
besides server names and web addresses was changed in `UT3.exe`, it's left alone; put your
original `UT3.exe` back or install the 2.1 patch, then run OpnHeat Patcher again.

## Using it

Run `opnheat.exe`. It sets up HEAT's `heat://` Join links and opens **Patch games for OpnHeat**:

- every copy of each game it found, ticked if it isn't set up yet;
- **What Apply will do**, spelled out;
- **Apply**, **Save copies instead** (writes the changed files and a README saying where each goes
  into `OpnHeat copies\` beside the exe, and touches no game), and **Undo selected**;
- **Folder...** on each row points it at another folder, and **Add copy...** adds another copy of a
  game, for installs it didn't find or more than one.

Close the games first: some rewrite their INI files when they quit.

### Finding games

Folders set in `opnheat.ini` win (`[<id>] folder=`, `folder2=` … `folder8=`). With none set for a
game, it lists every copy it finds in GOG's records (`HKLM\Software\GOG.com\Games`), Steam's
libraries (`steamapps\libraryfolders.vdf` and each game's `appmanifest_<app>.acf`), and the retail
installers' records (`HKLM\Software\Unreal Technology\Installed Apps`). Game ids: `swrc`, `ut3`,
`ut2004`, `ut2003`, `ut99`, `unreal`.

`opnheat.ini`, beside the exe, also holds Undo's records for each copy, in sections named
`[<id> <folder>]`.

### Command line

```text
opnheat                                        set up heat:// links and open the window
opnheat /setup                                 just open the window
opnheat /url:"heat://join/swrc/1.2.3.4:7777"   join a Republic Commando server
opnheat /url:"heat://setup"                    open the window (heat://host/swrc ticks RC's hosting)
opnheat /undo:<id>                             undo every copy of one game
opnheat /register                              set up heat:// links and say so
```

A web page can make a `heat://` link, so a link is never trusted: a Join address must be exactly
an IPv4 address and port, and the setup links only open the window. Nothing changes until you
click a button.

## Building

With [Open Watcom v2](https://github.com/open-watcom/open-watcom-v2):

```bash
./build.sh             # -> dist/opnheat.exe, warning-free
./test.sh              # self-test: links, addresses, patches, Steam's files, ini edits
```

It imports only KERNEL32, USER32, GDI32 and ADVAPI32, all as Windows 95 had them. For THUG Pro and reTHAWed it also loads SHELL32 (to ask Windows for administrator rights) and WSOCK32 (to look up the master) while it runs, not as imports.

### Reproducing a release

The build is reproducible: the same source and compiler give the same exe, byte for byte. The one
thing a linker varies, the build time in the exe's header, is set to `SOURCE_DATE_EPOCH`, or 0 if
it isn't set (CI leaves it unset). To check a release:

1. Install the Open Watcom 2.0 snapshot named in the release notes (`2026-12-05-Build` from
   [open-watcom-v2's releases](https://github.com/open-watcom/open-watcom-v2/releases); a different
   snapshot can generate different code).
2. Check out the release's tag and run `./build.sh`.
3. Compare `sha256sum dist/opnheat.exe` with the release's `SHA256SUMS`.

CI checks this on every build: it builds twice from clean and fails if the two exes differ.

This repository is published from OpnHeat's main repository; issues and pull requests are welcome
here.

MIT licensed.
