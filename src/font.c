/* 小貓中文系統 - 字型 (外部字型檔 + 常駐快取)
 * ASCII / 注音 全載入；Big5 中文採 LRU 快取，外部檔案讀取，
 * 使常駐程式只佔用極小傳統記憶體。
 * GPL-3.0-or-later
 */
#include "meow.h"
#include <io.h>
#include <fcntl.h>
#include <string.h>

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
