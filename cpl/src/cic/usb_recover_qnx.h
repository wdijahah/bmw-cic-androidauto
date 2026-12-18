/* Getting the CIC's USB back when it hangs (usb_recover_qnx.c): a log of the EHCI controller's state, and
 * stopping and starting io-usb. Off QNX: stubs that fail. */
#ifndef CIC_USB_RECOVER_QNX_H
#define CIC_USB_RECOVER_QNX_H

/* One log line with the EHCI controller's PCI status, command, status and port registers. Only reads. */
void cp_ehci_log(const char *when);

/* Ends io-usb with its controllers at rest: SIGTERM (it shuts them down itself), and if it does not end, SIGKILL
 * with the controllers' bus mastering off and then a reset of each. 0 = it is gone and the controllers are quiet.
 * Every connection to io-usb in this process is dead after it: disconnect them before cp_iousb_start(). */
int cp_iousb_stop(void);
/* After a cp_iousb_stop() that failed because the killed io-usb had not gone yet: 1 if it has gone since and the
 * controllers were reset (io-usb may be started now), 0 if no such stop is pending, -1 if it is still there or the
 * reset failed. */
int cp_iousb_reap(void);
/* Starts io-usb as the CIC's starter does and waits for its name. 0, or -1. */
int cp_iousb_start(void);

#endif
