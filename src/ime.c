/* 小貓中文系統 - 注音輸入法 (大千鍵盤配置) + 選字
 * GPL-3.0-or-later
 */
#include "meow.h"
#include "dachen.h"
#include <io.h>
#include <fcntl.h>
#include <string.h>

static unsigned char zytab[24576];
static unsigned short zycount;

int ime_load(const char *path)
{
    int fd = open(path, O_RDONLY | O_BINARY);
    int n;
    if (fd < 0) return -1;
    n = read(fd, zytab, sizeof zytab);
    close(fd);
    if (n < 6 || zytab[0] != 'Z' || zytab[1] != 'Y' || zytab[2] != 'T' || zytab[3] != 'B')
        return -2;
    zycount = (unsigned short)(zytab[4] | (zytab[5] << 8));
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
    im->ncand = 0;
}

static void update_cands(ime_t *im)
{
    unsigned char *p = zytab + 6;
    unsigned short i;
    int nc = 0;
    im->ncand = 0;
    for (i = 0; i < zycount; i++) {
        unsigned char *s = p;               /* 記錄起點 */
        unsigned char nsym = s[0];
        unsigned char tone = s[4];
        unsigned char ncand = s[5];
        unsigned char *cands = s + 6;
        int ok = 1, k;
        p = cands + ncand * 2;
        if (nsym != (unsigned char)im->npre)
            continue;
        for (k = 0; k < im->npre; k++)
            if (s[1 + k] != (unsigned char)im->pre[k]) { ok = 0; break; }
        if (!ok) continue;
        if (im->tone && tone != (unsigned char)im->tone)
            continue;
        for (k = 0; k < ncand && nc < 9; k++)
            im->cand[nc++] = (unsigned short)(cands[k * 2] | (cands[k * 2 + 1] << 8));
        if (nc >= 9) break;
    }
    im->ncand = nc;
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
    if (ascii == 8) {                       /* Backspace: 刪除 preedit */
        if (im->npre > 0) im->npre--;
        else if (im->tone) im->tone = 0;
        update_cands(im);
        return 0;
    }
    if (ascii == 0x1B) {                    /* Esc: 清除 */
        ime_reset(im);
        return 0;
    }
    if (ascii == 0x20) {                    /* 空白: 選第一個 / 否則輸出空白 */
        if (im->ncand > 0) {
            unsigned short c = im->cand[0];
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
        update_cands(im);
        return 0;
    }
    if (v >= 1 && v <= 37) {                /* 注音符號 */
        if (im->npre >= 4) im->npre = 0;
        im->pre[im->npre++] = (unsigned char)v;
        update_cands(im);
        return 0;
    }
    return IME_UNHANDLED;
}
