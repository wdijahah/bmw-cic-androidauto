#ifndef NAV_KEY_SCAN_H
#define NAV_KEY_SCAN_H
/* Runtime discovery for nav_outside from the main menu (NAV pressed on any iDrive screen other than CarPlay's own
 * page), with no per-build address table.
 *
 * Outside CarPlay's page the NAV hardkey never reaches CTerminalUIInputHandler. It goes:
 *   CHmiMainMenuL6::controllerEvent(const CHmiEvent*)   exported; offers the key to the focused input handler, and
 *     -> CHmiMainMenuL6 hardkey switch(this, key)        if that does not take it (pressed only): key 7 ->
 *       -> the NAV hardkey function(this)                  which opens the navigation with
 *            CHmiApplicationManager::getInstance()->setActiveApp(4 or 2)   (vtable +0x14)
 * (B1107-501-1121A: controllerEvent 0x0821dc54, switch 0x0821d710, NAV function 0x0821f5d0, calls returning to
 * 0x0821f886 (app 4) and 0x0821f8c8 (app 2)).
 *
 * nav_key_scan() finds the return addresses of those setActiveApp calls. CPPlugin hooks the application manager's
 * setActiveApp entry and acts only when it returns to one of them. Anything not found exactly as expected: no
 * sites, the hook is not installed, NAV stays stock.
 *
 * Steps:
 *   1. Every "mov.l/mov.w @(disp,PC),Rn ... bsrf Rn" call in controllerEvent's first NAV_CE_SCAN_INSNS instructions
 *      is a candidate switch. A switch has "cmp/eq #7,r0; bf/bf.s" in its first NAV_SW_SCAN_INSNS instructions
 *      followed within 4 instructions by a bsrf: that bsrf's target is the NAV function. All candidates must
 *      agree on one NAV function.
 *   2. The NAV function ends at its first "rts; mov.l @r15+,Rn" (one epilogue on B1107).
 *   3. In it, each "jsr @Rn" whose delay slot is "mov #imm,r5", with "mov.l @(20,Rm),Rn" (vtable +0x14) up to 3
 *      instructions before and a bsrf to CHmiApplicationManager::getInstance() up to 8 instructions before, is a
 *      setActiveApp(imm) site. 1..NAV_MAX_SITES of them.
 *
 * Reads only inside the window [mem->va, mem->va + mem->len). Plain freestanding C for gcc 3.3.5 C++ (SH4) and host
 * tests; no integer division or modulo (SH4 libgcc sfuncs). Addresses are kept to 32 bits (host tests). */

enum {
    NAV_SCAN_OK        = 0,
    NAV_SCAN_NO_SWITCH = 1,  /* no hardkey switch with a key 7 call reached from controllerEvent */
    NAV_SCAN_AMBIG     = 2,  /* candidates disagree on the NAV function */
    NAV_SCAN_NO_END    = 3,  /* no epilogue in the NAV function */
    NAV_SCAN_NO_SITE   = 4,  /* no getInstance()->setActiveApp(imm) call in it */
    NAV_SCAN_TOO_MANY  = 5,  /* more than NAV_MAX_SITES such calls */
    NAV_SCAN_BAD_ARGS  = 6
};

#define NAV_CE_SCAN_INSNS 1024   /* controllerEvent is 1556 bytes on B1107 */
#define NAV_SW_SCAN_INSNS 64     /* key 7 is compared at instruction 21 of the switch on B1107 */
#define NAV_FN_MAX_INSNS  1024   /* the NAV function is 0x462 bytes on B1107 */
#define NAV_MAX_SITES     4

struct nav_mem { const unsigned char* p; unsigned long va, len; };
struct nav_site { unsigned long ra; int app; };
struct nav_scan_result {
    unsigned long hk_switch, nav_fn, nav_end;   /* for the log */
    int nsites;
    struct nav_site site[NAV_MAX_SITES];
};

static int nav_in(const struct nav_mem* m, unsigned long a, unsigned long n) {
    return a >= m->va && a - m->va <= m->len && n <= m->len - (a - m->va);
}
static unsigned nav_rd16(const struct nav_mem* m, unsigned long a) {
    const unsigned char* p = m->p + (a - m->va);
    return (unsigned)p[0] | ((unsigned)p[1] << 8);
}
static unsigned long nav_rd32(const struct nav_mem* m, unsigned long a) {
    const unsigned char* p = m->p + (a - m->va);
    return ((unsigned long)p[0] | ((unsigned long)p[1] << 8) | ((unsigned long)p[2] << 16) |
            ((unsigned long)p[3] << 24)) & 0xffffffffUL;
}
/* Target of the bsrf at address a (0x0n03), its Rn loaded by mov.l/mov.w @(disp,PC) up to 3 instructions before.
   0 if a is not such a call. */
static unsigned long nav_bsrf_target(const struct nav_mem* m, unsigned long a) {
    unsigned op, n, k;
    if (!nav_in(m, a, 2)) return 0;
    op = nav_rd16(m, a);
    if ((op & 0xf0ff) != 0x0003) return 0;
    n = (op >> 8) & 15;
    for (k = 1; k <= 3; ++k) {
        unsigned long pc = a - 2 * k, la, v;
        unsigned lop;
        if (!nav_in(m, pc, 2)) return 0;
        lop = nav_rd16(m, pc);
        if (((lop >> 8) & 15) != n) continue;
        if ((lop & 0xf000) == 0xd000) {                    /* mov.l @(disp,PC),Rn */
            la = (pc & ~3UL) + 4 + ((unsigned long)(lop & 0xff) << 2);
            if (!nav_in(m, la, 4)) return 0;
            v = nav_rd32(m, la);
        } else if ((lop & 0xf000) == 0x9000) {             /* mov.w @(disp,PC),Rn, sign-extended */
            la = pc + 4 + ((unsigned long)(lop & 0xff) << 1);
            if (!nav_in(m, la, 2)) return 0;
            v = nav_rd16(m, la);
            if (v & 0x8000UL) v |= 0xffff0000UL;
        } else {
            return 0;                                      /* Rn written by something else */
        }
        return (a + 4 + v) & 0xffffffffUL;
    }
    return 0;
}
/* The NAV function called by a hardkey switch at sw, 0 if sw is not one. */
static unsigned long nav_switch_target(const struct nav_mem* m, unsigned long sw) {
    unsigned i, k;
    for (i = 0; i + 1 < NAV_SW_SCAN_INSNS; ++i) {
        unsigned long a = sw + 2 * i;
        if (!nav_in(m, a, 4)) return 0;
        if (nav_rd16(m, a) != 0x8807) continue;              /* cmp/eq #7,r0 */
        if ((nav_rd16(m, a + 2) & 0xfb00) != 0x8b00) continue;   /* bf / bf.s */
        for (k = 2; k <= 5; ++k) {
            unsigned long t = nav_bsrf_target(m, a + 2 * k);
            if (t) return t;
        }
    }
    return 0;
}
static int nav_key_scan(const struct nav_mem* m, unsigned long ce, unsigned long get_appmgr,
                        struct nav_scan_result* r) {
    unsigned i, j, k, end;
    unsigned long nav = 0, sw_found = 0;
    if (!m || !m->p || !r || !ce || !get_appmgr) return NAV_SCAN_BAD_ARGS;
    r->hk_switch = r->nav_fn = r->nav_end = 0;
    r->nsites = 0;
    /* 1. the switch and the NAV function */
    for (i = 0; i < NAV_CE_SCAN_INSNS; ++i) {
        unsigned long sw = nav_bsrf_target(m, ce + 2 * i), t;
        if (!sw || sw == ce || sw == get_appmgr) continue;
        t = nav_switch_target(m, sw);
        if (!t) continue;
        if (nav && t != nav) return NAV_SCAN_AMBIG;
        nav = t; sw_found = sw;
    }
    if (!nav) return NAV_SCAN_NO_SWITCH;
    r->hk_switch = sw_found; r->nav_fn = nav;
    /* 2. its end */
    end = 0;
    for (j = 0; j + 1 < NAV_FN_MAX_INSNS; ++j) {
        unsigned long a = nav + 2 * j;
        if (!nav_in(m, a, 4)) return NAV_SCAN_NO_END;
        if (nav_rd16(m, a) == 0x000b && (nav_rd16(m, a + 2) & 0xf0ff) == 0x60f6) { end = j + 2; break; }
    }
    if (!end) return NAV_SCAN_NO_END;
    r->nav_end = nav + 2 * end;
    /* 3. getInstance()->setActiveApp(imm) */
    for (j = 1; j + 1 < end; ++j) {
        unsigned long a = nav + 2 * j;
        unsigned op = nav_rd16(m, a), ds = nav_rd16(m, a + 2), n;
        int vt14 = 0, inst = 0;
        if ((op & 0xf0ff) != 0x400b || (ds & 0xff00) != 0xe500) continue;   /* jsr @Rn; mov #imm,r5 */
        n = (op >> 8) & 15;
        for (k = 1; k <= 3 && k <= j; ++k) {
            unsigned p = nav_rd16(m, a - 2 * k);
            if ((p & 0xf00f) == 0x5005 && ((p >> 8) & 15) == n) { vt14 = 1; break; }   /* mov.l @(20,Rm),Rn */
        }
        for (k = 1; k <= 8 && k <= j && vt14; ++k)
            if (nav_bsrf_target(m, a - 2 * k) == get_appmgr) { inst = 1; break; }
        if (!vt14 || !inst) continue;
        if (r->nsites >= NAV_MAX_SITES) return NAV_SCAN_TOO_MANY;
        r->site[r->nsites].ra = (a + 4) & 0xffffffffUL;
        r->site[r->nsites].app = (int)(signed char)(ds & 0xff);
        ++r->nsites;
    }
    return r->nsites ? NAV_SCAN_OK : NAV_SCAN_NO_SITE;
}
#endif
