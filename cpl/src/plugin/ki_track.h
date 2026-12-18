/* CarPlay's track in the instrument cluster's entertainment list: what does not need HmiMain.
 *
 * HmiMain (CPeerICWindow::updateKombiMiscFkts) sends the cluster's list as three properties of CDevKombiMiscFkts:
 * KIListContent, KIListPosition, KIListInfo. Read in B1107-501-1123B, used wherever that code is (ki_code_ok):
 *   KIListContent   +60 u8 rows, +64 rows, 24 bytes each; vtable entry 18 encodes and sends them
 *   a row           +0 u16 tag, +4 content type, +8 / +12 text formats, +16 text (THmiString), +20 symbol
 *   THmiString      one pointer to UTF-16 characters with a 0 at the end; 12 bytes before them: use count, length,
 *                   capacity. The sender takes one more use of it, sends at most 25 characters and gives the use back.
 * With CarPlay the source is AUX IN, for which HmiMain's list only says that AUX is active. */
#ifndef CPL_KI_TRACK_H
#define CPL_KI_TRACK_H

enum { KI_TEXT_MAX = 25, KI_ROW_BYTES = 24, KI_MAX_ROWS = 40 };
typedef unsigned short KiChar;
struct KiText { int uses, length, capacity; KiChar c[KI_TEXT_MAX + 3]; };

/* A character the cluster's font has, or 0 to leave it out: Latin-1, typographic quotes and dashes as ASCII. */
static unsigned ki_char(unsigned u) {
    if (u >= 0x20 && u < 0x7f) return u;
    if (u >= 0xa0 && u <= 0xff) return u == 0xa0 ? ' ' : u == 0xad ? 0 : u;
    if (u >= 0x2018 && u <= 0x201b) return '\'';
    if (u >= 0x201c && u <= 0x201f) return '"';
    if (u >= 0x2010 && u <= 0x2015) return '-';
    if (u == 0x2022) return 0xb7;
    if (u == 0x2026) return '.';
    if (u < 0x20 || u == 0x200b || u == 0x200e || u == 0x200f || u == 0xfeff || (u >= 0x300 && u < 0x370)) return 0;
    return '?';
}
/* UTF-8 to at most KI_TEXT_MAX characters. Returns the length. */
static int ki_text(KiText* t, const char* s) {
    const unsigned char* p = (const unsigned char*)s;
    int n = 0, shown = 0;
    while (*p && n < KI_TEXT_MAX) {
        unsigned u = *p++; int more = u >= 0xf0 ? 3 : u >= 0xe0 ? 2 : u >= 0xc0 ? 1 : 0;
        if (more) u &= 0x3f >> more;
        else if (u >= 0x80) continue;                      /* a stray continuation byte */
        while (more && (*p & 0xc0) == 0x80) { u = u << 6 | (*p++ & 0x3f); --more; }
        if (more) continue;                                /* cut short */
        u = ki_char(u);
        if (!u || (u == ' ' && !n)) continue;
        if (u != '?' && u != ' ') shown = 1;
        t->c[n++] = (KiChar)u;
    }
    while (n && t->c[n - 1] == ' ') --n;
    if (!shown) n = 0;                                     /* only characters the font does not have */
    t->c[n] = 0; t->uses = 0x100000; t->length = n; t->capacity = KI_TEXT_MAX + 3;
    return n;
}
/* The list's lines for a track. The box shows about 21 characters of a line: a longer title gets two, broken at a space. */
enum { KI_LINES = 3, KI_LINE_SHOWN = 21 };
static void ki_lines(KiText out[KI_LINES], const char* title, const char* artist, const char* album, int rows) {
    for (int i = 0; i < KI_LINES; ++i) ki_text(&out[i], "");
    const char* next[2] = {artist, album};
    int line = 1, at = 0, cut = 0;
    static KiText whole;
    ki_text(&whole, title);
    const char* p = title; int n = 0;
    for (; *p && n < KI_LINE_SHOWN + 1; ++p) {             /* p: the byte after n characters */
        if (((unsigned char)*p & 0xc0) == 0x80) continue;
        if (*p == ' ' && n) { at = (int)(p - title); cut = n; }
        ++n;
    }
    if (rows >= 3 && n > KI_LINE_SHOWN && cut >= 6 && at < 120) {
        char first[128]; int i = 0;
        for (; i < at; ++i) first[i] = title[i];
        first[i] = 0;
        ki_text(&out[0], first); ki_text(&out[1], title + at + 1); line = 2;
    } else out[0] = whole;
    for (int i = 0; i < 2 && line < KI_LINES; ++i) if (ki_text(&out[line], next[i]) > 0) ++line;
}
/* ---- the phone's queue as a list: the wheel moves a mark, a push plays the marked entry ---- */
enum { KI_LIST_MS = 8000 };                                /* without a step for this long the list is over */
struct KiList { int on, at; unsigned long ms; };
static int ki_list_on(const KiList* l, unsigned long now) { return l->on && now - l->ms < (unsigned long)KI_LIST_MS; }
/* A step of the wheel. The first one only opens the list, at the track that plays. */
static void ki_list_step(KiList* l, int down, int playing, int count, unsigned long now) {
    int at = ki_list_on(l, now) ? l->at + down : playing;
    l->at = at >= count ? count - 1 : at < 0 ? 0 : at;
    l->on = 1; l->ms = now;
}
/* BMW's own list in the cluster, as HmiMain sends it for music on a USB stick and for the radio (read in the car, 17 Dec 2026):
 *   rows        type 1, formats 0 / 1, no symbol; at most 30 at a time, tag: the entry's number from 1
 *   position    +58 all entries, +60 the one that plays (a tick), +62 the marked one (a frame)
 *   info        +60 format 6 (as AUX has), +80 / +84 / +88 the style: 3, 1, 3 (AUX: 4, 1, 3)
 * The cluster shows three and scrolls by itself within the rows it has. Near their end HmiMain sends others: the marked entry
 * then is the 19th of them, or on the way up the 12th. */
enum { KI_ROWS = 30, KI_STYLE = 3 };
struct KiRow { unsigned short tag, pad; int type, format1, format2; const KiChar* text; int symbol; };
/* The first entry to send, from 0; was: the one sent before, -1 none. */
static int ki_first(int was, int at, int count) {
    int last = count > KI_ROWS ? count - KI_ROWS : 0, f = was;
    if (f < 0 || f > last || at < f || at >= f + KI_ROWS) f = at < 23 ? 0 : at - 18;
    else if (at > f + 23) f = at - 18;
    else if (at < f + 6) f = at - 11;
    return f < 0 ? 0 : f > last ? last : f;
}
/* Its title, or "Track 23" if that is not known. */
static void ki_entry(char* b, unsigned cap, int i, const char* title) {
    unsigned n = 0; int v = i + 1, d = 1;
    while (title[n] && n + 1 < cap) { b[n] = title[n]; ++n; }
    if (!n) {
        for (const char* w = "Track "; *w; ++w) b[n++] = *w;
        while (v / d >= 10) d *= 10;
        for (; d; d /= 10) b[n++] = (char)('0' + v / d % 10);
    }
    b[n] = 0;
}
/* HmiMain's text: plausible, and its length (-1 not). */
static int ki_length(const KiChar* c) {
    const int* h = (const int*)c - 3;
    if (h[1] < 0 || h[1] > 512 || c[h[1]] != 0) return -1;
    return h[1];
}
/* "AUX" is in this text in every language of the CIC. */
static int ki_has_aux(const KiChar* c, int n) {
    for (int i = 0; i + 3 <= n; ++i)
        if ((c[i] | 32) == 'a' && (c[i + 1] | 32) == 'u' && (c[i + 2] | 32) == 'x') return 1;
    return 0;
}
static unsigned ki_fnv(const unsigned char* p, unsigned n) {
    unsigned h = 2166136261u;
    for (unsigned i = 0; i < n; ++i) h = ((h ^ p[i]) * 16777619u) & 0xffffffffu;
    return h;
}
/* The code the above was read from. It is position independent, so without its literals it is the same bytes in every
 * HmiMain that has it, wherever it is, and all of it is found from the vtable (which dlsym gives):
 *   the send            vtable entry 18
 *   a row               called from the send at +0x9a (bsrf), the distance in the send's literal at +0x1a4
 *   a row, second half  0x16c after the row's start, behind its literals and the jump table by content type
 * These hold everything the track's lines need: rows at +60 / +64, a row's fields, the text. */
enum { KI_SEND_BYTES = 0x18a, KI_ROW_CALL = 0x9a, KI_ROW_LITERAL = 0x1a4, KI_ROW_BYTES_1 = 0x11a, KI_ROW_SECOND = 0x16c,
       KI_ROW_BYTES_2 = 0x1aa };
static const unsigned kKiFnv[3] = {0xbab35515u, 0x5f51e06du, 0x2dfc4c47u};   /* send, row, row's second half */
/* send: vtable entry 18. lo..hi: where HmiMain's code may be. 1: it is the code that was read. */
static int ki_code_ok(const unsigned char* send, const unsigned char* lo, const unsigned char* hi) {
    if (!send || send < lo || send > hi || (unsigned long)(hi - send) < KI_ROW_LITERAL + 4) return 0;
    if (ki_fnv(send, KI_SEND_BYTES) != kKiFnv[0]) return 0;
    const unsigned char* l = send + KI_ROW_LITERAL;                            /* read bytewise: no alignment needed */
    long far = (long)(int)((unsigned)l[0] | (unsigned)l[1] << 8 | (unsigned)l[2] << 16 | (unsigned)l[3] << 24);
    long to_lo = (long)(lo - send), to_hi = (long)(hi - send), at = KI_ROW_CALL + 4 + far;
    if (at < to_lo || at > to_hi - (KI_ROW_SECOND + KI_ROW_BYTES_2)) return 0;
    const unsigned char* row = send + at;
    return ki_fnv(row, KI_ROW_BYTES_1) == kKiFnv[1] && ki_fnv(row + KI_ROW_SECOND, KI_ROW_BYTES_2) == kKiFnv[2];
}
/* ---- the queue as a list: the list's position and style too ----
 * Those are two more objects of the same device, KIListPosition and KIListInfo, each with a vtable that dlsym gives. What
 * is in them is checked by the code that sends them (vtable entry 14 of each): the position's reads +56 .. +62, the
 * info's +60 .. +88. Where they are is checked in the car's memory: seen from the content object, the position is 76
 * bytes further and the info 96 bytes before, each beginning with the pointer to its vtable. */
enum { KI_PART_SEND = 14, KI_TO_POSITION = 76, KI_TO_INFO = -96, KI_POSITION_BYTES = 0xdc, KI_INFO_BYTES = 0x4e4 };
static const unsigned kKiPartFnv[2] = {0x25641b2cu, 0xa1a7e793u};             /* position's send, info's send */
/* As ki_fnv, for code with its literals in between (the info's send is long): the 4 byte literals, which differ from
 * build to build, are left out. p: a function's start (a multiple of 4 in HmiMain); n: even, at most 2 * 640. */
static unsigned ki_fnv_code(const unsigned char* p, unsigned n) {
    static unsigned char mark[640];                        /* per 2 bytes: 1 part of a 4 byte literal, 2 a 2 byte one */
    unsigned h = 2166136261u, words = n / 2;
    if (words > sizeof(mark)) return 0;
    for (unsigned i = 0; i < words; ++i) mark[i] = 0;
    for (unsigned i = 0; i < words; ++i) {
        unsigned o = 2 * i, op = (unsigned)p[o] | (unsigned)p[o + 1] << 8;
        if (mark[i] == 1) continue;
        h = ((h ^ p[o]) * 16777619u) & 0xffffffffu; h = ((h ^ p[o + 1]) * 16777619u) & 0xffffffffu;
        if (mark[i]) continue;
        if (op >> 12 == 0xd) {                             /* mov.l @(disp,PC),Rn */
            unsigned l = (o & ~3u) + 4 + 4 * (op & 255);
            if (l + 4 <= n) mark[l / 2] = mark[l / 2 + 1] = 1;
        } else if (op >> 12 == 0x9) {                      /* mov.w @(disp,PC),Rn */
            unsigned l = o + 4 + 2 * (op & 255);
            if (l + 2 <= n && !mark[l / 2]) mark[l / 2] = 2;
        }
    }
    return h;
}
/* The two sends are the code that was read. */
static int ki_list_code_ok(const unsigned char* position, const unsigned char* info, const unsigned char* lo, const unsigned char* hi) {
    if (!position || !info || position < lo || info < lo || position > hi || info > hi) return 0;
    if ((unsigned long)(hi - position) < KI_POSITION_BYTES || (unsigned long)(hi - info) < KI_INFO_BYTES) return 0;
    return ki_fnv(position, KI_POSITION_BYTES) == kKiPartFnv[0] && ki_fnv_code(info, KI_INFO_BYTES) == kKiPartFnv[1];
}
/* content: the object whose send is running. vptr: what an object of each kind begins with (content, position, info). */
static int ki_parts_ok(const char* content, const unsigned long vptr[3]) {
    if (!content || ((unsigned long)content & 3UL) || !vptr[0] || !vptr[1] || !vptr[2]) return 0;
    return *(const unsigned long*)content == vptr[0] && *(const unsigned long*)(content + KI_TO_POSITION) == vptr[1] &&
           *(const unsigned long*)(content + KI_TO_INFO) == vptr[2];
}
/* B1107-501-1123B, where all of this was read: the function that fills the three (CPeerICWindow::updateKombiMiscFkts) and
 * where they are in the device. Only used if the check above does not find them there. */
struct KiCode { unsigned long at; unsigned bytes, fnv; };
static const KiCode kKiUpdate1123B = {0x089ec328UL, 0x230, 0x098b50f2u};
#endif
