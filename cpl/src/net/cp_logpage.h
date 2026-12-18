/*
 * The logs over the CarPlay Wi-Fi: http://192.168.50.1/ in the phone's browser, while wireless CarPlay runs. Lists
 * CPL_LOGDIR, sends one file or all of them with the system log as one text file, and empties them.
 *
 * Only the phone that joined our WPA2 network can open it. The logs hold that network's password and the phone's
 * identifiers, as on the stick; the page says so.
 */
#ifndef CP_LOGPAGE_H
#define CP_LOGPAGE_H

struct cp_logpage;

/* NULL if the port or a thread could not be had: CarPlay works without it. */
struct cp_logpage *cp_logpage_start(void);
/* Ends a transfer still running; returns within about 2 s. */
void cp_logpage_stop(struct cp_logpage *p);

#endif
