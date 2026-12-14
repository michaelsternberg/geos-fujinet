/*
 * FujiNet Terminal, record 3: saved passwords, encrypted with a key made from a master password
 * (docs/dev/terminal.md, "Passwords", mode 2). All the hashing is FujiNet's (SHA-256: HASH_INPUT $C8, HASH_COMPUTE $C7,
 * HASH_OUTPUT $C5), and its random numbers ($D3): the 6502 does no cryptography.
 *
 *   salt   16 random bytes, made when the master password is set (the phone book's header)
 *   key    K = SHA-256(salt | master), then K = SHA-256(K | salt) ROUNDS times; kept in memory (master_key) until quit
 *   check  SHA-256(K | "check"), its first 8 bytes (the header): a wrong master password is caught
 *   entry  4 random bytes N (new each time it's saved), the password P (up to 31 characters, 0s after it) as
 *          P XOR SHA-256(K | N)
 */

#include <geos.h>
#include <string.h>
#include "fujinet.h"
#include "term.h"

#define HASH_INPUT 0xc8
#define HASH_COMPUTE 0xc7
#define HASH_OUTPUT 0xc5
#define RANDOM 0xd3
#define SHA256 2
#define ROUNDS 100                      /* each 3 SIO commands */

unsigned char master_key[32], pb_have_key;
static unsigned char hbuf[64], t[32];

/* SHA-256(a | b) into out (32 bytes); 0 if FujiNet didn't answer */
static unsigned char sha(const void *a, unsigned char na, const void *b, unsigned char nb, unsigned char *out)
{
    unsigned char n = na + nb;
    memcpy(hbuf, a, na);
    memcpy(hbuf + na, b, nb);
    return fn_cmd(FN_DEV_FUJI, HASH_INPUT, FN_WRITE, hbuf, n, n, 0, 5) == FN_OK
        && fn_cmd(FN_DEV_FUJI, HASH_COMPUTE, FN_NONE, 0, 0, SHA256, 0, 5) == FN_OK
        && fn_cmd(FN_DEV_FUJI, HASH_OUTPUT, FN_READ, out, 32, 0, 0, 5) == FN_OK;
}

static unsigned char rnd(unsigned char *out, unsigned char n)
{
    for (; n; n -= 4, out += 4)
        if (fn_cmd(FN_DEV_FUJI, RANDOM, FN_READ, out, 4, 0, 0, 5) != FN_OK)
            return 0;
    return 1;
}

/* K from the master password and the header's salt into key; the check value into chk (8 bytes) */
static unsigned char derive(const char *master, unsigned char *key, unsigned char *chk)
{
    unsigned char i;
    if (!sha(PB_HEAD->salt, 16, master, strlen(master), key))
        return 0;
    for (i = 0; i < ROUNDS; ++i)
        if (!sha(key, 32, PB_HEAD->salt, 16, key))
            return 0;
    if (!sha(key, 32, "check", 5, t))
        return 0;
    memcpy(chk, t, 8);
    return 1;
}

/* e's password sealed with key: plain (up to 31 characters) */
static unsigned char seal(pb_entry_t *e, const unsigned char *key, const char *plain)
{
    unsigned char i;
    if (!rnd(e->nonce, 4) || !sha(key, 32, e->nonce, 4, t))
        return 0;
    memset(e->pw, 0, 32);
    strncpy((char *)e->pw, plain, 31);
    for (i = 0; i < 32; ++i)
        e->pw[i] ^= t[i];
    return 1;
}

/* a sealed password (its nonce, pw) opened with key into out (33 bytes) */
static unsigned char open_pw(const unsigned char *nonce, const unsigned char *pw, const unsigned char *key, char *out)
{
    unsigned char i;
    if (!sha(key, 32, nonce, 4, t))
        return 0;
    for (i = 0; i < 32; ++i)
        out[i] = pw[i] ^ t[i];
    out[31] = out[32] = 0;
    return 1;
}

static void wipe(void)
{
    memset(hbuf, 0, sizeof(hbuf));
    memset(t, 0, sizeof(t));
}

static void fail(void)
{
    wipe();
    ui_error("FujiNet couldn't make the key.");
}

/* the key in memory: asked for (the master password) if it isn't yet; 0 if there's no master password, or it was
   wrong or cancelled */
unsigned char pb_unlock(void)
{
    static char master[33];
    unsigned char chk[8], ok;

    if (pb_have_key)
        return 1;
    if (!PB_HEAD->master) {
        ui_message("No master password yet:", "file -> master password...");
        return 0;
    }
    master[0] = 0;
    if (!ui_ask_password("Master password:", master, 32))
        return 0;
    ok = derive(master, master_key, chk);
    memset(master, 0, sizeof(master));
    wipe();
    if (!ok) {
        fail();
        return 0;
    }
    if (memcmp(chk, PB_HEAD->check, 8)) {
        memset(master_key, 0, 32);
        ui_message("That isn't the master password.", "");
        return 0;
    }
    pb_have_key = 1;
    return 1;
}

/* a sealed password (an entry's nonce and pw) opened into out (33 bytes), the key asked for first if need be */
static unsigned char unseal(const unsigned char *nonce, const unsigned char *pw, char *out)
{
    unsigned char ok = pb_unlock() && open_pw(nonce, pw, master_key, out);
    wipe();
    return ok;
}

/* entry e's saved password into out (33 bytes) */
unsigned char pb_open(const pb_entry_t *e, char *out)
{
    return unseal(e->nonce, e->pw, out);
}

/* plain saved in entry e (the key asked for, or the master password set, first) */
unsigned char pb_seal(pb_entry_t *e, const char *plain)
{
    unsigned char ok;
    if (!PB_HEAD->master && !pb_master())
        return 0;
    ok = pb_unlock() && seal(e, master_key, plain);
    wipe();
    return ok;
}

/* a (new) master password: asked twice; the saved passwords sealed again with the new key. 0 if cancelled. */
unsigned char pb_master(void)
{
    static char a[33], b[33];
    static unsigned char key[32], chk[8], salt[16];
    unsigned char i, ok = 0;
    pb_entry_t *e;

    if (PB_HEAD->master && !pb_unlock())
        return 0;
    a[0] = b[0] = 0;
    if (!ui_ask_password("New master password:", a, 32) || !ui_ask_password("The same again:", b, 32))
        goto out;
    if (strcmp(a, b)) {
        ui_message("They aren't the same:", "the master password wasn't changed.");
        goto out;
    }
    if (!a[0]) {
        ui_message("A master password can't be empty.", "");
        goto out;
    }
    memcpy(salt, PB_HEAD->salt, 16);    /* (the old one, should anything fail) */
    if (!rnd(PB_HEAD->salt, 16) || !derive(a, key, chk)) {
        memcpy(PB_HEAD->salt, salt, 16);
        fail();
        goto out;
    }
    for (i = 0; i < PB_HEAD->count; ++i) {      /* each saved password: opened with the old key, sealed with the new */
        e = PB_ENTRY(i);
        if (e->pwmode != PW_SAVED)
            continue;
        if (!open_pw(e->nonce, e->pw, master_key, a) || !seal(e, key, a)) {
            fail();
            pb_reload = 1;              /* (record 1 reads what's on the disk, as it was) */
            goto out;
        }
    }
    memcpy(master_key, key, 32);
    memcpy(PB_HEAD->check, chk, 8);
    PB_HEAD->master = 1;
    pb_have_key = 1;
    ok = 1;
out:
    memset(a, 0, sizeof(a));
    memset(b, 0, sizeof(b));
    memset(key, 0, sizeof(key));
    wipe();
    return ok;
}

/* the master password forgotten (asked first): the saved passwords wiped (those entries ask again), the entries
   kept; 1 if so */
unsigned char pb_forget(void)
{
    unsigned char i;
    pb_entry_t *e;

    if (DlgBoxYesNo("Forget the master password and", "every saved password?") != YES)
        return 0;
    for (i = 0; i < PB_HEAD->count; ++i) {
        e = PB_ENTRY(i);
        if (e->pwmode == PW_SAVED) {
            e->pwmode = PW_ASK;
            memset(e->pw, 0, 32);
        }
    }
    memset(PB_HEAD->salt, 0, 16 + 8);
    PB_HEAD->master = 0;
    memset(master_key, 0, 32);
    pb_have_key = 0;
    return 1;
}

/* "send password": the connection's saved password typed */
void pb_send(void)
{
    static char p[33];
    if (!sess_saved) {
        ui_message("This connection has no", "saved password.");
        return;
    }
    if (unseal(sess_nonce, sess_pw, p))
        tx((const unsigned char *)p, strlen(p));
    memset(p, 0, sizeof(p));
}
