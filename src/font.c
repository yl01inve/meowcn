/* 小貓中文系統 - 字型 (外部字型檔 + 常駐快取)
 * ASCII / 注音 全載入；Big5 中文採 LRU 快取，外部檔案讀取，
 * 使常駐程式只佔用極小傳統記憶體。
 * GPL-3.0-or-later
 */
#include "meow.h"
#include <io.h>
#include <fcntl.h>
#include <string.h>
#include <i86.h>
#include <dos.h>
#include <stdio.h>

#define CACHE_N 192

typedef struct {
    unsigned short code;
    unsigned short used;
    unsigned long  stamp;
    unsigned char  data[CJK_GLYPH_BYTES];
} centry_t;

static unsigned char ascii[ASCII_GLYPH_COUNT * ASCII_GLYPH_BYTES];
static unsigned char sym[SYM_GLYPH_COUNT * SYM_GLYPH_BYTES];
static centry_t cache[CACHE_N];
static int cjk_fd = -1;
static unsigned long stamp;
static unsigned long n_cjk_reads, n_hit, n_miss;

/* 常駐預載 (避免 TSR 跨行程檔案 handle 問題) */
#define BIG5_LEVEL1_LEAD_MAX 0xC6
static unsigned cjk_seg;
static long cjk_pre_bytes;
static int cjk_preloaded;

static int low_index(int lo)
{
    if (lo >= 0x40 && lo <= 0x7E)
        return lo - 0x40;
    if (lo >= 0xA1 && lo <= 0xFE)
        return lo - 0xA1 + 63;
    return -1;
}

int font_open(const char *cjk, const char *asciif, const char *symf)
{
    int fd;
    fd = open(asciif, O_RDONLY | O_BINARY);
    if (fd < 0) return -1;
    if (read(fd, ascii, sizeof ascii) != (int)sizeof ascii) { close(fd); return -2; }
    close(fd);

    fd = open(symf, O_RDONLY | O_BINARY);
    if (fd < 0) return -3;
    if (read(fd, sym, sizeof sym) != (int)sizeof sym) { close(fd); return -4; }
    close(fd);

    cjk_fd = open(cjk, O_RDONLY | O_BINARY);
    if (cjk_fd < 0) return -5;
    {
        int i;
        for (i = 0; i < CACHE_N; i++) { cache[i].used = 0; cache[i].code = 0; }
    }
    return 0;
}

void font_close(void)
{
    if (cjk_fd >= 0) { close(cjk_fd); cjk_fd = -1; }
}

/* 將 Big5 字型預載到傳統記憶體 (level-1)。成功回傳 0。 */
int font_preload(long maxbytes)
{
    unsigned paras, seg = 0;
    long off = 0;
    long remaining;
    static unsigned char tmp[4096];
    long total = (long)BIG5_GLYPH_COUNT * CJK_GLYPH_BYTES;
    if (cjk_fd < 0)
        return -1;
    if (maxbytes <= 0 || maxbytes > total)
        maxbytes = total;
    paras = (unsigned)((maxbytes + 15L) / 16L);
    { unsigned __r = _dos_allocmem(paras, &seg);
      printf("PRELOAD: maxbytes=%ld paras=%u rc=%u seg=%u\n", maxbytes, paras, __r, seg);
      if (__r != 0) return -2; }
    lseek(cjk_fd, 0L, SEEK_SET);
    remaining = maxbytes;
    while (remaining > 0) {
        int n = (remaining > (long)sizeof tmp) ? (int)sizeof tmp : (int)remaining;
        int got = read(cjk_fd, tmp, n);
        int i;
        unsigned char __far *d;
        if (got <= 0)
            break;
        d = (unsigned char __far *)MK_FP(seg + (unsigned)(off >> 4), (unsigned)(off & 0xF));
        for (i = 0; i < got; i++)
            d[i] = tmp[i];
        off += got;
        remaining -= got;
    }
    printf("PRELOAD: copied %ld bytes\n", off);
    cjk_seg = seg;
    cjk_pre_bytes = maxbytes - remaining;
    cjk_preloaded = 1;
    return 0;
}

static centry_t *cache_get(unsigned short code)
{
    int i, victim = 0;
    unsigned long oldest = 0xFFFFFFFFUL;
    for (i = 0; i < CACHE_N; i++) {
        if (cache[i].used && cache[i].code == code) {
            cache[i].stamp = ++stamp;
            n_hit++;
            return &cache[i];
        }
        if (!cache[i].used) { victim = i; oldest = 0; }
        else if (oldest == 0xFFFFFFFFUL || cache[i].stamp < oldest) {
            /* 找最舊 */
        }
    }
    /* 找 LRU victim */
    {
        unsigned long v = 0xFFFFFFFFUL;
        for (i = 0; i < CACHE_N; i++) {
            if (!cache[i].used) { victim = i; break; }
            if (cache[i].stamp < v) { v = cache[i].stamp; victim = i; }
        }
    }
    n_miss++;
    cache[victim].code = code;
    cache[victim].used = 1;
    cache[victim].stamp = ++stamp;
    {
        long idx = (long)((code >> 8) - BIG5_LEAD_MIN) * BIG5_LOW_COUNT
                 + low_index(code & 0xFF);
        if (idx < 0 || idx >= (long)BIG5_GLYPH_COUNT) {
            memset(cache[victim].data, 0, CJK_GLYPH_BYTES);
        } else {
            lseek(cjk_fd, idx * CJK_GLYPH_BYTES, SEEK_SET);
            if (read(cjk_fd, cache[victim].data, CJK_GLYPH_BYTES)
                    != CJK_GLYPH_BYTES)
                memset(cache[victim].data, 0, CJK_GLYPH_BYTES);
            n_cjk_reads++;
        }
    }
    return &cache[victim];
}

int font_glyph(unsigned short code, unsigned char *out32)
{
    if (code < 0x80 || IS_FULLASCII(code)) {
        int c = code & 0x7F;
        memcpy(out32, ascii + c * ASCII_GLYPH_BYTES, ASCII_GLYPH_BYTES);
        return 1;
    }
    if (IS_SYM(code)) {
        int n = (code & 0xFF) - 1;      /* 0..36 */
        memcpy(out32, sym + n * SYM_GLYPH_BYTES, SYM_GLYPH_BYTES);
        return 2;
    }
    if (IS_TONE(code)) {
        int n = SYM_BOPOMOFO_COUNT + ((code & 0xFF) - 1);  /* 37..41 */
        memcpy(out32, sym + n * SYM_GLYPH_BYTES, SYM_GLYPH_BYTES);
        return 2;
    }
    if (cjk_preloaded) {
        long idx = (long)((code >> 8) - BIG5_LEAD_MIN) * BIG5_LOW_COUNT
                 + low_index(code & 0xFF);
        long off = idx * CJK_GLYPH_BYTES;
        if (idx >= 0 && off + CJK_GLYPH_BYTES <= cjk_pre_bytes) {
            unsigned char __far *p = (unsigned char __far *)
                MK_FP(cjk_seg + (unsigned)(off >> 4), off & 0xF);
            memcpy(out32, p, CJK_GLYPH_BYTES);
        } else {
            memset(out32, 0, CJK_GLYPH_BYTES);
        }
        return 2;
    }
    {
        centry_t *e = cache_get(code);
        memcpy(out32, e->data, CJK_GLYPH_BYTES);
        return 2;
    }
}

void font_stats(unsigned long *cjk_reads, unsigned long *cache_hits,
                unsigned long *cache_miss)
{
    if (cjk_reads) *cjk_reads = n_cjk_reads;
    if (cache_hits) *cache_hits = n_hit;
    if (cache_miss) *cache_miss = n_miss;
}
