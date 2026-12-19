/* 小貓中文系統 - 注音輸入法 (大千鍵盤配置) + 選字
 * GPL-3.0-or-later
 */
#include "meow.h"
#include "dachen.h"
#include <io.h>
#include <fcntl.h>
#include <string.h>
#include <i86.h>
#include <dos.h>

/* 完整候選字表約 34 KB；置於獨立的 far 段 (而非 DGROUP)，
 * 以免近資料段超過 64 KB，也讓常駐佔用可精確控制。 */
static unsigned char __far *zytab;
static unsigned short zycount;
static unsigned zy_paras;            /* ime_load 配置的 paragraphs */

unsigned ime_tbl_paras(void)
{
    return zy_paras;
}

int ime_load(const char *path)
{
    int fd = open(path, O_RDONLY | O_BINARY);
    unsigned char hdr[6];
    unsigned seg = 0, paras;
    long fsize, off, remaining;
    static unsigned char tmp[2048];
    if (fd < 0) return -1;
    if (read(fd, hdr, 6) != 6) { close(fd); return -2; }
    if (hdr[0] != 'Z' || hdr[1] != 'Y' || hdr[2] != 'T' || hdr[3] != 'B') {
        close(fd);
        return -2;
    }
    fsize = lseek(fd, 0L, SEEK_END);
    if (fsize < 6) { close(fd); return -2; }
    paras = (unsigned)((fsize + 15L) / 16L);
    if (_dos_allocmem(paras, &seg) != 0) { close(fd); return -3; }
    zy_paras = paras;
    zytab = (unsigned char __far *)MK_FP(seg, 0);
    lseek(fd, 0L, SEEK_SET);
    off = 0;
    remaining = fsize;
    while (remaining > 0) {
        int chunk = (remaining > (long)sizeof tmp) ? (int)sizeof tmp
                                                   : (int)remaining;
        int got = read(fd, tmp, chunk);
        int i;
        unsigned char __far *d;
        if (got <= 0) break;
        d = (unsigned char __far *)MK_FP(seg + (unsigned)(off >> 4),
                                          (unsigned)(off & 0xF));
        for (i = 0; i < got; i++) d[i] = tmp[i];
        off += got;
        remaining -= got;
    }
    close(fd);
    zycount = (unsigned short)(hdr[4] | (hdr[5] << 8));
    return 0;
}

void ime_init(ime_t *im)
{
    memset(im, 0, sizeof *im);
    im->mode = IME_EN;
    im->full = 0;
}

void ime_reset(ime_t *im)
{
    im->npre = 0;
    im->tone = 0;
    im->punct = 0;
    im->ncand = 0;
    im->ntotal = 0;
    im->page = 0;
}

/* 收集所有符合的候選字，只把「目前頁」放進 im->cand，
 * 並記錄總數 im->ntotal 供翻頁顯示。
 * 每頁 IME_PAGE (9) 個；完整候選不再截斷。 */
static void update_cands(ime_t *im)
{
    /* 檔頭為 "ZYTB" + 4-byte little-endian 讀音數 = 8 bytes */
    unsigned char __far *p = zytab + 8;
    unsigned short i;
    int idx = 0, nc = 0;
    int skip = im->page * IME_PAGE;
    im->ncand = 0;
    for (i = 0; i < zycount; i++) {
        unsigned char __far *s = p;         /* 記錄起點 */
        unsigned char nsym = s[0];
        unsigned char tone = s[4];
        unsigned char ncand = s[5];
        unsigned char __far *cands = s + 6;
        int ok = 1, k;
        p = cands + ncand * 2;
        if (nsym != (unsigned char)im->npre)
            continue;
        for (k = 0; k < im->npre; k++)
            if (s[1 + k] != (unsigned char)im->pre[k]) { ok = 0; break; }
        if (!ok) continue;
        if (im->tone && tone != (unsigned char)im->tone)
            continue;
        for (k = 0; k < ncand; k++) {
            if (idx >= skip && nc < IME_PAGE)
                im->cand[nc++] = (unsigned short)
                    (cands[k * 2] | (cands[k * 2 + 1] << 8));
            idx++;
        }
    }
    im->ntotal = idx;
    im->ncand = nc;
}

/* 翻頁；若新頁沒有候選則退回原頁。 */
static void page_move(ime_t *im, int dir)
{
    int old = im->page;
    int np = old + dir;
    if (np < 0)
        return;
    im->page = np;
    update_cands(im);
    if (im->ncand == 0) {
        im->page = old;
        update_cands(im);
    }
}

int ime_preedit_cells(ime_t *im, unsigned short *out)
{
    int n = 0, i;
    for (i = 0; i < im->npre; i++)
        out[n++] = C_SYM(im->pre[i]);
    if (im->tone)
        out[n++] = C_TONE(im->tone);
    return n;
}

/* 全形標點：先按 ` (標點前導鍵) 再按下列鍵。回傳 Big5 儲存格碼，
 * 0 = 非標點鍵。對應表與 demo/test/mulan_keys.py 的 PUNCT 完全一致。
 *   , ，   . 。   ; ；   : ：   ? ？   ! ！   / 、
 *   [ 「   ] 」   ( （   ) ）   < 《   > 》
 *   { 〈   } 〉   ^ …   _ —                                     */
static unsigned short punct_lookup(int ascii)
{
    switch (ascii) {
    case ',': return 0xA141;   /* ， */
    case '.': return 0xA143;   /* 。 */
    case ';': return 0xA146;   /* ； */
    case ':': return 0xA147;   /* ： */
    case '?': return 0xA148;   /* ？ */
    case '!': return 0xA149;   /* ！ */
    case '/': return 0xA142;   /* 、 */
    case '[': return 0xA175;   /* 「 */
    case ']': return 0xA176;   /* 」 */
    case '(': return 0xA15D;   /* （ */
    case ')': return 0xA15E;   /* ） */
    case '<': return 0xA16D;   /* 《 */
    case '>': return 0xA16E;   /* 》 */
    case '{': return 0xA171;   /* 〈 */
    case '}': return 0xA172;   /* 〉 */
    case '^': return 0xA14B;   /* … */
    case '_': return 0xA158;   /* — */
    default:  return 0;
    }
}

unsigned short ime_key(ime_t *im, int ascii, int scan, int ctrl, int alt)
{
    int v;
    (void)scan;
    if (alt)
        return IME_UNHANDLED;
    if (ctrl && (ascii == 0x20 || ascii == 0)) {
        im->mode = (im->mode == IME_ZH) ? IME_EN : IME_ZH;
        ime_reset(im);
        return 0;
    }
    if (im->mode == IME_EN) {
        if (ascii >= 0x20 && ascii < 0x7F)
            return im->full ? (int)(C_FULL_BASE | (ascii & 0x7F)) : ascii;
        return IME_UNHANDLED;
    }
    /* 中文 */
    if (ascii == '`') {                     /* 標點前導鍵: 切換全形標點 */
        im->punct = !im->punct;
        return 0;
    }
    if (im->punct) {
        unsigned short pc = punct_lookup(ascii);
        im->punct = 0;
        if (pc) {
            ime_reset(im);                  /* 丟棄任何 preedit 後送出標點 */
            return pc;
        }
        /* 非標點鍵: 取消前導後照常處理 */
    }
    if (ascii == 8) {                       /* Backspace: 刪除 preedit */
        if (im->npre > 0) im->npre--;
        else if (im->tone) im->tone = 0;
        im->page = 0;
        update_cands(im);
        return 0;
    }
    if (ascii == 0x1B) {                    /* Esc: 清除 */
        ime_reset(im);
        return 0;
    }
    if (ascii == 0x20) {                    /* 空白 */
        if (im->ncand > 0) {
            unsigned short c;
            if (im->tone == 0) {
                /* 標準注音: 空白鍵 = 一聲；標記後才能用數字選字/翻頁 */
                im->tone = 1;
                im->page = 0;
                update_cands(im);
                if (im->ncand > 0)
                    return 0;
                im->tone = 0;
                update_cands(im);
            }
            c = im->cand[0];
            ime_reset(im);
            return c;
        }
        ime_reset(im);
        return 0x20;
    }
    if (ascii == 0x0D) {                    /* Enter */
        if (im->ncand > 0) {
            unsigned short c = im->cand[0];
            ime_reset(im);
            return c;
        }
        return IME_UNHANDLED;
    }
    /* 翻頁: 已標聲調且候選字超過一頁時，'=' 下一頁、'-' 上一頁 */
    if (im->ncand > 0 && im->tone != 0 && ascii == '=') {
        page_move(im, 1);
        return 0;
    }
    if (im->ncand > 0 && im->tone != 0 && ascii == '-') {
        page_move(im, -1);
        return 0;
    }
    /* 已輸入聲調且有候選字時，數字鍵選字 (否則數字仍為注音鍵) */
    if (im->ncand > 0 && im->tone != 0 && ascii >= '1' && ascii <= '9') {
        int n = ascii - '1';
        if (n < im->ncand) {
            unsigned short c = im->cand[n];
            ime_reset(im);
            return c;
        }
        return 0;
    }
    v = (ascii >= 0 && ascii < 128) ? dachen_map[ascii] : 0;
    if (v == 0)
        return IME_UNHANDLED;
    if (v >= 101 && v <= 105) {             /* 聲調 */
        im->tone = v - 100;
        im->page = 0;
        update_cands(im);
        return 0;
    }
    if (v >= 1 && v <= 37) {                /* 注音符號 */
        if (im->npre >= 4) im->npre = 0;
        im->pre[im->npre++] = (unsigned char)v;
        im->page = 0;
        update_cands(im);
        return 0;
    }
    return IME_UNHANDLED;
}
