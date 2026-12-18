/* Turn arrows in the instrument cluster: the pictures and the command bytes. No HmiMain in here.
 *
 * The cluster has a drawing terminal on MOST ("HUDTerminal", FBlock 0x82). Commands as documented by
 * JayJay3071/nbt-android-auto (docs/CLUSTER-GUIDANCE.md, CLUSTER-HUDTERMINAL.md). Which areas there are depends on the
 * cluster: BMW's navigation creates them by name at its start and gets their numbers (hud_areas_from). Without those:
 * the F10 / F11 numbers of Sq00ky/Supra-iDrive6-Android-Auto, issue 242 (arrow 4 / 5, texts 13 / 14; an F20 has 5 / 6, 3 / 4);
 * the pictures and this code are our own. A command starts with the area (2 bytes), nothing before it. Numbers are big-endian, coordinates grow to the right and down.
 *   204 [area][0|1]                      hide / show
 *   20E [old area][new area]             show the one instead of the other (picture buffers, frames)
 *   210 [area][00][UTF-16BE text][00 00] text (the F11 takes no other encoding)
 *   21B [area][colour]
 *   21D [area][item][03][n][n * x, y]    filled convex polygon
 *   220 [area]                           remove everything in it */
#ifndef CPL_HUD_ARROW_H
#define CPL_HUD_ARROW_H

/* Two frames. BMW's navigation for this kind of cluster ("L6 Kombi HUD", kind 2) shows the second one from the start of the
 * guidance (setRouteGuideState, 0x089ca224: the arrow areas' visibility, then 20E from frame 1 to frame 2) and the first one,
 * which has the next street too, only close to a turn, or always if so coded; it draws each arrow into both. other: the
 * frame that is not used, 0 if there is only one. cx, cy: the picture's middle. */
struct HudAreas { unsigned char area, dist, unit, a, b, colour; short cx, cy; unsigned char other, half; };
static HudAreas g_hud_at = {1, 13, 14, 4, 5, 2, 59, 42, 0, 38};
#define HUD_AREA g_hud_at.area
#define HUD_DIST g_hud_at.dist
#define HUD_UNIT g_hud_at.unit
#define HUD_BUF_A g_hud_at.a
#define HUD_BUF_B g_hud_at.b
/* BMW's renderer object (CPRgsHUDRenderer in CicHighEceUsaSecond B1107-501-1123B), found by its three vtable pointers. */
enum { HUDR_BYTES = 3684, HUDR_VPTR = 0x09ad6238, HUDR_VPTR24 = 0x09ad63ec, HUDR_VPTR76 = 0x09ad6418,
       HUDR_KIND = 2948, HUDR_FRAME = 2988, HUDR_DIST = 2996, HUDR_UNIT = 3000, HUDR_ICON1 = 3004, HUDR_ICON2 = 3008,
       HUDR_FRAME2 = 3032, HUDR_DIST2 = 3036, HUDR_UNIT2 = 3040, HUDR_ICON2_1 = 3044, HUDR_ICON2_2 = 3048,
       HUDR_TIMING = 3680 /* 2: coded to stay in frame 1 */ };
static unsigned hud_word(const unsigned char* p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned)p[3] << 24; }
static int hud_is_renderer(const unsigned char* o) {
    return hud_word(o) == HUDR_VPTR && hud_word(o + 24) == HUDR_VPTR24 && hud_word(o + 76) == HUDR_VPTR76;
}
/* How that navigation reaches the terminal: renderer +2824 its device, there +1932 the SetVisibility function (number at +24),
 * there +172 the connection: +16 the block, +84 its instance, +18 the device's address (0x7fff: none yet). */
enum { HUDR_DEVICE = 2824, HUDT_VISIBLE = 1932, HUDT_BYTES = 176, HUDC_BYTES = 88 };
struct HudAddress { int known; unsigned block, instance, device; };
static unsigned long hud_connection_of(const unsigned char* fn) {
    return (fn[24] | fn[25] << 8) == 0x204 ? hud_word(fn + 172) : 0;
}
static int hud_address_from(const unsigned char* c, HudAddress* to) {
    to->block = c[16]; to->instance = c[84]; to->device = c[18] | (unsigned)c[19] << 8;
    return to->known = to->block == 0x82 && to->device && to->device != 0x7fff;
}
/* BMW's drawer (CPHUDRGSDrawer, a static object): the middle its arrows are drawn around, from the display's size (226 x 160
 * at the start: 59, 42). A point of BMW's arrow is the middle plus half its shape's coordinates. */
enum { HUDD_MIDDLE = 0x09feb9a8 + 556, HUDD_SIZE = 0x09feb9a8 + 616 };
static int hud_middle_from(const unsigned char* m, HudAreas* to) {
    unsigned x = hud_word(m), y = hud_word(m + 4);
    if (x < 16 || x > 400 || y < 16 || y > 400) return 0;
    to->cx = (short)x; to->cy = (short)y;
    unsigned half = (x < y ? x : y) - 2;
    to->half = (unsigned char)(half < 38 ? half : 38);
    return 1;
}
/* That "middle" is where BMW's shapes begin: they go from 0 to the display's size, so on a head-up display (kind 2, 126 x 126,
 * 31, 31) they fill the square from 31 to 94 (as its circles, around 60, 65). The distance and its unit are outside of it:
 * ours around 31, 31 was drawn over them (17 Dec 2026). */
static int hud_square_from(const unsigned char* size, HudAreas* to) {
    unsigned w = hud_word(size), h = hud_word(size + 4);
    if (w < 64 || w > 400 || h < 64 || h > 400) return 0;
    to->cx = (short)(w / 2); to->cy = (short)(h / 2);
    to->half = (unsigned char)((w < h ? w : h) / 4);
    return 1;
}
/* Which frame BMW starts a guidance in: 2 or 1. */
static int hud_frame_of(const unsigned char* o) { return o[HUDR_KIND] == 2 && o[HUDR_TIMING] != 2 ? 2 : 1; }
/* 1: *to has the cluster's own numbers for that frame; 0: BMW's navigation has none (then *to is untouched). */
static int hud_areas_from(const unsigned char* o, int frame, HudAreas* to) {
    static const short at[2][5] = {{HUDR_FRAME, HUDR_DIST, HUDR_UNIT, HUDR_ICON1, HUDR_ICON2},
                                   {HUDR_FRAME2, HUDR_DIST2, HUDR_UNIT2, HUDR_ICON2_1, HUDR_ICON2_2}};
    unsigned v[5], other = hud_word(o + at[frame != 2][0]);
    for (int i = 0; i < 5; ++i) v[i] = hud_word(o + at[frame == 2][i]);
    if (!v[0] || v[0] > 255 || !v[3] || v[3] > 255 || !v[4] || v[4] > 255 || v[3] == v[4] || v[3] == v[0] || v[4] == v[0]) return 0;
    to->area = (unsigned char)v[0]; to->a = (unsigned char)v[3]; to->b = (unsigned char)v[4];
    to->dist = (unsigned char)(v[1] < 256 ? v[1] : 0); to->unit = (unsigned char)(v[2] < 256 ? v[2] : 0);
    to->other = (unsigned char)(o[HUDR_KIND] == 2 && other < 256 && other != v[0] ? other : 0);
    to->colour = o[HUDR_KIND] == 2 ? 4 : 2;        /* with a head-up display BMW draws in 4, else in 2 */
    return 1;
}
enum { HUD_X0 = 48, HUD_X1 = 124, HUD_Y0 = 37, HUD_Y1 = 107 };
enum { HUD_MAX_POLY = 14, HUD_MAX_CMD = 48, HUD_CMD_BYTES = 40 };

struct HudPoly { int n; short xy[16]; };
struct HudPicture { int n; HudPoly p[HUD_MAX_POLY]; };
struct HudCmd { unsigned short fkt; unsigned char len; unsigned char b[HUD_CMD_BYTES]; };
struct HudQueue { int at, n; HudCmd c[HUD_MAX_CMD]; };

/* HmiMain reaches the MOST network through the navigation's gateway (MTP). In messages with operation 6, 7 or 8 that gateway
 * puts a number of its own in place of the sender handle, here the area (CicHighEceUsaSecond, 0x08260918), so a drawing
 * command loses its area. It leaves them alone if the header's subtype is 1, which HmiMain sets for a few functions of its
 * own only (0x08d083ce), so ours are put together here. The header as at 0x08d08294: length of it all, 2 (a MOST message),
 * subtype, device, block, instance, function, operation, flags. */
enum { HUD_GATE_HEAD = 12, HUD_GATE_BYTES = HUD_GATE_HEAD + HUD_CMD_BYTES };
static int hud_is_drawing(unsigned block, unsigned fkt, unsigned op) {
    return block == 0x82 && op == 6 && (fkt == 0x204 || fkt == 0x20e || fkt == 0x210 || fkt == 0x21b || fkt == 0x21d || fkt == 0x220);
}
/* The bytes to send, 0 if it does not fit. */
static unsigned hud_gate_message(unsigned char* to, unsigned device, unsigned block, unsigned instance, unsigned fkt, unsigned op,
                                 const unsigned char* data, unsigned len) {
    if (!data || len < 2 || len > HUD_CMD_BYTES) return 0;
    unsigned all = HUD_GATE_HEAD + len;
    to[0] = (unsigned char)(all >> 8); to[1] = (unsigned char)all; to[2] = 2; to[3] = 1;
    to[4] = (unsigned char)(device >> 8); to[5] = (unsigned char)device; to[6] = (unsigned char)block; to[7] = (unsigned char)instance;
    to[8] = (unsigned char)(fkt >> 8); to[9] = (unsigned char)fkt; to[10] = (unsigned char)op; to[11] = 1;
    for (unsigned i = 0; i < len; ++i) to[HUD_GATE_HEAD + i] = data[i];
    return all;
}

/* HmiMain's code that is called or wrapped: where it is in the build it was read from, its length and what its bytes add
 * up to (FNV-1a). It is used only if the same bytes are there. */
struct HudCode { unsigned long at; unsigned bytes, fnv; };
static unsigned hud_fnv(const unsigned char* p, unsigned n) {
    unsigned h = 2166136261u;
    for (unsigned i = 0; i < n; ++i) h = ((h ^ p[i]) * 16777619u) & 0xffffffffu;
    return h;
}
/* Is code of that many bytes at that address inside the program's code (lo .. hi)? Asked before any of it is read. */
static int hud_code_in(unsigned long at, unsigned bytes, unsigned long lo, unsigned long hi) {
    return lo && hi > lo && !(at & 1UL) && at >= lo && at < hi && bytes <= hi - at;
}
/* 1024 * sin, every 15 degrees */
static int hud_sin(int deg) {
    static const short q[7] = {0, 265, 512, 724, 887, 989, 1024};
    while (deg < 0) deg += 360;
    deg %= 360;
    int i = deg / 15 % 12, s = i <= 6 ? q[i] : q[12 - i];
    return deg < 180 ? s : -s;
}
static int hud_cos(int deg) { return hud_sin(deg + 90); }
static int hud_div(int v) { return v >= 0 ? (v + 512) / 1024 : -((-v + 512) / 1024); }
/* A point: from (cx, cy), along up to the direction (degrees clockwise, 0 up), side to its right. */
static void hud_pt(HudPoly* p, int cx, int cy, int deg, int along, int side) {
    int x = cx + hud_div(along * hud_sin(deg) + side * hud_cos(deg));
    int y = cy + hud_div(-along * hud_cos(deg) + side * hud_sin(deg));
    p->xy[2 * p->n] = (short)x; p->xy[2 * p->n + 1] = (short)y; ++p->n;
}
static HudPoly* hud_add(HudPicture* d) { HudPoly* p = &d->p[d->n < HUD_MAX_POLY ? d->n++ : HUD_MAX_POLY - 1]; p->n = 0; return p; }
static void hud_bar(HudPicture* d, int cx, int cy, int deg, int from, int to, int half) {
    HudPoly* p = hud_add(d);
    hud_pt(p, cx, cy, deg, from, -half); hud_pt(p, cx, cy, deg, to, -half);
    hud_pt(p, cx, cy, deg, to, half); hud_pt(p, cx, cy, deg, from, half);
}
static void hud_head(HudPicture* d, int cx, int cy, int deg, int from, int to, int half) {
    HudPoly* p = hud_add(d);
    hud_pt(p, cx, cy, deg, from, -half); hud_pt(p, cx, cy, deg, to, 0); hud_pt(p, cx, cy, deg, from, half);
}
static void hud_dot(HudPicture* d, int cx, int cy, int r) {
    HudPoly* p = hud_add(d);
    for (int i = 0; i < 8; ++i) hud_pt(p, cx, cy, 45 * i, r, 0);
}
static void hud_ring(HudPicture* d, int cx, int cy, int in, int out) {
    for (int i = 0; i < 8; ++i) {
        HudPoly* p = hud_add(d);
        hud_pt(p, cx, cy, 45 * i, in, 0); hud_pt(p, cx, cy, 45 * i, out, 0);
        hud_pt(p, cx, cy, 45 * i + 45, out, 0); hud_pt(p, cx, cy, 45 * i + 45, in, 0);
    }
}
static void hud_poly(HudPicture* d, int n, const short* xy) {
    HudPoly* p = hud_add(d);
    for (int i = 0; i < 2 * n && i < 16; ++i) p->xy[i] = xy[i];
    p->n = n < 8 ? n : 8;
}
enum { HUD_NOTHING, HUD_TURN, HUD_U_LEFT, HUD_U_RIGHT, HUD_ROUND, HUD_ARRIVE,
       HUD_FORK, HUD_EXIT, HUD_MERGE, HUD_ARRIVE_SIDE, HUD_FERRY, HUD_KINDS };
/* What to draw for the phone's maneuver kind (iAP2 0x5202 parameter 3); *deg: the turn, clockwise from straight on.
 *
 * The kind decides the picture and its side, as on the phone's own display. The angle of the way out (parameter 11) is the
 * shape of the junction: at a fork where the road bends it can point to the other side ("keep left" with +80 was drawn as a
 * turn to the right, 18 Dec 2026). It is used only where the kind has no direction: at a roundabout, and for a kind that
 * is not in this list.
 *    0 no turn            1 left               2 right              3 straight on        4 U-turn
 *    5 follow the road    6 into roundabout    7 out of roundabout  8 off ramp           9 on ramp
 *   10 end of navigation 11 start             12 destination       13 keep left         14 keep right
 *   15 onto a ferry      16 off a ferry       17 change ferry      18 start with U-turn 19 U-turn at roundabout
 *   20 left at the end   21 right at the end  22 off ramp left     23 off ramp right    24 destination left
 *   25 destination right 26 U-turn when possible                   27 end of directions
 *   28..46 roundabout, exit 1..19             47 sharp left        48 sharp right       49 slight left
 *   50 slight right      51 change highway    52 change highway left                    53 change highway right */
static int hud_kind(int type, int has_angle, int angle, int left_hand, int* deg) {
    int k = HUD_TURN, a = 0, by_angle = 0;
    const int slip = left_hand ? -1 : 1;                 /* the side of slip roads, and of the way out of a roundabout */
    if (!has_angle || angle < -180 || angle > 180) has_angle = 0;
    switch (type) {
    case 0: case 3: case 5: case 11: case 51: break;
    case 1: case 20: a = -90; break;
    case 2: case 21: a = 90; break;
    case 49: a = -45; break;
    case 50: a = 45; break;
    case 47: a = -135; break;
    case 48: a = 135; break;
    case 13: case 52: k = HUD_FORK; a = -30; break;
    case 14: case 53: k = HUD_FORK; a = 30; break;
    case 8: k = HUD_EXIT; a = 45 * slip; break;
    case 22: k = HUD_EXIT; a = -45; break;
    case 23: k = HUD_EXIT; a = 45; break;
    case 9: k = HUD_MERGE; a = -30 * slip; break;        /* from the slip road's side towards the road */
    case 4: case 18: case 26: k = left_hand ? HUD_U_RIGHT : HUD_U_LEFT; break;
    case 10: case 12: case 27: k = HUD_ARRIVE; break;
    case 24: k = HUD_ARRIVE_SIDE; a = -90; break;
    case 25: k = HUD_ARRIVE_SIDE; a = 90; break;
    case 15: case 16: case 17: k = HUD_FERRY; break;
    case 6: k = HUD_ROUND; by_angle = 1; break;
    case 7: k = HUD_ROUND; a = 45 * slip; by_angle = 1; break;
    case 19: k = HUD_ROUND; a = -135 * slip; break;      /* back out beside the way in */
    default:
        if (type >= 28 && type <= 46) {                  /* without an angle: exit 1 to the near side, 2 ahead, 3 across */
            int n = type - 27;
            k = HUD_ROUND; by_angle = 1;
            a = n == 1 ? 90 * slip : n == 2 ? 0 : n == 3 ? -90 * slip : -135 * slip;
        } else if (has_angle) by_angle = 1;
        else k = HUD_NOTHING;
    }
    if (by_angle && has_angle) {
        a = (angle + (angle >= 0 ? 7 : -7)) / 15 * 15;
        if (k == HUD_TURN && (a == 15 || a == -15)) a *= 2;                  /* too close to straight on to see */
        if (k == HUD_TURN && (a > 150 || a < -150)) k = a > 0 ? HUD_U_RIGHT : HUD_U_LEFT;
    }
    *deg = k == HUD_U_LEFT || k == HUD_U_RIGHT || k == HUD_ARRIVE || k == HUD_FERRY || k == HUD_NOTHING ? 0 : a;
    return k;
}
static void hud_draw(HudPicture* d, int kind, int deg) {
    const int cx = 86, s = deg < 0 ? -1 : 1;
    d->n = 0;
    if (kind == HUD_TURN && !deg) { hud_bar(d, cx, 107, 0, 0, 48, 6); hud_head(d, cx, 107, 0, 46, 70, 16); }
    else if (kind == HUD_TURN) {
        int sharp = deg > 90 || deg < -90, cy = sharp ? 56 : 70;
        hud_bar(d, cx, 107, 0, 0, 107 - cy, 6); hud_dot(d, cx, cy, 6);
        if (sharp) { hud_bar(d, cx, cy, deg, 0, 30, 6); hud_head(d, cx, cy, deg, 28, 44, 11); }   /* clear of the stem */
        else { hud_bar(d, cx, cy, deg, 0, 20, 6); hud_head(d, cx, cy, deg, 18, 36, 14); }
    } else if (kind == HUD_U_LEFT || kind == HUD_U_RIGHT) {
        int u = kind == HUD_U_LEFT ? -1 : 1, x0 = cx - 14 * u, x1 = cx + 14 * u;
        hud_bar(d, x0, 107, 0, 0, 58, 6); hud_bar(d, cx, 49, 90, -20, 20, 6);
        hud_bar(d, x1, 49, 180, 0, 28, 6); hud_head(d, x1, 49, 180, 26, 48, 14);
    } else if (kind == HUD_ROUND) {
        hud_ring(d, cx, 72, 9, 16); hud_bar(d, cx, 107, 0, 0, 20, 5);
        if (deg > 135 || deg < -135) deg = deg > 0 ? 135 : -135;       /* beside the way in */
        hud_bar(d, cx, 72, deg, 15, 23, 5); hud_head(d, cx, 72, deg, 21, 35, deg >= 120 || deg <= -120 ? 8 : 11);
    } else if (kind == HUD_ARRIVE) { hud_ring(d, cx, 72, 22, 30); hud_dot(d, cx, 72, 11); }
    else if (kind == HUD_FORK) {                           /* two ways on: ours with the arrow, the other one thin */
        hud_bar(d, cx, 107, 0, 0, 31, 6); hud_dot(d, cx, 76, 6);
        hud_bar(d, cx, 76, -30 * s, 0, 30, 3);
        hud_bar(d, cx, 76, 30 * s, 0, 24, 6); hud_head(d, cx, 76, 30 * s, 22, 42, 14);
    } else if (kind == HUD_EXIT) {                         /* the road goes on thin, we leave it */
        hud_bar(d, cx, 107, 0, 0, 33, 6); hud_dot(d, cx, 74, 6);
        hud_bar(d, cx, 74, 0, 0, 38, 3);
        hud_bar(d, cx, 74, 45 * s, 0, 24, 6); hud_head(d, cx, 74, 45 * s, 22, 42, 14);
    } else if (kind == HUD_MERGE) {                        /* from beside the road (thin) onto it; s: the way we move */
        int x0 = cx - 16 * s;
        hud_bar(d, cx, 107, 0, 0, 50, 3);
        hud_bar(d, x0, 107, 0, 0, 22, 6); hud_dot(d, x0, 85, 6);
        hud_bar(d, x0, 85, 30 * s, 0, 32, 6); hud_dot(d, cx, 57, 6);
        hud_bar(d, cx, 57, 0, 0, 8, 6); hud_head(d, cx, 57, 0, 6, 28, 15);
    } else if (kind == HUD_ARRIVE_SIDE) {                  /* the place beside the road */
        int x0 = cx - 12 * s, x1 = cx + 16 * s;
        hud_bar(d, x0, 107, 0, 0, 40, 6); hud_head(d, x0, 107, 0, 38, 62, 15);
        hud_ring(d, x1, 62, 9, 15); hud_dot(d, x1, 62, 5);
    } else if (kind == HUD_FERRY) {
        static const short hull[8] = {52, 82, 120, 82, 108, 98, 64, 98}, cabin[8] = {66, 68, 104, 68, 104, 79, 66, 79},
                           funnel[8] = {80, 54, 92, 54, 92, 65, 80, 65};
        hud_poly(d, 4, hull); hud_poly(d, 4, cabin); hud_poly(d, 4, funnel);
        hud_bar(d, 86, 104, 90, -34, 34, 2);
    }
}

/* ---- commands ---- */
static HudCmd* hud_cmd(HudQueue* q, unsigned fkt, unsigned area) {
    if (q->n >= HUD_MAX_CMD) return 0;
    HudCmd* c = &q->c[(q->at + q->n++) % HUD_MAX_CMD];
    c->fkt = (unsigned short)fkt; c->len = 2; c->b[0] = 0; c->b[1] = (unsigned char)area;
    return c;
}
static void hud_u8(HudCmd* c, int v) { if (c && c->len < HUD_CMD_BYTES) c->b[c->len++] = (unsigned char)v; }
static void hud_u16(HudCmd* c, int v) { hud_u8(c, v >> 8 & 0xff); hud_u8(c, v & 0xff); }
static void hud_show(HudQueue* q, unsigned area, int on) { if (area) hud_u8(hud_cmd(q, 0x204, area), on ? 1 : 0); }
static void hud_clear(HudQueue* q, unsigned area) { hud_cmd(q, 0x220, area); }
static void hud_text(HudQueue* q, unsigned area, const char* s) {
    if (!area) return;
    HudCmd* c = hud_cmd(q, 0x210, area);
    hud_u8(c, 0);
    for (int i = 0; s[i] && i < 8; ++i) hud_u16(c, (unsigned char)s[i]);
    hud_u16(c, 0);
}
static void hud_switch(HudQueue* q, unsigned from, unsigned to) { hud_u16(hud_cmd(q, 0x20e, from), (int)to); }
/* The frame comes up, as BMW's does when a guidance starts: the first arrow area off, the second on, both empty, then the
 * frame instead of the other one. The second arrow area is the one on show then. */
static void hud_begin(HudQueue* q) {
    hud_clear(q, HUD_BUF_A); hud_clear(q, HUD_BUF_B);
    hud_show(q, HUD_BUF_A, 0); hud_show(q, HUD_BUF_B, 1);
    hud_show(q, HUD_DIST, 1); hud_show(q, HUD_UNIT, 1);
    if (g_hud_at.other) hud_switch(q, g_hud_at.other, HUD_AREA);
    hud_show(q, HUD_AREA, 1);
}
static void hud_end(HudQueue* q) {
    hud_clear(q, HUD_BUF_A); hud_clear(q, HUD_BUF_B);
    hud_text(q, HUD_DIST, ""); hud_text(q, HUD_UNIT, "");
    hud_show(q, HUD_AREA, 0);
}
/* Draws into the buffer that is not shown, then shows it. Returns the buffer shown. */
/* The picture moved to the middle of its square, and made smaller if it is larger than that. */
struct HudFit { int x, y, size; };                 /* x, y: twice the middle; size: the larger side */
static HudFit hud_fit_of(const HudPicture* d) {
    int lo[2] = {9999, 9999}, hi[2] = {-9999, -9999};
    for (int i = 0; i < d->n; ++i)
        for (int k = 0; k < 2 * d->p[i].n; ++k) {
            int v = d->p[i].xy[k];
            if (v < lo[k & 1]) lo[k & 1] = v;
            if (v > hi[k & 1]) hi[k & 1] = v;
        }
    HudFit f = {lo[0] + hi[0], lo[1] + hi[1], hi[0] - lo[0] > hi[1] - lo[1] ? hi[0] - lo[0] : hi[1] - lo[1]};
    if (f.size < 2 * g_hud_at.half) f.size = 2 * g_hud_at.half;
    return f;
}
static int hud_fit(int v, int mid2, int size, int to) {
    int r = (2 * v - mid2) * g_hud_at.half;
    return to + (r >= 0 ? r + size / 2 : r - size / 2) / size;
}
static unsigned hud_picture(HudQueue* q, unsigned shown, const HudPicture* d) {
    unsigned next = shown == HUD_BUF_A ? HUD_BUF_B : HUD_BUF_A;
    HudFit f = hud_fit_of(d);
    hud_clear(q, next);
    hud_u8(hud_cmd(q, 0x21b, next), g_hud_at.colour);
    for (int i = 0; i < d->n; ++i) {
        HudCmd* c = hud_cmd(q, 0x21d, next);
        hud_u16(c, i + 1); hud_u8(c, 3); hud_u8(c, d->p[i].n);
        for (int k = 0; k < d->p[i].n; ++k) {
            hud_u16(c, hud_fit(d->p[i].xy[2 * k], f.x, f.size, g_hud_at.cx));
            hud_u16(c, hud_fit(d->p[i].xy[2 * k + 1], f.y, f.size, g_hud_at.cy));
        }
    }
    hud_switch(q, shown, next);
    hud_clear(q, shown);
    return next;
}
/* The phone's distance text for the 4 places there are: "1,2" and "1.2" as 1.2. */
static void hud_distance(char* to, const char* from) {
    int n = 0;
    for (int i = 0; from[i] && n < 4; ++i) {
        char ch = from[i] == ',' ? '.' : from[i];
        if ((ch >= '0' && ch <= '9') || ch == '.') to[n++] = ch;
    }
    while (n && to[n - 1] == '.') --n;
    to[n] = 0;
}
static const char* hud_unit(int u) { static const char* const t[5] = {"km", "mi", "m", "yd", "ft"}; return u >= 0 && u < 5 ? t[u] : ""; }
#endif
