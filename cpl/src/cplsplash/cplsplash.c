/* cplsplash: opt-in installer progress screen for the CarPlay stick on the BMW CIC.
 *
 * QNX 6.3 / SH4. We ask the CIC's layer manager for a displayable of our own,
 * instead of drawing into the HMI's surface (the HMI repaints it):
 *   gf_dev_attach -> gf_display_attach -> lmgrComponentConnect ->
 *   lmgrRegisterDisplayable -> lmgrGetVfb -> attach each surface by sid ->
 *   libgf drawing -> lmgrUpdateVfb -> lmgrShowDisplayables({cid});
 * on exit we hand the screen back with lmgrShowDisplayables({256}).
 *
 * Progress is polled from /tmp/cpl_progress (written by copie_scr.sh):
 *   "<pct> <text>" | "ERR <text>" | "EXIT".
 * The installer starts us only when CPLSPLASH and SPLASH.ON are on the stick
 * root; neither is copied to flash, so the normal install stays unchanged.
 *
 * Log: /fs/usb0/CPLSPLASH.TXT (one write per event, no buffering).
 * No QNX gf headers ship with the 6.3 SH SDK: the few declarations below
 * follow gf/gf.h (packed structs, <_pack1.h>); only pointers/ints are passed.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <time.h>

typedef unsigned gf_sid_t;
typedef unsigned gf_color_t;
typedef struct _gf_dev *gf_dev_t;
typedef struct _gf_display *gf_display_t;
typedef struct _gf_surface *gf_surface_t;
typedef struct _gf_context *gf_context_t;

#pragma pack(1)
typedef struct { unsigned ndisplays, flags; const char *description; unsigned vendor_id, device_id;
                 int index; long reserved[3]; } gf_dev_info_t;
typedef struct { unsigned nlayers, main_layer_index; unsigned short xres, yres; unsigned format;
                 int refresh; long reserved[6]; } gf_display_info_t;
typedef struct { gf_sid_t sid; int w, h; unsigned format, stride; unsigned char *vaddr;
                 unsigned long long paddr; int ncolors; void *colors; unsigned flags;
                 long reserved[6]; } gf_surface_info_t;
#pragma pack()

#define GF_ERR_OK 0
#define GF_DEVICE_INDEX(n) ((const char *)(n))
extern int gf_dev_attach(gf_dev_t *, const char *, gf_dev_info_t *);
extern int gf_display_attach(gf_display_t *, gf_dev_t, unsigned, gf_display_info_t *);
extern int gf_surface_attach_by_sid(gf_surface_t *, gf_dev_t, gf_sid_t);
extern void gf_surface_free(gf_surface_t);
extern gf_surface_info_t *gf_surface_get_info(gf_surface_t, gf_surface_info_t *);
extern int gf_context_create(gf_context_t *);
extern int gf_context_set_surface(gf_context_t, gf_surface_t);
extern gf_color_t gf_context_set_fgcolor(gf_context_t, gf_color_t);
extern int gf_draw_begin(gf_context_t);
extern void gf_draw_end(gf_context_t);
extern int gf_draw_rect(gf_context_t, int, int, int, int);
extern int gf_draw_flush(gf_context_t);

extern int lmgrComponentConnect(void);
extern int lmgrComponentDisconnect(void);
extern int lmgrRegisterDisplayable(int cid, int w, int h, int flags);
extern int lmgrUnregisterDisplayable(int cid);
extern int lmgrGetVfb(int cid, int out[3]);
extern int lmgrUpdateVfb(int cid);
extern int lmgrShowDisplayables(int *cids, int n, int display);

#define PROGRESS "/tmp/cpl_progress"
#define LOGF "/fs/usb0/CPLSPLASH.TXT"
#define STICK "/fs/usb0/CPL"
#define HMI_CID 256
#define HOLD_S 8
#define MAX_S 240
#define PERIOD_US 200000

#define C_BG 0x101418
#define C_FG 0xffffff
#define C_DIM 0x8a96a3
#define C_BAR 0x2f8f4e
#define C_BARBG 0x2a3038
#define C_ERR 0xd23c3c

/* Compact 5x7 font, bit 4 = left column; unknown characters draw as space. */
static const char kChars[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.,:-%/()_>!";
static const unsigned char kGlyph[][7] = {
    {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
    {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
    {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
    {17,27,21,21,17,17,17},{17,17,25,21,19,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
    {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
    {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
    {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},
    {2,6,10,18,31,2,2},{31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},
    {14,17,17,14,17,17,14},{14,17,17,15,1,2,12},
    {0,0,0,0,0,12,12},{0,0,0,0,12,4,8},{0,12,12,0,12,12,0},{0,0,0,31,0,0,0},
    {24,25,2,4,8,19,3},{1,1,2,4,8,16,16},{2,4,8,8,8,4,2},{8,4,2,2,2,4,8},
    {0,0,0,0,0,0,31},{8,4,2,1,2,4,8},{4,4,4,4,4,0,4}};

/* BMW roundel, white glyph from custom/icons/bmw-white/icon_104.png.
 * The PNG's alpha channel is the mask (>= 64 = glyph); it is run-length encoded
 * here so the CIC needs no PNG decoder. 397 runs, 104x104 pixels. */
typedef struct { unsigned char y, x, w; } GlyphRun;
static const GlyphRun kRoundel[] = {
    {  1, 17, 70}, {  2, 14,  4}, {  2, 21, 62}, {  2, 86,  4},
    {  3, 12,  2}, {  3, 16, 72}, {  3, 90,  2}, {  4, 10,  2},
    {  4, 13, 78}, {  4, 92,  2}, {  5,  9,  1}, {  5, 11, 82},
    {  5, 94,  1}, {  6,  8,  1}, {  6, 10, 84}, {  6, 95,  1},
    {  7,  7,  1}, {  7,  9, 86}, {  7, 96,  1}, {  8,  6,  1},
    {  8,  8, 88}, {  8, 97,  1}, {  9,  5,  1}, {  9,  7, 90},
    {  9, 98,  1}, { 10,  4,  1}, { 10,  6, 92}, { 10, 99,  1},
    { 11,  5, 93}, { 11, 99,  1}, { 12,  3,  1}, { 12,  5, 94},
    { 12,100,  1}, { 13,  3,  1}, { 13,  5, 94}, { 13,100,  1},
    { 14,  2,  1}, { 14,  4, 96}, { 14,101,  1}, { 15,  2,  1},
    { 15,  4, 96}, { 15,101,  1}, { 16,  2,100}, { 17,  1,102},
    { 18,  1,  1}, { 18,  3, 46}, { 18, 55, 46}, { 18,102,  1},
    { 19,  1,  1}, { 19,  3, 40}, { 19, 61, 40}, { 19,102,  1},
    { 20,  1, 39}, { 20, 64, 39}, { 21,  1, 37}, { 21, 45, 14},
    { 21, 66, 37}, { 22,  1, 35}, { 22, 42,  7}, { 22, 50,  4},
    { 22, 55,  7}, { 22, 68, 35}, { 23,  1, 33}, { 23, 39,  8},
    { 23, 51,  2}, { 23, 57,  8}, { 23, 70, 33}, { 24,  1, 32},
    { 24, 37, 10}, { 24, 51,  2}, { 24, 57, 10}, { 24, 71, 32},
    { 25,  1, 30}, { 25, 36, 11}, { 25, 51,  2}, { 25, 57, 11},
    { 25, 73, 30}, { 26,  1, 29}, { 26, 34, 13}, { 26, 49,  1},
    { 26, 54,  1}, { 26, 57, 13}, { 26, 74, 29}, { 27,  1, 28},
    { 27, 33, 14}, { 27, 49,  1}, { 27, 54,  1}, { 27, 57, 14},
    { 27, 75, 28}, { 28,  1, 27}, { 28, 31, 16}, { 28, 49,  2},
    { 28, 53,  2}, { 28, 57, 15}, { 28, 76, 27}, { 29,  1, 26},
    { 29, 30, 17}, { 29, 49,  6}, { 29, 57, 13}, { 29, 71,  3},
    { 29, 77, 26}, { 30,  1, 25}, { 30, 29,  2}, { 30, 34, 13},
    { 30, 49,  6}, { 30, 57, 12}, { 30, 72,  3}, { 30, 78, 25},
    { 31,  1, 24}, { 31, 28,  2}, { 31, 35, 33}, { 31, 71,  5},
    { 31, 79, 24}, { 32,  1, 24}, { 32, 28,  2}, { 32, 32,  1},
    { 32, 37, 10}, { 32, 57, 11}, { 32, 70,  6}, { 32, 79, 24},
    { 33,  1, 23}, { 33, 27,  2}, { 33, 31,  2}, { 33, 38,  6},
    { 33, 60,  7}, { 33, 69,  2}, { 33, 74,  3}, { 33, 80, 23},
    { 34,  1, 22}, { 34, 26,  2}, { 34, 30,  2}, { 34, 34,  2},
    { 34, 38,  4}, { 34, 46,  6}, { 34, 62,  4}, { 34, 74,  4},
    { 34, 81, 22}, { 35,  1, 22}, { 35, 25,  2}, { 35, 30,  1},
    { 35, 34,  2}, { 35, 38,  2}, { 35, 44,  8}, { 35, 64,  2},
    { 35, 70,  1}, { 35, 73,  3}, { 35, 77,  1}, { 35, 81, 22},
    { 36,  1, 21}, { 36, 25,  3}, { 36, 33,  2}, { 36, 37,  2},
    { 36, 42, 10}, { 36, 65,  2}, { 36, 68,  3}, { 36, 73,  1},
    { 36, 77,  2}, { 36, 82, 21}, { 37,  1, 21}, { 37, 24,  5},
    { 37, 32,  2}, { 37, 36,  2}, { 37, 40, 12}, { 37, 66,  4},
    { 37, 77,  3}, { 37, 82, 21}, { 38,  1, 20}, { 38, 24,  6},
    { 38, 35,  2}, { 38, 39, 13}, { 38, 67,  3}, { 38, 75,  5},
    { 38, 83, 20}, { 39,  1, 20}, { 39, 23,  8}, { 39, 34,  2},
    { 39, 38, 14}, { 39, 68,  2}, { 39, 73,  8}, { 39, 83, 20},
    { 40,  1, 19}, { 40, 23,  9}, { 40, 34,  1}, { 40, 37, 15},
    { 40, 69,  1}, { 40, 71, 10}, { 40, 84, 19}, { 41,  1, 19},
    { 41, 23, 12}, { 41, 37, 15}, { 41, 69, 12}, { 41, 84, 19},
    { 42,  1, 19}, { 42, 22, 12}, { 42, 36, 16}, { 42, 70, 12},
    { 42, 84, 19}, { 43,  1, 19}, { 43, 22, 12}, { 43, 35, 17},
    { 43, 70, 12}, { 43, 84, 19}, { 44,  1, 18}, { 44, 22, 11},
    { 44, 35, 17}, { 44, 71, 11}, { 44, 85, 18}, { 45,  1, 18},
    { 45, 21, 12}, { 45, 35, 17}, { 45, 71, 12}, { 45, 85, 18},
    { 46,  1, 18}, { 46, 21, 12}, { 46, 34, 18}, { 46, 71, 12},
    { 46, 85, 18}, { 47,  1, 18}, { 47, 21, 11}, { 47, 34, 18},
    { 47, 72, 11}, { 47, 85, 18}, { 48,  1, 18}, { 48, 21, 11},
    { 48, 34, 18}, { 48, 72, 11}, { 48, 85, 18}, { 49,  1, 18},
    { 49, 21, 11}, { 49, 34, 18}, { 49, 72, 11}, { 49, 85, 18},
    { 50,  1, 17}, { 50, 21, 11}, { 50, 34, 18}, { 50, 72, 11},
    { 50, 85, 18}, { 51,  1, 17}, { 51, 21, 11}, { 51, 34, 18},
    { 51, 72, 11}, { 51, 85, 18}, { 52,  1, 17}, { 52, 21, 11},
    { 52, 52, 18}, { 52, 72, 11}, { 52, 86, 17}, { 53,  1, 18},
    { 53, 21, 11}, { 53, 52, 18}, { 53, 72, 11}, { 53, 85, 18},
    { 54,  1, 18}, { 54, 21, 11}, { 54, 52, 18}, { 54, 72, 11},
    { 54, 85, 18}, { 55,  1, 18}, { 55, 21, 11}, { 55, 52, 18},
    { 55, 72, 11}, { 55, 85, 18}, { 56,  1, 18}, { 56, 21, 11},
    { 56, 52, 18}, { 56, 72, 11}, { 56, 85, 18}, { 57,  1, 18},
    { 57, 21, 12}, { 57, 52, 18}, { 57, 71, 12}, { 57, 85, 18},
    { 58,  1, 18}, { 58, 21, 12}, { 58, 52, 17}, { 58, 71, 12},
    { 58, 85, 18}, { 59,  1, 18}, { 59, 22, 11}, { 59, 52, 17},
    { 59, 71, 11}, { 59, 85, 18}, { 60,  1, 19}, { 60, 22, 12},
    { 60, 52, 17}, { 60, 70, 12}, { 60, 84, 19}, { 61,  1, 19},
    { 61, 22, 12}, { 61, 52, 16}, { 61, 70, 12}, { 61, 84, 19},
    { 62,  1, 19}, { 62, 22, 13}, { 62, 52, 15}, { 62, 69, 12},
    { 62, 84, 19}, { 63,  1, 20}, { 63, 23, 13}, { 63, 52, 15},
    { 63, 68, 13}, { 63, 83, 20}, { 64,  1, 20}, { 64, 23, 13},
    { 64, 52, 14}, { 64, 68, 13}, { 64, 83, 20}, { 65,  1, 20},
    { 65, 24, 13}, { 65, 52, 13}, { 65, 67, 13}, { 65, 83, 20},
    { 66,  0, 22}, { 66, 24, 14}, { 66, 52, 12}, { 66, 66, 14},
    { 66, 82, 22}, { 67,  0, 22}, { 67, 25, 14}, { 67, 52, 10},
    { 67, 65, 14}, { 67, 82, 22}, { 68,  0, 23}, { 68, 25, 16},
    { 68, 52,  9}, { 68, 63, 16}, { 68, 81, 23}, { 69,  0, 23},
    { 69, 26, 16}, { 69, 52,  6}, { 69, 62, 16}, { 69, 81, 23},
    { 70,  0, 24}, { 70, 27, 17}, { 70, 52,  2}, { 70, 60, 17},
    { 70, 80, 24}, { 71,  0, 25}, { 71, 28, 19}, { 71, 57, 19},
    { 71, 79, 25}, { 72,  0, 26}, { 72, 28, 48}, { 72, 78, 26},
    { 73,  0, 26}, { 73, 29, 46}, { 73, 78, 26}, { 74,  0, 27},
    { 74, 30, 44}, { 74, 77, 27}, { 75,  0, 28}, { 75, 31, 42},
    { 75, 76, 28}, { 76,  0, 29}, { 76, 33, 38}, { 76, 75, 29},
    { 77,  0, 30}, { 77, 34, 36}, { 77, 74, 30}, { 78,  0, 32},
    { 78, 35, 34}, { 78, 72, 32}, { 79,  0, 33}, { 79, 37, 30},
    { 79, 71, 33}, { 80,  0, 35}, { 80, 39, 26}, { 80, 69, 35},
    { 81,  0, 36}, { 81, 41, 22}, { 81, 68, 36}, { 82,  0, 38},
    { 82, 45, 14}, { 82, 66, 38}, { 83,  0, 41}, { 83, 63, 41},
    { 84,  0, 44}, { 84, 60, 44}, { 85,  0,104}, { 86,  1,102},
    { 87,  1,102}, { 88,  1,102}, { 89,  2,100}, { 90,  2,100},
    { 91,  2,100}, { 92,  3, 98}, { 93,  4, 96}, { 94,  4, 96},
    { 95,  5, 94}, { 96,  6, 92}, { 97,  7, 90}, { 98,  8, 88},
    { 99,  9, 86}, {100, 11, 82}, {101, 12, 79}, {102, 15, 74},
    {103, 18, 68},
};

static gf_context_t g_ctx;

/* All buffers of our displayable (double/triple buffered by the layer manager). */
#define MAXB 4
static gf_surface_t g_sf[MAXB];
static gf_context_t g_cx[MAXB];
static int g_sid[MAXB], g_w[MAXB], g_h[MAXB], g_n;

static void collect(gf_dev_t dev, const int vfb[3], int w, int h, FILE *log) {
    int k;
    for (k = 0; k < 3 && g_n < MAXB; k++) {
        int sid = vfb[k], dup = 0, i;
        if (sid < 0) continue;
        for (i = 0; i < g_n; i++) if (g_sid[i] == sid) dup = 1;
        if (dup) continue;
        gf_surface_t sf = 0;
        int rc = gf_surface_attach_by_sid(&sf, dev, (gf_sid_t)sid);
        if (rc != GF_ERR_OK) { if (log) fprintf(log, "attach sid %d (word %d) -> %d\n", sid, k, rc); continue; }
        gf_surface_info_t si; memset(&si, 0, sizeof si);
        gf_surface_get_info(sf, &si);
        if (log) fprintf(log, "attach sid %d (word %d): %dx%d fmt=%x stride=%u\n", sid, k, si.w, si.h, si.format, si.stride);
        if (si.w < w / 2 || si.h < h / 2) { gf_surface_free(sf); continue; }
        gf_context_t cx;
        if (gf_context_create(&cx) != GF_ERR_OK) { gf_surface_free(sf); continue; }
        if (gf_context_set_surface(cx, sf) != GF_ERR_OK) { gf_surface_free(sf); continue; }
        g_sf[g_n] = sf; g_cx[g_n] = cx; g_sid[g_n] = sid; g_w[g_n] = si.w; g_h[g_n] = si.h; g_n++;
        if (log) { fprintf(log, "  buffer %d = sid %d\n", g_n - 1, sid); fflush(log); }
    }
}

static void rect(int x, int y, int w, int h, gf_color_t c) {
    if (w <= 0 || h <= 0) return;
    gf_context_set_fgcolor(g_ctx, c);
    gf_draw_rect(g_ctx, x, y, x + w - 1, y + h - 1);
}

static int text_w(const char *s, int sc) { return (int)strlen(s) * 6 * sc - sc; }

static void text(int x, int y, const char *s, int sc, gf_color_t c) {
    gf_context_set_fgcolor(g_ctx, c);
    for (; *s; ++s, x += 6 * sc) {
        int ch = *s >= 'a' && *s <= 'z' ? *s - 32 : *s;
        const char *p = ch == ' ' ? 0 : strchr(kChars, ch);
        if (!p) continue;   /* leave a space for unknown glyphs */
        const unsigned char *g = kGlyph[p - kChars];
        int r, col;
        for (r = 0; r < 7; ++r)
            for (col = 0; col < 5; ++col)
                if (g[r] & (16 >> col))
                    gf_draw_rect(g_ctx, x + col * sc, y + r * sc, x + col * sc + sc - 1, y + r * sc + sc - 1);
    }
}

static void roundel(int x0, int y0, int sc) {
    unsigned i;
    gf_context_set_fgcolor(g_ctx, C_FG);
    for (i = 0; i < sizeof kRoundel / sizeof kRoundel[0]; i++) {
        const GlyphRun *r = &kRoundel[i];
        gf_draw_rect(g_ctx, x0 + r->x * sc, y0 + r->y * sc,
                     x0 + (r->x + r->w) * sc - 1, y0 + (r->y + 1) * sc - 1);
    }
}

static void paint(int w, int h, int pct, int err, const char *msg) {
    const int sc = 1, gw = 104 * sc;
    int gy = h / 5, gx = (w - gw) / 2;
    rect(0, 0, w, h, C_BG);
    roundel(gx, gy, sc);
    {
        const char *t1 = "APPLE CARPLAY";
        text((w - text_w(t1, 5)) / 2, gy + gw + 12, t1, 5, C_FG);
    }
    {
        const char *t2 = err ? "INSTALL FAILED" : pct >= 100 ? "INSTALLED" : "INSTALLING...";
        text((w - text_w(t2, 3)) / 2, gy + gw + 56, t2, 3, err ? C_ERR : C_DIM);
    }
    {
        int bx = w / 8, bw = w - 2 * bx, by = h * 2 / 3, bh = 26;
        char m[64];
        rect(bx, by, bw, bh, C_BARBG);
        rect(bx, by, err ? bw : bw * pct / 100, bh, err ? C_ERR : C_BAR);
        strncpy(m, msg, sizeof m - 1); m[sizeof m - 1] = 0;
        while (text_w(m, 3) > w - 20 && strlen(m) > 1) m[strlen(m) - 1] = 0;
        text((w - text_w(m, 3)) / 2, by + bh + 18, m, 3, C_FG);
    }
}

static void paint_all(int w, int h, int pct, int err, const char *msg) {
    int i;
    for (i = 0; i < g_n; i++) {
        g_ctx = g_cx[i];
        if (gf_draw_begin(g_ctx) != GF_ERR_OK) continue;
        paint(w, h, pct, err, msg);
        gf_draw_flush(g_ctx);
        gf_draw_end(g_ctx);
    }
}

/* "<pct> <text>" | "ERR <text>" | "EXIT". Returns -1 to exit. */
static int read_progress(int *pct, int *err, char *msg, int n) {
    FILE *f = fopen(PROGRESS, "r");
    char line[96] = "";
    if (!f) return 0;
    if (!fgets(line, sizeof line, f)) line[0] = 0;
    fclose(f);
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "EXIT", 4)) return -1;
    {
        char *sp = strchr(line, ' ');
        const char *t = sp ? sp + 1 : "";
        if (!strncmp(line, "ERR", 3)) *err = 1;
        else { *err = 0; *pct = atoi(line); if (*pct < 0) *pct = 0; if (*pct > 100) *pct = 100; }
        strncpy(msg, t, n - 1); msg[n - 1] = 0;
    }
    return 0;
}

int main(int argc, char **argv) {
    int cid = argc >= 2 ? atoi(argv[1]) : 301;   /* 300 is aapsplash's; 0x200/0x201/0x210/0x211 are reserved */
    FILE *log = fopen(LOGF, "w");
#define L(...) do { if (log) { fprintf(log, __VA_ARGS__); fflush(log); } } while (0)
    gf_dev_t dev; gf_display_t disp;
    gf_dev_info_t di; gf_display_info_t dpi; memset(&di, 0, sizeof di); memset(&dpi, 0, sizeof dpi);
    int rc, vfb[3] = {-1, -1, -1}, w, h;
    if ((rc = gf_dev_attach(&dev, GF_DEVICE_INDEX(0), &di)) != GF_ERR_OK) { L("dev_attach %d\n", rc); return 1; }
    if ((rc = gf_display_attach(&disp, dev, 0, &dpi)) != GF_ERR_OK) { L("display_attach %d\n", rc); return 1; }
    w = dpi.xres; h = dpi.yres;
    L("display %dx%d nlayers=%u main=%u fmt=%x\n", w, h, dpi.nlayers, dpi.main_layer_index, dpi.format);
    if ((rc = lmgrComponentConnect()) != 0) { L("lmgrComponentConnect %d\n", rc); return 1; }
    if ((rc = lmgrRegisterDisplayable(cid, w, h, 0)) != 0) {
        L("lmgrRegisterDisplayable(%d) %d\n", cid, rc); lmgrComponentDisconnect(); return 1;
    }
    rc = lmgrGetVfb(cid, vfb);
    L("cid %d registered, GetVfb %d uid=%d sid=%d alpha=%d\n", cid, rc, vfb[0], vfb[1], vfb[2]);
    if (rc != 0) { L("GetVfb failed\n"); lmgrUnregisterDisplayable(cid); lmgrComponentDisconnect(); return 1; }
    collect(dev, vfb, w, h, log);
    if (!g_n) { L("no usable surface\n"); lmgrUnregisterDisplayable(cid); lmgrComponentDisconnect(); return 1; }
    w = g_w[0]; h = g_h[0];

    {
        int pct = -1, err = 0, shown = 0, last_pct = -2, last_err = -1;
        char msg[64] = "PLEASE WAIT", last_msg[64] = "";
        time_t start = time(0), done = 0;
        for (;;) {
            int p = pct < 0 ? 0 : pct, nb;
            time_t now;
            if (read_progress(&p, &err, msg, sizeof msg) < 0) break;
            if (access(STICK, F_OK) != 0) { L("stick removed\n"); break; }
            pct = p;
            now = time(0);
            if ((err || pct >= 100) && !done) done = now;
            if (!(err || pct >= 100)) done = 0;
            if ((done && now - done >= HOLD_S) || now - start >= MAX_S) break;
            if (pct != last_pct || err != last_err || strcmp(msg, last_msg)) {
                /* UpdateVfb flips buffers: a newly handed-out one must be painted too. */
                paint_all(w, h, pct, err, msg);
                rc = lmgrUpdateVfb(cid);
                nb = g_n;
                if (lmgrGetVfb(cid, vfb) == 0) collect(dev, vfb, w, h, log);
                if (g_n != nb) { paint_all(w, h, pct, err, msg); rc = lmgrUpdateVfb(cid); }
                if (!shown) {
                    int cids[1] = {cid};
                    int rs = lmgrShowDisplayables(cids, 1, 0);
                    L("UpdateVfb %d, ShowDisplayables(%d) %d\n", rc, cid, rs);
                    shown = 1;
                }
                last_pct = pct; last_err = err; strcpy(last_msg, msg);
            }
            usleep(PERIOD_US);
        }
        if (shown) {
            int hmi[1] = {HMI_CID};
            rc = lmgrShowDisplayables(hmi, 1, 0);
            L("ShowDisplayables(%d) %d\n", HMI_CID, rc);
        }
    }
    for (rc = 0; rc < g_n; rc++) gf_surface_free(g_sf[rc]);
    rc = lmgrUnregisterDisplayable(cid);
    L("Unregister %d\n", rc);
    lmgrComponentDisconnect();
    if (log) fclose(log);
    return 0;
}
