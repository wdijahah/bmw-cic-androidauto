/* The phones paired over Bluetooth (bt_stack.c), for the Phones page. */
#ifndef BT_PHONES_H
#define BT_PHONES_H

#ifdef __cplusplus
extern "C" {
#endif

#define BT_PHONE_NAME 48

/* One known phone, for the Phones page. */
struct bt_phone {
    char mac[18];
    char name[BT_PHONE_NAME]; /* ASCII; "" until it has connected once */
    int main;                 /* called first */
    int used;                 /* has run CarPlay here */
    int here;                 /* connected now */
};

/* The Phones page, with or without a running stack; state_dir is the stack's. From any thread. */
int bt_phones_list(const char *state_dir, struct bt_phone *out, int max); /* in calling order; returns how many there are */
int bt_phones_set_main(const char *state_dir, const char *mac, int on);
int bt_phones_remove(const char *state_dir, const char *mac); /* the phone must pair again */
/* Calls this phone first, once; NULL: calls nobody, so that a new phone can pair. Applies to the running stack, else to
 * the next one if it starts within a minute. -1 while a phone is connected. */
int bt_phones_ask(const char *mac);

#ifdef __cplusplus
}
#endif

#endif
