/* unish: helper of the universal install stick (uni/) for the BMW CIC HIGH.
 *
 *   unish dec <in> <out> [-r TEXT]... [-s FROM TO]... [-t FROM TO]... [-p TEXT]
 *       Decode a package's encoded copie_scr.sh <in> and write the plain script to <out>.
 *       The result must be a script: it starts with "#!", holds no NUL byte and has a
 *       newline (it is refused otherwise: a file that was not encoded with the CIC's key).
 *       -r TEXT       the decoded script must contain TEXT (exit 5 if not)
 *       -s FROM TO    replace every FROM by TO; FROM must occur at least once (exit 5 if not)
 *       -t FROM TO    replace every FROM by TO, if any (none is fine)
 *       -p TEXT       insert TEXT right after the first line (the #! line)
 *       Checks and replacements run in the order given, each on the result of the one before,
 *       the prelude last. In TEXT/FROM/TO the escapes \n, \t and \\ stand for a newline, a
 *       tab and a backslash. One line per option goes to stdout: "UNISH <opt> <n> <FROM>"
 *       with n = occurrences found.
 *   unish reboot
 *       sync + clean CIC reboot (sysmgr_reboot), as dspload sysreboot does. The installer
 *       uses a dspload first; this is the fallback when none is left on the CIC.
 *
 * Exit codes: 0 ok, 2 usage, 3 read/write error or too big, 4 not a script, 5 -r/-s not found.
 *
 * The encoding (also aa/tools/encdec_sh.py, a port of EncDecSH.cpp): every byte XOR the low
 * byte of a 32-bit generator seeded 0x001BE3AC whose first output is discarded. Encoding and
 * decoding are the same operation. It does not authenticate anything.
 *
 * Plain C99 for ntosh-gcc 3.3.5 (QNX 6.3, SH4), libc only.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#ifdef __QNXNTO__
#include <sys/sysmgr.h>
#endif

#define MAX_SCRIPT (1024L * 1024L)   /* the installers are a few kB */
#define MAX_OPTS 32

struct buf {
    char *p;
    long n;
};

static unsigned long g_seed;

static unsigned long prng_rand(void)
{
    unsigned long prev = g_seed, r1, r3;
    r1 = ((g_seed >> 1) | (g_seed << 31)) & 0xFFFFFFFFUL;
    r3 = (((r1 >> 16) & 0xFFUL) + r1) & 0xFFFFFFFFUL;
    r1 = ((r3 >> 8) & 0xFFUL) << 16;
    g_seed = (r3 - r1) & 0xFFFFFFFFUL;
    return prev;
}

static void transform(char *p, long n)
{
    long i;
    g_seed = 0x001BE3ACUL;
    prng_rand();   /* the original discards its first value */
    for (i = 0; i < n; i++)
        p[i] = (char)((unsigned char)p[i] ^ (unsigned char)(prng_rand() & 0xFFUL));
}

/* \n \t \\ -> newline, tab, backslash (in place; the result is never longer) */
static void unescape(char *s)
{
    char *d = s;
    while (*s) {
        if (s[0] == '\\' && s[1] == 'n') { *d++ = '\n'; s += 2; }
        else if (s[0] == '\\' && s[1] == 't') { *d++ = '\t'; s += 2; }
        else if (s[0] == '\\' && s[1] == '\\') { *d++ = '\\'; s += 2; }
        else *d++ = *s++;
    }
    *d = 0;
}

static long count(const struct buf *b, const char *from)
{
    long n = 0, i, fl = (long)strlen(from);
    if (fl == 0) return 0;
    for (i = 0; i + fl <= b->n; ) {
        if (memcmp(b->p + i, from, (size_t)fl) == 0) { n++; i += fl; }
        else i++;
    }
    return n;
}

/* replace every non-overlapping FROM (left to right) by TO; returns the count or -1 (no memory) */
static long replace(struct buf *b, const char *from, const char *to)
{
    long n = count(b, from), fl = (long)strlen(from), tl = (long)strlen(to), i, o;
    char *q;
    if (n <= 0) return n;
    q = malloc((size_t)(b->n + n * (tl > fl ? tl - fl : 0) + 1));
    if (!q) return -1;
    for (i = 0, o = 0; i < b->n; ) {
        if (i + fl <= b->n && memcmp(b->p + i, from, (size_t)fl) == 0) {
            memcpy(q + o, to, (size_t)tl); o += tl; i += fl;
        } else q[o++] = b->p[i++];
    }
    free(b->p);
    b->p = q;
    b->n = o;
    return n;
}

static int insert_after_first_line(struct buf *b, const char *text)
{
    long tl = (long)strlen(text), at;
    char *nl = memchr(b->p, '\n', (size_t)b->n), *q;
    if (!nl) return -1;
    at = (long)(nl - b->p) + 1;
    q = malloc((size_t)(b->n + tl + 1));
    if (!q) return -1;
    memcpy(q, b->p, (size_t)at);
    memcpy(q + at, text, (size_t)tl);
    memcpy(q + at + tl, b->p + at, (size_t)(b->n - at));
    free(b->p);
    b->p = q;
    b->n += tl;
    return 0;
}

static int read_file(const char *path, struct buf *b)
{
    FILE *f = fopen(path, "rb");
    long n = 0;
    size_t r;
    b->p = malloc((size_t)MAX_SCRIPT + 1);
    b->n = 0;
    if (!f || !b->p) { if (f) fclose(f); printf("UNISH_READ_FAILED %s\n", path); return 3; }
    while ((r = fread(b->p + n, 1, (size_t)(MAX_SCRIPT + 1 - n), f)) > 0) {
        n += (long)r;
        if (n > MAX_SCRIPT) break;
    }
    if (ferror(f)) { fclose(f); printf("UNISH_READ_FAILED %s\n", path); return 3; }
    fclose(f);
    if (n > MAX_SCRIPT) { printf("UNISH_TOO_BIG %s\n", path); return 3; }
    b->n = n;
    return 0;
}

static int write_file(const char *path, const struct buf *b)
{
    FILE *f = fopen(path, "wb");
    int bad;
    if (!f) { printf("UNISH_WRITE_FAILED %s\n", path); return 3; }
    bad = b->n > 0 && fwrite(b->p, 1, (size_t)b->n, f) != (size_t)b->n;
    if (fclose(f) != 0) bad = 1;
    if (bad) {
        printf("UNISH_WRITE_FAILED %s\n", path);
        remove(path);
        return 3;
    }
    return 0;
}

/* "UNISH <opt> <n> <text>", the text escaped again (one line) */
static void report(const char *opt, long n, const char *s)
{
    printf("UNISH %s %ld ", opt, n);
    for (; *s; s++) {
        if (*s == '\n') fputs("\\n", stdout);
        else if (*s == '\t') fputs("\\t", stdout);
        else if (*s == '\\') fputs("\\\\", stdout);
        else putchar(*s);
    }
    putchar('\n');
}

static int usage(void)
{
    printf("usage: unish dec <in> <out> [-r TEXT]... [-s FROM TO]... [-t FROM TO]... [-p TEXT]\n"
           "       unish reboot\n");
    return 2;
}

static int dec(int argc, char **argv)
{
    struct buf b;
    const char *prelude = NULL;
    int i, rc;
    long n;

    if (argc < 4) return usage();
    /* check the options before touching any file */
    for (i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "-r") || !strcmp(argv[i], "-p")) {
            if (i + 1 >= argc) return usage();
            i += 1;
        } else if (!strcmp(argv[i], "-s") || !strcmp(argv[i], "-t")) {
            if (i + 2 >= argc) return usage();
            i += 2;
        } else return usage();
    }
    for (i = 4; i < argc; i++) unescape(argv[i]);   /* option names have no backslash */

    rc = read_file(argv[2], &b);
    if (rc) return rc;
    transform(b.p, b.n);
    if (b.n < 3 || b.p[0] != '#' || b.p[1] != '!' || memchr(b.p, 0, (size_t)b.n) || !memchr(b.p, '\n', (size_t)b.n)) {
        printf("UNISH_NOT_A_SCRIPT %s (not encoded with the CIC's key?)\n", argv[2]);
        return 4;
    }

    for (i = 4; i < argc; i++) {
        if (!strcmp(argv[i], "-p")) {
            prelude = argv[++i];
        } else if (!strcmp(argv[i], "-r")) {
            n = count(&b, argv[i + 1]);
            report("-r", n, argv[i + 1]);
            if (n < 1) { printf("UNISH_REQUIRED_TEXT_MISSING\n"); return 5; }
            i += 1;
        } else {   /* -s or -t */
            int must = !strcmp(argv[i], "-s");
            n = replace(&b, argv[i + 1], argv[i + 2]);
            report(argv[i], n, argv[i + 1]);
            if (n < 0) { printf("UNISH_NO_MEMORY\n"); return 3; }
            if (must && n < 1) { printf("UNISH_REQUIRED_TEXT_MISSING\n"); return 5; }
            i += 2;
        }
    }
    if (prelude && insert_after_first_line(&b, prelude)) { printf("UNISH_NO_MEMORY\n"); return 3; }
    rc = write_file(argv[3], &b);
    free(b.p);
    return rc;
}

int main(int argc, char **argv)
{
    const char *mode = argc > 1 ? argv[1] : "";
    setvbuf(stdout, NULL, _IONBF, 0);
    if (!strcmp(mode, "dec")) return dec(argc, argv);
    if (!strcmp(mode, "reboot") && argc == 2) {
#ifdef __QNXNTO__
        printf("SYSREBOOT in 3 s\n"); sync(); sleep(3); sync();
        return sysmgr_reboot();
#else
        printf("UNISH_REBOOT_UNSUPPORTED (not QNX)\n");
        return 1;
#endif
    }
    return usage();
}
