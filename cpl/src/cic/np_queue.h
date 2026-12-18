/* The phone's playback queue, for the track list in the instrument cluster: what the phone says about it (iAP2 0x5001,
 * group 1: 2 the index of the track that plays, 3 how many there are, 7 the app, 13 may be set), and the titles.
 *
 * Titles come from the queue's file if the phone sends one (0x5001 1/14, 1/15). Where it says the list is not available
 * (Apple Music in CarPlay, iOS 27.2.1, 17 Dec 2026), they are learnt: a title belongs to the index it has played at. Title
 * and index come in separate messages, so a pair counts only when neither has changed for NPQ_STEADY_MS. A track with
 * another title than the one kept for its index means another order: everything learnt is dropped. A queue that only gets
 * longer (a station: it has no list, and grows while it plays) keeps the titles up to the track that plays; a queue with
 * another name is another one.
 * If all of the queue's tracks are in the phone's library, the file may have ids only. Their titles are learnt too, until the
 * phone sends a list with titles (it does when autoplay adds tracks). Reading the library for them is no way out: it can
 * only be had as a whole.
 * A track picked among those the app adds at the end (autoplay) turns the queue into a station, without a list: what came
 * after that track in the old list is taken to come after it in the station too, until a track plays that is not it.
 * No locks, no calls. */
#ifndef NP_QUEUE_H
#define NP_QUEUE_H
#include <stdint.h>
#include <string.h>

enum { NPQ_MAX = 512, NPQ_TITLE = 64, NPQ_STEADY_MS = 1500 };
struct np_queue {
    int32_t index, count;         /* -1 / 0 not known */
    int can_set, sent;            /* sent: the titles are the phone's own list */
    long changed_ms;
    char app[32], name[64];
    int32_t listed;               /* how many tracks the phone's file had, 0 none */
    int ids;                      /* it was one of ids */
    int radio;                    /* a station: it never has a list */
    uint64_t id[NPQ_MAX];
    char title[NPQ_MAX][NPQ_TITLE];
    int old_n;                    /* the last list the phone sent */
    char old[NPQ_MAX][NPQ_TITLE];
};

static void npq_forget(struct np_queue *q)
{
    if (q->sent) {
        memcpy(q->old, q->title, sizeof(q->old));
        q->old_n = q->listed < NPQ_MAX ? (int)q->listed : NPQ_MAX;
    }
    memset(q->title, 0, sizeof(q->title));
    q->sent = q->ids = 0;
    q->listed = 0;
}
static void npq_clear(struct np_queue *q)
{
    memset(q, 0, sizeof(*q));
    q->index = -1;
}
static void npq_copy(char *to, const uint8_t *from, size_t len, size_t cap)
{
    size_t n = 0;
    for (; n < len && n + 1 < cap && from[n]; n++)
        to[n] = (char)from[n];
    to[n] = '\0';
}
/* Where in the old list title is, -1 if it is not. The last one, if it is there more than once. */
static int npq_old(const struct np_queue *q, const char *title)
{
    char t[NPQ_TITLE];
    int i = q->old_n;
    npq_copy(t, (const uint8_t *)title, strlen(title), sizeof(t));
    if (!t[0])
        return -1;
    while (--i >= 0 && strcmp(q->old[i], t) != 0)
        ;
    return i;
}
/* The station goes on as the old list did: title plays at its index now. */
static void npq_go_on(struct np_queue *q, const char *title)
{
    int i, k;
    if (!q->radio)
        return;
    i = npq_old(q, title);
    for (k = 1; i >= 0 && i + k < q->old_n && q->index + k < q->count && q->index + k < NPQ_MAX; k++)
        if (!q->title[q->index + k][0])
            memcpy(q->title[q->index + k], q->old[i + k], NPQ_TITLE);
}
/* title: what plays now. Keeps it for its index if both have been steady. */
static void npq_learn(struct np_queue *q, const char *title, long now_ms)
{
    char t[NPQ_TITLE];
    if (q->sent || !title[0] || q->index < 0 || q->index >= q->count || q->index >= NPQ_MAX ||
        now_ms - q->changed_ms < NPQ_STEADY_MS)
        return;
    npq_copy(t, (const uint8_t *)title, strlen(title), sizeof(t));
    if (strcmp(q->title[q->index], t) == 0) {
        npq_go_on(q, t);
        return;
    }
    if (q->title[q->index][0]) {
        if (q->ids)
            return;
        npq_forget(q);
        q->old_n = 0;
    }
    memcpy(q->title[q->index], t, sizeof(t));
    npq_go_on(q, t);
}
static uint32_t npq_u32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
/* PlaybackAttributes (group 1 of 0x5001). Call npq_learn() with the old title first. */
static void npq_playback(struct np_queue *q, const uint8_t *data, size_t len, long now_ms)
{
    struct iap2_param p;
    size_t at = 0;
    while (iap2_param_next(data, len, &at, &p) == 1) {
        if ((p.id == 2 || p.id == 3) && p.len == 4) {
            uint32_t v = npq_u32(p.data);
            int32_t n = v > 1000000 ? (p.id == 2 ? -1 : 0) : (int32_t)v;
            if (p.id == 2 && n != q->index) {
                q->index = n;
                q->changed_ms = now_ms;
            } else if (p.id == 3 && n != q->count) {
                if (q->listed && n == q->listed) {
                    ;                                          /* the file came first */
                } else if (n > q->count && q->count > 0 && q->index >= 0 && !q->sent && !q->ids) {
                    for (int32_t i = q->index + 1; i < NPQ_MAX; i++)
                        q->title[i][0] = '\0';
                } else {
                    npq_forget(q);
                }
                q->count = n;
                q->changed_ms = now_ms;
            }
        } else if (p.id == 13 && p.len == 1) {
            q->can_set = p.data[0] != 0;
        } else if (p.id == 8) {                                /* the library; "ITRL" in hex: Apple Music Radio */
            size_t i;
            q->radio = 0;
            for (i = 0; i + 8 <= p.len; i++)
                q->radio |= memcmp(p.data + i, "4954524C", 8) == 0;
        } else if (p.id == 10) {
            char name[sizeof(q->name)];
            npq_copy(name, p.data, p.len, sizeof(name));
            if (strcmp(name, q->name) != 0) {
                memcpy(q->name, name, sizeof(name));
                npq_forget(q);
                q->changed_ms = now_ms;
            }
        } else if (p.id == 7) {
            char app[sizeof(q->app)];
            npq_copy(app, p.data, p.len, sizeof(app));
            if (strcmp(app, q->app) != 0) {
                memcpy(q->app, app, sizeof(app));
                npq_forget(q);
            }
        }
    }
}
/* The queue's file: u32 0 count, u32 1 the first entry's index, a group 2 per entry (1 its title). Returns the entries. */
static int npq_file(struct np_queue *q, const uint8_t *data, size_t len)
{
    struct iap2_param p, t;
    size_t at = 0;
    uint32_t start = 0;
    int n = 0;
    while (iap2_param_next(data, len, &at, &p) == 1) {
        if (p.id == 1 && p.len == 4)
            start = npq_u32(p.data);
        if (p.id != 2)
            continue;
        if (!n++ && !start)
            npq_forget(q);
        if (start < NPQ_MAX && start + n - 1 < NPQ_MAX && iap2_param_find(p.data, p.len, 1, &t) == 1)
            npq_copy(q->title[start + n - 1], t.data, t.len, NPQ_TITLE);
    }
    if (n) {
        q->sent = 1;
        q->ids = 0;
        q->listed = (int32_t)(start + n);
    }
    return n;
}
/* The other kind of file: 8 bytes per track. The same one comes again after a skip: what was learnt stays. */
static int npq_ids(struct np_queue *q, const uint8_t *data, size_t len)
{
    uint64_t id;
    size_t i, k;
    int same = q->ids && (size_t)q->listed == len / 8;
    if (len < 8 || len % 8)
        return 0;
    for (i = 0; i < len / 8 && i < NPQ_MAX; i++) {
        for (id = 0, k = 0; k < 8; k++)
            id = id << 8 | data[8 * i + k];
        same &= q->id[i] == id;
        q->id[i] = id;
    }
    if (!same)
        npq_forget(q);
    q->listed = (int32_t)(len / 8);
    q->ids = 1;
    return (int)(len / 8);
}
#endif
