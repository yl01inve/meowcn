/* 小貓中文系統 (Meow CN) - 主程式 / ET3 風格中文環境
 * GPL-3.0-or-later
 */
#include "meow.h"
#include <i86.h>
#include <stdio.h>
#include <string.h>
#include <stdarg.h>
#include <io.h>
#include <fcntl.h>

static int logfd = -1;

void meow_log(const char *s)
{
    if (logfd >= 0)
        write(logfd, s, strlen(s));
}

void meow_logf(const char *fmt, ...)
{
    char buf[256];
    va_list ap;
    int n;
    if (logfd < 0)
        return;
    va_start(ap, fmt);
    n = vsprintf(buf, fmt, ap);
    va_end(ap);
    if (n > 0 && n < (int)sizeof buf)
        write(logfd, buf, n);
}

static unsigned get_psp(void)
{
    union REGS r;
    r.h.ah = 0x62;
    int86(0x21, &r, &r);
    return r.x.bx;
}

/* 走訪 MCB 鏈，累加空閒區段 (擁有者=0) */
static unsigned largest_free_kb(void)
{
    unsigned seg = get_psp() - 1;
    unsigned total = 0;
    int guard = 0;
    while (guard++ < 4096) {
        unsigned char far *mcb = (unsigned char far *)MK_FP(seg, 0);
        unsigned char type = mcb[0];
        unsigned owner = (unsigned)mcb[1] | ((unsigned)mcb[2] << 8);
        unsigned size = (unsigned)mcb[3] | ((unsigned)mcb[4] << 8);
        if (owner == 0)
            total += size;
        if (type == 'Z')
            break;
        seg += size + 1;
    }
    return (unsigned)((unsigned long)total / 64);   /* paras*16/1024 */
}

/* 取得本程式配置區段大小 (paragraphs) */
static unsigned my_block_paras(void)
{
    unsigned char far *mcb = (unsigned char far *)MK_FP(get_psp() - 1, 0);
    return (unsigned)(mcb[3] | (mcb[4] << 8));
}

/* ---- 螢幕繪製 ---------------------------------------------------------- */
static void draw_status(ime_t *im)
{
    unsigned short cells[10];
    int n, k, col = 60;
    scr_clr_row(ROW_STATUS);
    scr_str(ROW_STATUS, 0, LBL_MEOW);
    scr_str(ROW_STATUS, 10, im->mode == IME_ZH ? LBL_ZH : LBL_EN);
    scr_str(ROW_STATUS, 16, im->full ? LBL_FULL : LBL_HALF);
    scr_str(ROW_STATUS, 22, LBL_TOGGLE);
    scr_str(ROW_STATUS, 42, LBL_QUIT);
    n = ime_preedit_cells(im, cells);
    for (k = 0; k < n; k++)
        scr_putc_at(ROW_STATUS, col, cells[k], &col);
}

static void draw_cands(ime_t *im)
{
    int col, k;
    scr_clr_row(ROW_CAND);
    if (im->mode == IME_ZH && im->ncand > 0) {
        scr_str(ROW_CAND, 0, LBL_SELWORD);
        col = 7;
        for (k = 0; k < im->ncand; k++) {
            char nb[4];
            nb[0] = (char)('1' + k);
            nb[1] = ':';
            nb[2] = 0;
            scr_str(ROW_CAND, col, nb);
            col += 2;
            scr_putc_at(ROW_CAND, col, im->cand[k], &col);
            col++;
        }
    } else {
        scr_str(ROW_CAND, 0, LBL_ENTRY);
    }
}

static void draw_all(ime_t *im)
{
    draw_status(im);
    draw_cands(im);
}

static void screen_init(ime_t *im)
{
    video_init();
    video_clear(1);
    scr_clear();
    scr_str(0, 0, LBL_BANNER);
    scr_str(TEXT_TOP, 0, LBL_PROMPT);
    cur_row = TEXT_TOP;
    cur_col = 6;                        /* 跳過 "小貓> " */
    draw_all(im);
}

/* ---- 按鍵處理 ---------------------------------------------------------- */
static int feed(ime_t *im, int a, int s, int ctrl, int alt, int shift)
{
    unsigned short r;
    if (alt && s == 0x2D) {             /* Alt+X 離開 */
        meow_log("KEY exit(alt+x)\n");
        return 1;
    }
    if (shift && a == 0x20) {           /* Shift+Space 全形 */
        im->full = !im->full;
        ime_reset(im);
        meow_logf("KEY full=%d\n", im->full);
        draw_all(im);
        return 0;
    }
    if (a == 0x1B) {                    /* Esc: 清除輸入區 (可見的清除) */
        int rr;
        ime_reset(im);
        for (rr = TEXT_TOP; rr <= TEXT_BOT; rr++)
            scr_clr_row(rr);
        cur_row = TEXT_TOP;
        cur_col = 6;
        meow_log("KEY esc clear\n");
        draw_all(im);
        return 0;
    }
    r = ime_key(im, a, s, ctrl, alt);
    if (r == IME_UNHANDLED) {
        switch (a) {
        case 0x0D: meow_log("KEY enter\n"); scr_newline(); break;
        case 0x08: meow_log("KEY backspace\n"); scr_backspace(); break;
        case 0x09: { int k2; meow_log("KEY tab\n"); for (k2 = 0; k2 < 4; k2++) scr_putc(' '); } break;
        default: break;
        }
    } else if (r != 0) {
        scr_putc(r);
        if (r < 0x80 || IS_FULLASCII(r))
            meow_logf("KEY commit ascii '%c'\n", r & 0x7F);
        else
            meow_logf("KEY commit big5=%04X\n", r);
    }
    draw_all(im);
    return 0;
}

static int read_key(int *pa, int *ps, int *pc, int *pal, int *psh)
{
    union REGS r;
    unsigned char fl;
    r.h.ah = 0x10;
    int86(0x16, &r, &r);
    *ps = r.h.ah;
    *pa = (unsigned char)r.h.al;
    fl = *(unsigned char far *)MK_FP(0x40, 0x17);
    *pc = (fl & 0x04) ? 1 : 0;
    *pal = (fl & 0x08) ? 1 : 0;
    *psh = (fl & 0x03) ? 1 : 0;
    return 0;
}

/* 便捷輸入 (供自動測試用) */
static void k(ime_t *im, int a, int s, int ctrl, int alt, int shift)
{
    feed(im, a, s, ctrl, alt, shift);
}

static void selftest(ime_t *im)
{
    meow_log("=== SELFTEST START ===\n");
    k(im, 'M', 0, 0, 0, 0);
    k(im, 'e', 0, 0, 0, 0);
    k(im, 'o', 0, 0, 0, 0);
    k(im, 'w', 0, 0, 0, 0);
    meow_log("-- type Chinese: --\n");
    k(im, 0x20, 0x39, 1, 0, 0);         /* Ctrl+Space -> 中文 */
    /* 小 = ㄒㄧㄠˇ : v u l 3 */
    k(im, 'v', 0, 0, 0, 0);
    k(im, 'u', 0, 0, 0, 0);
    k(im, 'l', 0, 0, 0, 0);
    k(im, '3', 0, 0, 0, 0);
    k(im, ' ', 0x39, 0, 0, 0);
    /* 貓 = ㄇㄠ˙? no ㄇㄠ (1): a l space */
    k(im, 'a', 0, 0, 0, 0);
    k(im, 'l', 0, 0, 0, 0);
    k(im, ' ', 0x39, 0, 0, 0);
    /* 中 = ㄓㄨㄥ : 5 j / space */
    k(im, '5', 0, 0, 0, 0);
    k(im, 'j', 0, 0, 0, 0);
    k(im, '/', 0, 0, 0, 0);
    k(im, ' ', 0x39, 0, 0, 0);
    /* 文 = ㄨㄣˊ : j p 6 space */
    k(im, 'j', 0, 0, 0, 0);
    k(im, 'p', 0, 0, 0, 0);
    k(im, '6', 0, 0, 0, 0);
    k(im, ' ', 0x39, 0, 0, 0);
    /* 英數 OK */
    k(im, 0x20, 0x39, 1, 0, 0);         /* back to EN */
    k(im, ' ', 0, 0, 0, 0);
    k(im, 'O', 0, 0, 0, 0);
    k(im, 'K', 0, 0, 0, 0);
    k(im, 0x0D, 0, 0, 0, 0);
    meow_log("render...\n");
    scr_render();
    meow_log("render done\n");
    scr_dump_txt("DEMO.TXT");
    meow_log("grid done\n");
    video_snapshot_ppm("DEMO.PPM");
    meow_log("ppm done\n");
    meow_log("=== SELFTEST END ===\n");
}

/* ---- 主程式 ------------------------------------------------------------ */
int main(int argc, char **argv)
{
    ime_t im;
    int test = 0, go = 0, i;
    int rc;

    for (i = 1; i < argc; i++)
        if (argv[i][0] == '-' || argv[i][0] == '/') {
            int c = argv[i][1];
            if (c == 't' || c == 'T') test = 1;
            if (c == 'g' || c == 'G') go = 1;
        }

    logfd = open("MEOWLOG.TXT", O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0);

    rc = font_open("MEOW.FNT", "ASCII.FNT", "SYM.FNT");
    if (rc != 0) {
        meow_logf("font_open failed rc=%d\n", rc);
        printf("MEOW: cannot open font files (rc=%d)\n", rc);
        if (logfd >= 0) close(logfd);
        return 1;
    }
    rc = ime_load("ZHUYIN.TBL");
    if (rc != 0) {
        meow_logf("ime_load failed rc=%d\n", rc);
        printf("MEOW: cannot open ZHUYIN.TBL (rc=%d)\n", rc);
        if (logfd >= 0) close(logfd);
        return 1;
    }

    ime_init(&im);

    meow_logf("Meow CN start. freeCnvKB=%u blockParas=%u\n",
              largest_free_kb(), my_block_paras());

    if (test) {
        printf("Meow CN self-test\n");
        screen_init(&im);
        selftest(&im);
        video_done();
        font_close();
        meow_log("done\n");
        if (logfd >= 0) close(logfd);
        return 0;
    }

    printf("\n  ============================================\n");
    printf("   Meow CN  -  kitten Chinese DOS system\n");
    printf("   ET3-like Chinese environment  (GPL-3.0)\n");
    printf("  ============================================\n\n");
    printf("   conventional memory free : %u KB\n", largest_free_kb());
    printf("   resident block           : %lu bytes\n", (unsigned long)my_block_paras() * 16);
    printf("\n   Ctrl+Space = Chinese/English   Shift+Space = half/full\n");
    printf("   Alt+X = quit\n\n");
    if (!go) {
        union REGS r;
        printf("   Press any key to enter the graphic Chinese screen...\n");
        r.h.ah = 0x00;
        int86(0x16, &r, &r);
    }

    screen_init(&im);
    for (;;) {
        int a, s, c, al, sh;
        scr_render();
        read_key(&a, &s, &c, &al, &sh);
        if (feed(&im, a, s, c, al, sh))
            break;
    }
    scr_render();
    video_snapshot_ppm("MEOW.PPM");
    scr_dump_txt("MEOW.TXT");
    video_done();
    font_close();
    printf("\n   Meow CN quit. conventional memory free : %u KB\n",
           largest_free_kb());
    if (logfd >= 0) close(logfd);
    return 0;
}
