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

/* 字型存放位置: 0=none/cache, 1=conventional, 2=XMS */
static int font_mode;
static unsigned long font_bytes;     /* 已載入的字型 bytes */
static unsigned font_paras;          /* conventional 版所佔 paragraphs */

/* ---- XMS (HIMEM) 字型搬移 ------------------------------------------------
 * XMS 驅動入口為 far pointer、以暫存器介面呼叫，故用 #pragma aux 產生。
 * 下面的 static 變數以 DS=DGROUP 存取；OpenWatcom -zu 會在 #pragma aux
 * 呼叫後重新載入 DS，而 __interrupt 進入時 DS 即為 DGROUP，故安全。
 */
static void (__far *xms_entry)(void);
static unsigned xms_dseg;            /* DGROUP 段 (安裝時捕捉) */
static unsigned xms_emb;             /* 字型 EMB handle */
static unsigned xms_free_kb;         /* AH=08h 回報的總可用 KB */
static unsigned xms_alloc_h;         /* AH=09h 配置到的 handle */
static int      xms_ready;           /* 已取得 XMS 入口 */

typedef struct {
    unsigned long len;               /* 0Bh 搬移結構 (16 bytes) */
    unsigned      sh;
    unsigned long so;
    unsigned      dh;
    unsigned long doff;
} xms_mov_t;
static xms_mov_t xms_mv;
static unsigned char xms_chunk[2048];        /* 檔案->EMB 中轉 */
static unsigned char xms_glyph[CJK_GLYPH_BYTES];  /* EMB->glyph 中轉 */

/* 編譯期確認 XMS 0Bh 結構為 16 bytes、無 padding */
typedef char xms_mov_size_check[(sizeof(xms_mov_t) == 16) ? 1 : -1];

static unsigned xms_alloc(unsigned kb);
#pragma aux xms_alloc = \
    "mov ah,0x09" \
    "call dword ptr xms_entry" \
    "mov xms_alloc_h, dx" \
    parm [dx] value [ax] modify [ax bx dx];

static unsigned xms_free(unsigned h);
#pragma aux xms_free = \
    "mov ah,0x0a" \
    "call dword ptr xms_entry" \
    parm [dx] value [ax] modify [ax bx dx];

static void xms_query_free(void);
#pragma aux xms_query_free = \
    "mov ah,0x08" \
    "call dword ptr xms_entry" \
    "mov xms_free_kb, dx" \
    modify [ax bx dx];

static unsigned xms_move(void);
#pragma aux xms_move = \
    "mov ah,0x0b" \
    "mov si, offset xms_mv" \
    "call dword ptr xms_entry" \
    value [ax] modify [ax bx dx si es];

static void xms_capture_ds(void);
#pragma aux xms_capture_ds = "mov xms_dseg, ds" modify exact [];

/* INT 2Fh AX=4300h/4310h 偵測 XMS 驅動；成功回傳 1 並取得 far 入口。 */
int font_xms_init(void)
{
    union REGS r;
    struct SREGS sr;
    if (xms_ready)
        return 1;
    xms_capture_ds();                /* 在裝中斷向量前，DS==DGROUP */
    r.x.ax = 0x4300;
    int86(0x2F, &r, &r);
    if (r.h.al != 0x80)
        return 0;
    segread(&sr);
    r.x.ax = 0x4310;
    int86x(0x2F, &r, &r, &sr);
    xms_entry = (void (__far *)(void)) MK_FP(sr.es, r.x.bx);
    xms_ready = (xms_entry != 0);
    return xms_ready;
}

/* AH=08h: 總可用 XMS KB (無 XMS 時 0) */
unsigned font_xms_free_kb(void)
{
    if (!xms_ready)
        return 0;
    xms_query_free();
    return xms_free_kb;
}

/* 將檔案的 maxbytes 讀入 EMB；成功回傳 0。 */
static int font_xms_load(long maxbytes)
{
    unsigned kb = (unsigned)((maxbytes + 1023L) / 1024L);
    unsigned h;
    long remaining = maxbytes;
    unsigned long off = 0;
    unsigned long phys;

    if (xms_alloc(kb) != 1)
        return -1;
    h = xms_alloc_h;
    lseek(cjk_fd, 0L, SEEK_SET);
    while (remaining > 0) {
        int n = (remaining > (long)sizeof xms_chunk) ? (int)sizeof xms_chunk
                                                     : (int)remaining;
        int got = read(cjk_fd, xms_chunk, n);
        if (got <= 0)
            break;
        phys = (unsigned long)xms_dseg * 16UL + (unsigned)xms_chunk;
        xms_mv.len  = (unsigned long)got;
        xms_mv.sh   = 0;             /* 0 = conventional */
        xms_mv.so   = phys;
        xms_mv.dh   = h;
        xms_mv.doff = off;           /* EMB 內 offset */
        if (xms_move() != 1) {
            xms_free(h);
            return -2;
        }
        off += (unsigned long)got;
        remaining -= got;
    }
    if (remaining > 0) {
        xms_free(h);
        return -3;
    }
    xms_emb = h;
    return 0;
}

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

/* 將 Big5 字型載入傳統記憶體 (level-1)。成功回傳 0。 */
static int font_conv_load(long maxbytes)
{
    unsigned paras, seg = 0;
    long off = 0;
    long remaining;
    static unsigned char tmp[4096];
    paras = (unsigned)((maxbytes + 15L) / 16L);
    { unsigned __r = _dos_allocmem(paras, &seg);
      printf("PRELOAD: CONV maxbytes=%ld paras=%u rc=%u seg=%u\n",
             maxbytes, paras, __r, seg);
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

/* 將 Big5 字型預載；優先用 XMS (HIMEM)，失敗則退回傳統記憶體。 */
int font_preload(long maxbytes)
{
    long total = (long)BIG5_GLYPH_COUNT * CJK_GLYPH_BYTES;
    int rc;
    if (cjk_fd < 0)
        return -1;
    if (maxbytes <= 0 || maxbytes > total)
        maxbytes = total;
    font_bytes = (unsigned long)maxbytes;

    if (font_xms_init()) {
        if (font_xms_load(maxbytes) == 0) {
            font_mode = 2;
            font_paras = 0;
            cjk_preloaded = 0;
            printf("PRELOAD: XMS handle=%u kb=%u\n", xms_emb,
                   (unsigned)((maxbytes + 1023L) / 1024L));
            return 0;
        }
        printf("PRELOAD: XMS load failed, falling back to CONV\n");
    }

    rc = font_conv_load(maxbytes);
    if (rc == 0) {
        font_mode = 1;
        font_paras = (unsigned)((maxbytes + 15L) / 16L);
    }
    return rc;
}

int font_meminfo(unsigned *mode, unsigned long *bytes,
                 unsigned *xms_handle, unsigned *conv_paras)
{
    if (mode) *mode = (unsigned)font_mode;
    if (bytes) *bytes = font_bytes;
    if (xms_handle) *xms_handle = xms_emb;
    if (conv_paras) *conv_paras = (font_mode == 1) ? font_paras : 0;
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
    if (font_mode == 2) {
        long idx = (long)((code >> 8) - BIG5_LEAD_MIN) * BIG5_LOW_COUNT
                 + low_index(code & 0xFF);
        unsigned long off = (unsigned long)idx * CJK_GLYPH_BYTES;
        if (idx >= 0 && off + CJK_GLYPH_BYTES <= font_bytes) {
            unsigned long phys = (unsigned long)xms_dseg * 16UL
                               + (unsigned)xms_glyph;
            xms_mv.len  = (unsigned long)CJK_GLYPH_BYTES;
            xms_mv.sh   = xms_emb;   /* EMB -> conventional */
            xms_mv.so   = off;
            xms_mv.dh   = 0;
            xms_mv.doff = phys;
            if (xms_move() == 1)
                memcpy(out32, xms_glyph, CJK_GLYPH_BYTES);
            else
                memset(out32, 0, CJK_GLYPH_BYTES);
        } else {
            memset(out32, 0, CJK_GLYPH_BYTES);
        }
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
