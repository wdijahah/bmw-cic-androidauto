#include "cp_logpage.h"

#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#ifdef __QNXNTO__
#include <process.h>
#endif

#include "airplay/ap_net.h"
#include "cic/cpl_paths.h"
#include "cp_log.h"

#define TAG "logpage"

#define PORT 80
#define PRIO 8                 /* below HmiMain's executor (9) and everything that carries sound or picture */
#define BUF 4096
#define NAME_MAX_LEN 60
#define SLOG_WAIT_MS 6000      /* sloginfo is slow on a busy CIC; what it wrote until then is sent */
#ifndef LOGPAGE_DIR            /* the host test has its own */
#define LOGPAGE_DIR CPL_LOGDIR
#endif

struct cp_logpage {
    volatile int stop;
    int listen_fd, fd;
    int bad;                   /* this connection failed: nothing more is sent on it */
    pthread_t tid;
    char b[BUF];
    char path[sizeof(LOGPAGE_DIR) + NAME_MAX_LEN + 2];
};

static void put(struct cp_logpage *p, const char *s, size_t n)
{
    if (!p->bad && n && (p->stop || ap_net_send_all(p->fd, s, n) != 0))
        p->bad = 1;
}

static void put_text(struct cp_logpage *p, const char *s) { put(p, s, strlen(s)); }

static int is_text(const char *name)
{
    size_t l = strlen(name);
    return l > 4 && (strcmp(name + l - 4, ".log") == 0 || strcmp(name + l - 4, ".txt") == 0);
}

/* A plain file of the log folder; its path goes to p->path. */
static int file_path(struct cp_logpage *p, const char *name, struct stat *st)
{
    if (name[0] == '.' || strlen(name) > NAME_MAX_LEN || strpbrk(name, "/<>\"'&%\r\n"))
        return 0;
    snprintf(p->path, sizeof(p->path), LOGPAGE_DIR "/%s", name);
    return stat(p->path, st) == 0 && S_ISREG(st->st_mode);
}

static void send_file(struct cp_logpage *p)
{
    int f = open(p->path, O_RDONLY);
    ssize_t n;
    if (f < 0)
        return;
    while (!p->bad && (n = read(f, p->b, BUF)) > 0)
        put(p, p->b, (size_t)n);
    close(f);
}

/* The system log, as the installer takes it. */
static void slog(struct cp_logpage *p)
{
#ifdef __QNXNTO__
    struct timespec t = {0, 50000000};
    int st, ms, pid = spawnl(P_NOWAIT, "/bin/ksh", "ksh", "-c", "sloginfo >" LOGPAGE_DIR "/slog_now.txt 2>&1",
                             (char *)0);
    for (ms = 0; pid > 0 && ms < SLOG_WAIT_MS && !p->stop && waitpid(pid, &st, WNOHANG) == 0; ms += 50)
        nanosleep(&t, NULL);
#else
    (void)p;
#endif
}

enum what { LIST, ALL, CLEAR };

static void each_file(struct cp_logpage *p, enum what what)
{
    DIR *d = opendir(LOGPAGE_DIR);
    struct dirent *e;
    while (d && !p->bad && (e = readdir(d)) != NULL) {
        struct stat st;
        if (!file_path(p, e->d_name, &st))
            continue;
        if (what == CLEAR) {
            /* Open logs are written with O_APPEND: emptied, not removed, so the writing goes on. */
            FILE *f = is_text(e->d_name) ? fopen(p->path, "w") : NULL;
            if (f)
                fclose(f);
            else
                unlink(p->path);
        } else if (what == LIST) {
            snprintf(p->b, BUF, "<p><a href=\"/f/%s\">%s</a> %ld KB", e->d_name, e->d_name,
                     ((long)st.st_size + 1023) / 1024);
            put_text(p, p->b);
        } else if (is_text(e->d_name)) {
            snprintf(p->b, BUF, "\n===== %s (%ld) =====\n", e->d_name, (long)st.st_size);
            put_text(p, p->b);
            send_file(p);
        }
    }
    if (d)
        closedir(d);
}

/* as: the name of the download, NULL for a page. */
static void ok_head(struct cp_logpage *p, const char *as)
{
    char h[256];
    snprintf(h, sizeof(h), "HTTP/1.1 200 OK\r\nConnection: close\r\nCache-Control: no-store\r\n"
             "Content-Type: %s%s%s\r\n\r\n",
             as ? "application/octet-stream\r\nContent-Disposition: attachment; filename=\""
                : "text/html; charset=utf-8",
             as ? as : "", as ? "\"" : "");
    put_text(p, h);
}

static void serve(struct cp_logpage *p)
{
    char *path, *end, name[NAME_MAX_LEN + 1];
    int len = 0, n, post;
    struct stat st;
    do {
        n = ap_net_recv(p->fd, p->b + len, (size_t)(BUF - 1 - len), 1000);
        if (n <= 0)
            return;
        p->b[len += n] = 0;
    } while (!strstr(p->b, "\r\n\r\n") && len < BUF - 1);
    path = strchr(p->b, ' ');
    if (!path || !(end = strchr(++path, ' ')))
        return;
    *end = 0;
    post = strncmp(p->b, "POST ", 5) == 0;
    if (post && strcmp(path, "/clear") == 0) {
        each_file(p, CLEAR);
        LOGI(TAG, "logs cleared from the phone");
        put_text(p, "HTTP/1.1 303 See Other\r\nLocation: /\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    } else if (!post && strcmp(path, "/") == 0) {
        ok_head(p, NULL);
        put_text(p, "<!doctype html><meta name=viewport content=\"width=device-width\"><title>CIC logs</title>"
                    "<body style=\"font:18px sans-serif;margin:20px\"><h2>CIC logs</h2>"
                    "<p><a href=/all><b>Save all logs</b></a>"
                    "<p>They contain the CarPlay Wi-Fi password and your phone's identifiers: "
                    "do not post them in public.");
        each_file(p, LIST);
        put_text(p, "<form method=post action=/clear onsubmit=\"return confirm('Delete all logs?')\">"
                    "<p><button style=\"font-size:18px\">Delete logs</button></form>");
    } else if (!post && strcmp(path, "/all") == 0) {
        slog(p);
        ok_head(p, "cplogs.txt");
        each_file(p, ALL);
        put_text(p, "\n===== end =====\n");
    } else if (!post && strncmp(path, "/f/", 3) == 0 && file_path(p, path + 3, &st)) {
        snprintf(name, sizeof(name), "%s", path + 3);
        ok_head(p, name);
        send_file(p);
    } else {
        put_text(p, "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\nConnection: close\r\n\r\n");
    }
}

static void *page_main(void *arg)
{
    struct cp_logpage *p = arg;
    struct sched_param sp;
    int policy;
    memset(&sp, 0, sizeof(sp));
    if (pthread_getschedparam(pthread_self(), &policy, &sp) == 0) {
        sp.sched_priority = PRIO;
        pthread_setschedparam(pthread_self(), policy, &sp);
    }
    while (!p->stop) {
        int fd = ap_net_accept(p->listen_fd, 200, NULL);
        if (fd == AP_NET_ACCEPT_TIMEOUT)
            continue;
        if (fd < 0)
            break;
        ap_net_send_timeout(fd, 2000);      /* a phone that went away must not hold cp_logpage_stop */
        p->fd = fd;
        p->bad = 0;
        serve(p);
        ap_net_close(fd);
    }
    return NULL;
}

struct cp_logpage *cp_logpage_start(void)
{
    struct cp_logpage *p = calloc(1, sizeof(*p));
    if (!p)
        return NULL;
    p->listen_fd = ap_net_tcp_listen(NULL, PORT, NULL);
    if (p->listen_fd < 0 || pthread_create(&p->tid, NULL, page_main, p) != 0) {
        LOGW(TAG, "[net.logpage] port %d or the thread not to be had: no log page", PORT);
        if (p->listen_fd >= 0)
            ap_net_close(p->listen_fd);
        free(p);
        return NULL;
    }
    LOGI(TAG, "logs at http://192.168.50.1/ while the phone is on our Wi-Fi");
    return p;
}

void cp_logpage_stop(struct cp_logpage *p)
{
    if (!p)
        return;
    p->stop = 1;
    pthread_join(p->tid, NULL);
    ap_net_close(p->listen_fd);
    free(p);
}
