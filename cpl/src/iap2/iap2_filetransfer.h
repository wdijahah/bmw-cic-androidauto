/*
 * Receiver for the iAP2 file transfer session (session id 12). The phone uses
 * it to push now-playing artwork once the accessory has subscribed to
 * now-playing updates; every transfer must be answered or the phone stalls.
 * Ports DiPlay's transport/Iap2FileTransferReceiver.
 *
 * Datagram: transfer id | flags/opcode | data. Opcode is the low nibble:
 * 0 data (0x40 = last), 1 start, 2 cancel, 4 setup, 5 success. Setup carries a
 * u64 size at offset 2 and a u16 file type at offset 10; only type 2
 * (now-playing artwork) is accepted.
 */
#ifndef IAP2_FILETRANSFER_H
#define IAP2_FILETRANSFER_H

#include <stddef.h>
#include <stdint.h>

#define IAP2_FT_MAX_PENDING 4
#define IAP2_FT_ARTWORK 2
#define IAP2_FT_QUEUE_IDS 3   /* the playback queue: 8 byte ids */
#define IAP2_FT_QUEUE_ITEMS 6 /* the playback queue: u32 0 count, u32 1 start, per item a group 2 like MediaItemAttributes */
#define IAP2_FT_MAX_QUEUE_BYTES 262144
#define IAP2_FT_MAX_ARTWORK_BYTES 2097152
#define IAP2_FT_MAX_REPLIES 2

struct iap2_ft_pending {
    int used;
    int id;
    int type;
    uint64_t order; /* insertion order, to evict the oldest */
    size_t expected;
    size_t received;
    uint8_t *data;
};

struct iap2_ft_receiver {
    struct iap2_ft_pending pending[IAP2_FT_MAX_PENDING + 1];
    uint64_t next_order;
};

/* What to do after one datagram. Replies are two-byte datagrams for session
 * 12, in order. `completed` is set when a transfer ended; `data` is then the
 * malloc'd artwork (caller frees) or NULL with len 0 for a cancelled, rejected
 * or empty transfer, which DiPlay reports as "artwork cleared". */
struct iap2_ft_outcome {
    uint8_t replies[IAP2_FT_MAX_REPLIES][2];
    int reply_count;
    int completed;
    int id;
    int type;
    uint8_t *data;
    size_t len;
};

/* NULL: the queue is neither asked for nor taken. Set before a link starts; called on the pump thread. */
extern void (*iap2_queue_probe)(int type, const uint8_t *data, size_t len);
/* Going to an entry of the queue (0x5003), which the identification has to list: 0 not offered, 1 offered, 2 the phone took
 * it, -1 the phone refused the identification with it (the next one goes without). Set with iap2_queue_probe. */
extern volatile int iap2_queue_jump;

void iap2_ft_init(struct iap2_ft_receiver *r);
void iap2_ft_clear(struct iap2_ft_receiver *r);
void iap2_ft_accept(struct iap2_ft_receiver *r, const uint8_t *datagram, size_t len,
                    struct iap2_ft_outcome *out);

#endif
