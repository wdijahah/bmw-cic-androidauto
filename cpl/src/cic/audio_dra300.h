/* CarPlay media to the DRA300's decoder 3 (audio_dra300.c): CarPlay's only sound path.
 *
 * audio_dsp.c keeps the stream rules (which stream owns the output, LPCM conversion to 48 kHz
 * stereo) and hands the owner's frames to a dra_out. A dra_out is a jitter buffer and one writer thread on dra300_pcm (decoder 3,
 * WAVE 48 kHz / 16 bit / 2 ch; its codec guard is the only way to the DSP):
 *   - the phone's packets go into a FIFO (any thread, never blocks);
 *   - the writer takes one 504-frame pseudo pack at a time (32 + 2016 bytes: one 2 KB push buffer;
 *     pull, the default, sends 7 of them per 32 KB buffer), paced by the DSP's buffer returns and
 *     never faster than the CIC's clock + 312 ppm (100 ms or two buffers of credit), so a DSP that
 *     would take data as fast as it comes cannot run away;
 *   - drift: the FIFO level (smoothed at the phone's packets) is held at the target by resampling the
 *     media to the DSP's clock, at most 2000 ppm; a backlog after a gap or a closed session is cut
 *     back at once;
 *   - underrun: silence is written, the decoder keeps running, and
 *     the media restarts when the FIFO holds the target again;
 *   - prompts are not mixed here: they play on FABNavi under connection 0x58 and the CIC mixes them
 *     over this decoder's music (voice_qnx.c);
 *   - volume boost (media_gain_db.txt, off by default): a gain with a peak limiter on the finished pack;
 *   - idle: nothing for idle_stop_ms -> decoder closed with mmipc_writer's end of stream; opened
 *     again by the next packet; a failed open is retried with a growing delay. */
#ifndef CIC_AUDIO_DRA300_H
#define CIC_AUDIO_DRA300_H

#include <stddef.h>
#include <stdint.h>

#include "dra300_pcm.h"

#define DRA_RATE 48000
#define DRA_PACK_FRAMES 504          /* (0x800 - 32) / 4: one pack fills one push buffer */
#define DRA_PULL_PACKS_MAX 16        /* 16 packs of 2048 bytes fill a 32 KB pull buffer */

struct dra_out_cfg {
    int push;                        /* 0 pull (default), 1 push: dra300.push */
    int target_ms;                   /* FIFO level the writer holds (dra300_ms.txt) */
    int pull_packs;                  /* pull: packs per DSP buffer, 1..DRA_PULL_PACKS_MAX (dra300_packs.txt); 7 is what
                                      * mmipc_writer sends (73.5 ms a buffer), 16 fills it (168 ms): the DSP then holds
                                      * up to 336 ms, which plays on while the SH4 stands still (a flash reclaim) */
    int over_ms;                     /* above target + over_ms the oldest is dropped to the target */
    int idle_stop_ms;                /* no media this long: decoder closed */
    int reply_ms;                    /* dra300_pcm's command reply wait */
};
void dra_out_cfg_default(struct dra_out_cfg *c);

/* What audio_dsp reports to CPPlugin (cicplay_audio_state; values in cpl_paths.h). */
int dra_out_state(void);

/* The decoder backend: dra300_pcm, or the host test's fake. */
struct dra_backend {
    const char *name;
    void *(*open)(const struct dra_out_cfg *cfg);                 /* NULL: failed (logged) */
    long (*write)(void *h, const int16_t *pcm, size_t frames, int timeout_ms);
    int (*flush)(void *h);
    int (*query)(void *h, int wait_ms, struct dra300_pcm_stats *st);
    void (*close)(void *h, int play_out_ms);
};

struct dra_out;
/* Starts the writer thread; it opens decoder 3 at once. NULL: no memory or no thread (logged). */
struct dra_out *dra_out_start(const struct dra_out_cfg *cfg);
/* Plays out what is queued (at most ~300 ms), ends the decoder session, joins the thread. */
void dra_out_stop(struct dra_out *d);

/* Media of the current owner, 48 kHz. Never block; a full FIFO drops its oldest frames. */
void dra_out_push_be(struct dra_out *d, const uint8_t *be, size_t frames, int channels);
void dra_out_push_lr(struct dra_out *d, const int16_t *l, const int16_t *r, size_t frames);
/* A new owner, or the owner flushed: what is queued is dropped, the media primes again. */
void dra_out_restart(struct dra_out *d, const char *why);

/* Volume boost of the media, any thread, acts at once (no file, no lock): 0 (off), 3, 6 or 9 dB; anything else is off. */
void dra_out_boost(int db);
/* 1 while a prompt plays over the music (0x58 granted): the boost is off, so the CIC turns the music down to the level
 * it would have without one. */
void dra_out_prompt(int on);

/* Session start (CPPlugin, before auxsrc and cicaalive): opens decoder 3 and closes it again, nothing
 * played. 0 = it opened and started (WAVE 48 kHz), < 0 = it did not (the reason is logged; the state is
 * FAILED until an open works). */
int dra_out_probe(const struct dra_out_cfg *cfg);

#endif
