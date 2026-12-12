/* heat:// links for OpnHeat Launcher (heatlink.c). */
#ifndef HEATLINK_H
#define HEATLINK_H

/* Make heat:// links open this launcher: HKCU\Software\Classes\heat, and HKEY_CLASSES_ROOT\heat
 * where that isn't merged in (Windows 95/98). Returns 1 if links will reach us. */
int HeatRegister(void);

/* Handle a heat:// link (the browser passes it as /url:"heat://…"):
 *   heat://join/swrc/<IPv4>:<port>   start Republic Commando and join that server
 *   heat://setup                     open the "Patch games for OpnHeat" window
 *   heat://host/swrc                 the same, with Republic Commando's hosting ticked
 * Anything else is refused. ini is opnheat.ini, whose [swrc] folder= overrides where the game is.
 * For the setup links it only sets *setup (the caller opens the window; nothing changes until the
 * player clicks Apply). Shows its own messages; returns 0 on success. */
enum { HEAT_SETUP = 1, HEAT_SETUP_HOST_SWRC = 2 };
int HeatUrl(const char *url, const char *ini, int *setup);

/* Pure helpers, exposed for the self-test: */
int HeatDecode(const char *in, char *out, int size);       /* %XX → bytes; 0 if malformed */
int HeatValidAddr(const char *in, char *out, int size);    /* "a.b.c.d:port", strictly; 1 if valid */
int HeatPatch(unsigned char *buf, long len, int *already); /* gamespy.com → opnheat.net; 3 on success */

#endif
