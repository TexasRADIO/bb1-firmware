#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdio.h>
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
    for (uint32_t i=0; i<n; i++) flash[off+i] &= p[i];
    return 0;
}
int main(void) {
    uint8_t original[32], replacement[32], result[32];
    memset(flash, 255, sizeof flash); memset(original, 0x35, sizeof original);
    memset(replacement, 0x71, sizeof replacement);
    for (int fault=0; fault<3; fault++) {
        fail_read=-1; reads=0; memset(flash, 255, sizeof flash);
        if (st_save(OBJ_PROJECT0, original, sizeof original)) return 2;
        reads=0; erases=0; fail_read=fault;
        int rc=st_save(OBJ_PROJECT0, replacement, sizeof replacement);
        fail_read=-1;
        int n=st_load(OBJ_PROJECT0, result, sizeof result);
        int retained=n==sizeof original && !memcmp(result, original, sizeof original);
        printf("read %d: save rc=%d, erases=%d, original retained=%d\n", fault, rc, erases, retained);
        if (rc==0 || erases || !retained) return 1;
        if (st_save(OBJ_PROJECT0, replacement, sizeof replacement)) return 3;
        if (st_load(OBJ_PROJECT0, result, sizeof result)!=sizeof replacement || memcmp(result,replacement,sizeof result)) return 4;
    }
    return 0;
}
