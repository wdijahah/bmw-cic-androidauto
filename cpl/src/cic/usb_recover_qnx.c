/* Recovering the CIC's USB stack when it hangs: see usb_recover_qnx.h.
 *
 * Why restart io-usb instead of usbd_reset_device(): when io-usb or the host controller wedges, io-usb stops
 * reporting port attach/detach events altogether and usbd_reset_device() blocks waiting on io-usb. Only starting
 * io-usb resets the controller (devu-ehci.so's EHCI_GResetHC, called by ehci_controller_init); devu-ehci.so clears
 * a host system error's status bit and does nothing else about it.
 *
 * Nobody restarts io-usb when it exits (starter.cfg: MaxProcessRestarts 0, OnTerminate IGNORE_ALL). Its CIC
 * clients are vdev-medialaunch (USB sticks), devb-umass and CicHighEceUsaSecond, not HmiMain. Whether
 * vdev-medialaunch reconnects to a restarted io-usb is unknown (a USB stick may need a CIC restart to be seen).
 *
 * A killed io-usb leaves the controllers running and DMA-writing into freed memory (OHCI updates the frame number
 * every ms). Hence disabling bus mastering before SIGKILL and resetting the controllers in cp_iousb_stop(). */
#include "usb_recover_qnx.h"

#include "cp_log.h"

#undef TAG                               /* the host tests include several of these files */
#define TAG "usb-recover"

#ifdef __QNXNTO__

#include <devctl.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <process.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/procfs.h>

#include <hw/pci.h>

#include "cpl_paths.h"

#define IO_USB "/sbin/io-usb"
#define HC_VENDOR 0x1131u                /* Philips ISP1561/1562: two OHCI functions and an EHCI one */
#define PCI_CMD 0x04
#define PCI_BAR0 0x10
#define PCI_CMD_MEM 2u
#define PCI_CMD_MASTER 4u

static const struct hc {
    unsigned device, index;
    const char *name;
} kHc[3] = {{0x1561, 0, "OHCI 0"}, {0x1561, 1, "OHCI 1"}, {0x1562, 0, "EHCI"}};

static void sleep_ms(int ms)
{
    struct timespec ts;
    ts.tv_sec = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
}

/* io-usb's pid, 0 if it does not run, -1 if /proc cannot be read. */
static int io_usb_pid(void)
{
    DIR *d = opendir("/proc");
    struct dirent *e;
    int found = 0;
    if (!d)
        return -1;
    while (!found && (e = readdir(d)) != NULL) {
        int pid = atoi(e->d_name), fd;
        char path[40];
        union {
            procfs_debuginfo i;
            char room[1100];
        } u;
        if (pid <= 1)
            continue;
        snprintf(path, sizeof(path), "/proc/%d/as", pid);
        if ((fd = open(path, O_RDONLY)) < 0)
            continue;
        memset(&u, 0, sizeof(u));
        if (devctl(fd, DCMD_PROC_MAPDEBUG_BASE, &u, sizeof(u), NULL) == EOK) {
            const char *s;
            u.room[sizeof(u) - 1] = 0;
            s = strrchr(u.i.path, '/');
            if (!strcmp(s ? s + 1 : u.i.path, "io-usb"))
                found = pid;
        }
        close(fd);
    }
    closedir(d);
    return found;
}

/* 1 once pid is gone, 0 after ms. */
static int wait_gone(int pid, int ms)
{
    for (; ms > 0; ms -= 50) {
        if (kill(pid, 0) != 0 && errno == ESRCH)
            return 1;
        sleep_ms(50);
    }
    return 0;
}

/* ---------------- the controllers ---------------- */

struct hc_at {
    unsigned bus, devfunc;
    uint32_t cmd;                        /* command (low half) and status */
    uint32_t bar;
};

static int hc_find(const struct hc *h, struct hc_at *a)
{
    memset(a, 0, sizeof(*a));
    if (pci_find_device(h->device, HC_VENDOR, h->index, &a->bus, &a->devfunc) != PCI_SUCCESS)
        return -1;
    if (pci_read_config32(a->bus, a->devfunc, PCI_CMD, 1, &a->cmd) != PCI_SUCCESS ||
        pci_read_config32(a->bus, a->devfunc, PCI_BAR0, 1, &a->bar) != PCI_SUCCESS)
        return -1;
    return 0;
}

/* Writes the command half only: the status half's bits are cleared by writing 1. */
static int hc_command(const struct hc_at *a, uint32_t cmd)
{
    uint16_t v = (uint16_t)cmd;
    return pci_write_config16(a->bus, a->devfunc, PCI_CMD, 1, &v) == PCI_SUCCESS ? 0 : -1;
}

/* Map controller registers. PCI and CPU addresses are 1:1 on the CIC (CpuMemTranslation 0x0). */
static volatile uint32_t *hc_map(const struct hc_at *a)
{
    void *p;
    if (!(a->cmd & PCI_CMD_MEM) || (a->bar & 1) || !(a->bar & ~0xfu) || a->bar == 0xffffffffu)
        return NULL;
    p = mmap_device_memory(NULL, 0x100, PROT_READ | PROT_WRITE | PROT_NOCACHE, 0, a->bar & ~0xfu);
    return p == MAP_FAILED ? NULL : (volatile uint32_t *)p;
}

static void hc_unmap(volatile uint32_t *r)
{
    munmap_device_memory((void *)r, 0x100);
}

void cp_ehci_log(const char *when)
{
    struct hc_at a;
    volatile uint32_t *r;
    char ports[80] = "";
    int h = pci_attach(0);
    unsigned i, n, op, at = 0;
    if (h == -1) {
        LOGW(TAG, "EHCI %s: pci_attach errno %d", when, errno);
        return;
    }
    if (hc_find(&kHc[2], &a) != 0) {
        LOGW(TAG, "EHCI %s: not found on PCI", when);
    } else if (!(r = hc_map(&a))) {
        LOGW(TAG, "EHCI %s: PCI command/status %08x BAR0 %08x, registers not mapped", when, (unsigned)a.cmd,
             (unsigned)a.bar);
    } else {
        op = (r[0] & 0xff) / 4;          /* CAPLENGTH: where the operational registers start */
        n = r[1] & 0xf;                  /* HCSPARAMS: ports */
        if (op < 4 || op > 0x20 / 4) {
            LOGW(TAG, "EHCI %s: PCI command/status %08x, capability register %08x is not an EHCI's", when,
                 (unsigned)a.cmd, (unsigned)r[0]);
        } else {
            for (i = 0; i < n && i < 4 && at < sizeof(ports); i++)
                at += (unsigned)snprintf(ports + at, sizeof(ports) - at, " %08x", (unsigned)r[op + 0x11 + i]);
            /* USBSTS 0x1000 halted, 0x10 host system error; PCI status (upper half) 0x2000 master abort,
             * 0x1000 target abort, 0x8000 parity; PORTSC 1 connected, 4 enabled, 0x100 in reset. */
            LOGI(TAG, "EHCI %s: PCI command/status %08x, USBCMD %08x USBSTS %08x%s USBINTR %08x FRINDEX %08x, ports%s",
                 when, (unsigned)a.cmd, (unsigned)r[op], (unsigned)r[op + 1],
                 r[op + 1] & 0x1000 ? " (HALTED)" : "", (unsigned)r[op + 2], (unsigned)r[op + 3], ports);
        }
        hc_unmap(r);
    }
    pci_detach((unsigned)h);
}

/* Off: bus mastering of all three. Then, with io-usb gone, hc_reset_all(). 0 or -1. */
static int hc_master_off(void)
{
    struct hc_at a;
    int i, rc = 0;
    for (i = 0; i < 3; i++)
        if (hc_find(&kHc[i], &a) != 0 || hc_command(&a, a.cmd & ~PCI_CMD_MASTER) != 0) {
            LOGE(TAG, "%s: bus mastering not turned off", kHc[i].name);
            rc = -1;
        }
    return rc;
}

/* A reset of each, with bus mastering off: it forgets the old lists. io-usb turns bus mastering on again when it
 * attaches them (PCI_MASTER_ENABLE is in its pci_attach_device flags, 0x1fd0040). */
static int hc_reset_all(void)
{
    struct hc_at a;
    int i, t, rc = 0;
    for (i = 0; i < 3; i++) {
        volatile uint32_t *r;
        int ok = 0;
        if (hc_find(&kHc[i], &a) == 0 && (r = hc_map(&a)) != NULL) {
            int ehci = kHc[i].device == 0x1562;
            unsigned reg = ehci ? (r[0] & 0xff) / 4 : 0x08 / 4;    /* USBCMD, HcCommandStatus */
            uint32_t bit = ehci ? 2 : 1;                           /* HCRESET, HCR */
            if (ehci)
                r[reg] = r[reg] & ~1u;                             /* Run/Stop off first */
            sleep_ms(5);
            r[reg] = bit;
            for (t = 0; t < 50 && (r[reg] & bit); t++)
                sleep_ms(5);
            ok = !(r[reg] & bit);
            hc_unmap(r);
        }
        if (!ok) {
            LOGE(TAG, "%s: no reset", kHc[i].name);
            rc = -1;
        }
    }
    return rc;
}

/* ---------------- io-usb ---------------- */

/* An io-usb that got SIGKILL (bus mastering off) but had not gone yet when cp_iousb_stop() gave up. 0 = none. */
static int g_killed_pid;

int cp_iousb_stop(void)
{
    int pid = io_usb_pid(), h, rc = 0;
    if (pid < 0) {
        LOGE(TAG, "cannot look for io-usb: /proc errno %d", errno);
        return -1;
    }
    if (pid == 0) {
        if (g_killed_pid)                /* the one we killed went away late: reset the controllers first */
            return cp_iousb_reap() == 1 ? 0 : -1;
        LOGW(TAG, "io-usb does not run");
        return 0;
    }
    /* What each of its threads waits for: which one holds the others is not known yet. */
    if (access(CPL_LOGS_ON, F_OK) == 0) {
        char cmd[160];
        int st, sh;
        snprintf(cmd, sizeof(cmd), "on -p 9 pidin -p %d >> " CPL_LOGDIR "/pidin_iousb.txt 2>&1", pid);
        sh = spawnl(P_NOWAIT, "/bin/ksh", "ksh", "-c", cmd, NULL);
        for (h = 0; sh > 0 && h < 40 && waitpid(sh, &st, WNOHANG) == 0; h++)
            sleep_ms(50);
    }
    if (kill(pid, SIGTERM) != 0) {
        LOGE(TAG, "SIGTERM to io-usb (pid %d): errno %d", pid, errno);
        return -1;
    }
    if (wait_gone(pid, 4000)) {
        LOGI(TAG, "io-usb (pid %d) ended by itself", pid);
        return 0;
    }
    LOGW(TAG, "io-usb (pid %d) did not end in 4 s: it is stuck, ending it", pid);
    if ((h = pci_attach(0)) == -1) {
        LOGE(TAG, "pci_attach errno %d: io-usb is left running", errno);
        return -1;
    }
    if (hc_master_off() != 0) {
        rc = -1;                         /* a controller could go on writing: leave things as they are */
    } else if (kill(pid, SIGKILL) != 0) {
        LOGE(TAG, "SIGKILL to io-usb (pid %d): errno %d", pid, errno);
        rc = -1;
    } else if (!wait_gone(pid, 8000)) {
        /* Seen in the car (issue #25): the killed io-usb goes away a second or two after a 3 s wait. Bus mastering
         * is off, so nothing writes any more: remember it, and cp_iousb_reap() finishes the stop once it is gone. */
        LOGE(TAG, "io-usb (pid %d) does not go away in 8 s: finishing the stop later", pid);
        g_killed_pid = pid;
        rc = -1;
    } else {
        rc = hc_reset_all();
        if (rc == 0)
            LOGI(TAG, "io-usb killed, controllers reset");
    }
    pci_detach((unsigned)h);
    return rc;
}

int cp_iousb_reap(void)
{
    int pid = g_killed_pid, h, rc;
    if (!pid)
        return 0;
    if (!(kill(pid, 0) != 0 && errno == ESRCH))
        return -1;                       /* still there */
    if (io_usb_pid() != 0) {
        g_killed_pid = 0;
        LOGW(TAG, "io-usb (pid %d) is gone, but another io-usb runs: not touching the controllers", pid);
        return 0;
    }
    if ((h = pci_attach(0)) == -1) {
        LOGE(TAG, "pci_attach errno %d: controllers not reset after io-usb (pid %d) went away", errno, pid);
        return -1;
    }
    rc = hc_reset_all();
    pci_detach((unsigned)h);
    if (rc != 0)
        return -1;                       /* kept: the next call tries the reset again */
    g_killed_pid = 0;
    LOGI(TAG, "io-usb (pid %d) went away late, controllers reset", pid);
    return 1;
}

int cp_iousb_start(void)
{
    /* starter.cfg's process 36. */
    static char *const argv[] = {IO_USB,    "-dohci", "pindex=0,dis_sf,pindex=1,dis_sf",
                                 "-dehci",  "pindex=0", NULL};
    static char *const envp[] = {"PATH=/proc/boot:/bin:/usr/bin:/sbin:/usr/sbin",
                                 "LD_LIBRARY_PATH=/proc/boot:/lib:/usr/lib:/lib/dll", NULL};
    struct inheritance in;
    int fds[3], null, pid, t;
    for (t = 0; access(CPL_IO_USB, F_OK) == 0; t++) {     /* the old one's name: a second io-usb refuses to start */
        if (t == 20) {
            LOGE(TAG, CPL_IO_USB " is still there: io-usb not started");
            return -1;
        }
        sleep_ms(100);
    }
    if ((null = open("/dev/null", O_RDWR)) < 0) {
        LOGE(TAG, "/dev/null errno %d: io-usb not started", errno);
        return -1;
    }
    fds[0] = fds[1] = fds[2] = null;     /* none of HmiMain's files */
    memset(&in, 0, sizeof(in));
    in.flags = SPAWN_EXPLICIT_SCHED | SPAWN_SETSID | SPAWN_SETSIGMASK | SPAWN_SETSIGDEF | SPAWN_NOZOMBIE;
    in.policy = SCHED_RR;
    in.param.sched_priority = 10;
    sigemptyset(&in.sigmask);
    sigfillset(&in.sigdefault);
    pid = spawn(IO_USB, 3, fds, &in, argv, envp);
    if (pid == -1) {
        LOGE(TAG, "spawn " IO_USB ": errno %d", errno);
        close(null);
        return -1;
    }
    close(null);
    for (t = 0; t < 80; t++) {
        if (access(CPL_IO_USB, F_OK) == 0) {
            LOGI(TAG, "io-usb started (pid %d), up after %d ms", pid, t * 100);
            return 0;
        }
        sleep_ms(100);
    }
    LOGE(TAG, "io-usb (pid %d) did not come up in 8 s", pid);
    return -1;
}

#else /* !__QNXNTO__ */

void cp_ehci_log(const char *when)
{
    (void)when;
}

int cp_iousb_stop(void)
{
    LOGE(TAG, "not the CIC: no io-usb");
    return -1;
}

int cp_iousb_reap(void)
{
    return 0;
}

int cp_iousb_start(void)
{
    return -1;
}

#endif
