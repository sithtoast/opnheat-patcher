/* OpnHeat Launcher's "Patch games for OpnHeat" window (setup.c). */
#ifndef SETUP_H
#define SETUP_H

#include <windows.h>

/* Show the window until it's closed. owner (or NULL) is disabled meanwhile. preset is a game id
 * to tick on opening (or NULL), presetHost ticks its "also host" box. */
int SetupRun(HWND owner, const char *ini, const char *preset, int presetHost);

#endif
