/* USER 1-4 share one flash object. Storing one kit reads the other three first, so a failed read there must
 * refuse the store, not carry on as if the other three were empty. Runs the real storage.c and the real
 * bb_uk_* functions, cut from bb_target_session.c by tests/run.sh into user_kit_store.inc. */
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
#include "bb_user_kit.h"
#define __attribute__(x)
#include "storage.c"
#undef __attribute__

static uint8_t flash[0x100000];
static int fail_read = -1, reads, erases;
static int st_read(uint32_t off, void *dst, uint32_t n) {
    if (reads++ == fail_read || off + n > sizeof flash) return -1;
    memcpy(dst, flash + off, n); return 0;
}
static int st_erase(uint32_t off) { erases++; memset(flash + off, 255, ST_SECTOR); return 0; }
static int st_prog(uint32_t off, const void *src, uint32_t n) {
    const uint8_t *p = src;
    for (uint32_t i = 0; i < n; i++) flash[off + i] &= p[i];
    return 0;
}

/* what the cut functions use from the rest of bb_target_session.c */
static uint8_t flash_ok = 1;
static struct { uint8_t wire[ST_PAYLOAD_MAX]; bb_user_kit pair[BB_UK_SLOTS]; } bb_session_memory;
static struct {
    uint8_t used, foreign, save_slot, origin, edits, stored;
    char name[BB_UK_SLOTS][BB_UK_NAME];
    bb_user_kit draft;
} bb_uk;
static const char *bb_session_message;
static int bb_session_job;
static int bb_session_request_ex(unsigned slot, int load, int claim) { (void)slot; (void)load; (void)claim; return 1; }
#define BB_TX(x) #x
#define BB_UK_OBJ (OBJ_UPRESET0+1u)
static bb_user_kit *bb_uk_bank4(void) { return bb_session_memory.pair; }
#include "user_kit_store.inc"

/* bb_user_kit.c's sample helper: not reached by the bank encoder or decoder */
uint32_t bb_sample_zero_after(const bb_sample_zone *z, uint32_t target);
uint32_t bb_sample_zero_after(const bb_sample_zone *z, uint32_t target) { (void)z; return target; }

static int store(unsigned slot, const char *name) {
    memset(&bb_uk.draft, 0, sizeof bb_uk.draft);
    memcpy(bb_uk.draft.name, name, strlen(name));
    bb_uk.draft.machines = 1; bb_uk.draft.key[0] = 0x12345678u;
    for (unsigned v = 0; v < BB_UK_VOICES; v++)
        bb_uk.draft.v[v] = (bb_uk_voice){0, (uint8_t)v, 100, 64, 127};
    bb_uk.save_slot = (uint8_t)slot;
    if (!bb_uk_store_request()) return 0;
    return !strcmp(bb_uk_store_commit(), "TX_USER_KIT_STORED");
}

int main(void) {
    int refused = 0;
    memset(flash, 255, sizeof flash);
    if (!store(0, "ONE") || !store(1, "TWO") || !store(2, "THREE") || bb_uk_bank_read() != 7u) {
        puts("FAIL: three kits did not store"); return 1;
    }
    for (int fault = 0; fault < 8; fault++) {
        static uint8_t before[sizeof flash];
        memcpy(before, flash, sizeof flash);
        reads = erases = 0; fail_read = fault;
        int ok = store(3, "FOUR");
        fail_read = -1;
        if (!ok && !erases && !memcmp(before, flash, sizeof flash)) refused++;
        unsigned used = bb_uk_bank_read();
        if ((used & 7u) != 7u || memcmp(bb_uk_bank4()[0].name, "ONE", 3) || memcmp(bb_uk_bank4()[2].name, "THREE", 5)) {
            printf("FAIL: read %d failed and the stored kits became %x\n", fault, used); return 1;
        }
        if (!store(3, "FOUR") || bb_uk_bank_read() != 15u) {   /* and the next try works */
            printf("FAIL: no store after failed read %d\n", fault); return 1;
        }
    }
    if (refused < 6) { printf("FAIL: only %d stores refused before the erase\n", refused); return 1; }
    printf("PASS: a failed read while storing a user kit keeps the other three (%d of 8 refused before the erase)\n", refused);
    return 0;
}
