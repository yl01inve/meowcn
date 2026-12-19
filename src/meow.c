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

static int fmt_dec(char *b, int v)
{
    int n = 0;
    if (v >= 100) b[n++] = (char)('0' + v / 100 % 10);
    if (v >= 10)  b[n++] = (char)('0' + v / 10 % 10);
    b[n++] = (char)('0' + v % 10);
    return n;
}

/* 候選字超過一頁時顯示 [頁/總頁] */
static void draw_page_ind(int page, int total)
{
    char b[16];
    int n = 0;
    if (total <= IME_PAGE)
        return;
    b[n++] = '[';
    n += fmt_dec(b + n, page + 1);
    b[n++] = '/';
    n += fmt_dec(b + n, (total + IME_PAGE - 1) / IME_PAGE);
    b[n++] = ']';
    b[n] = 0;
    scr_str(ROW_CAND, 62, b);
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
        draw_page_ind(im->page, im->ntotal);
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
    cur_row = 1;
    cur_col = 0;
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
    /* 貓 = ㄇㄠ (一聲): a l space(標一聲) space(選字) */
    k(im, 'a', 0, 0, 0, 0);
    k(im, 'l', 0, 0, 0, 0);
    k(im, ' ', 0x39, 0, 0, 0);
    k(im, ' ', 0x39, 0, 0, 0);
    /* 中 = ㄓㄨㄥ (一聲): 5 j / space space */
    k(im, '5', 0, 0, 0, 0);
    k(im, 'j', 0, 0, 0, 0);
    k(im, '/', 0, 0, 0, 0);
    k(im, ' ', 0x39, 0, 0, 0);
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
    /* 候選字翻頁示範: ㄧˋ 有 132 個同音字，翻到第 2 頁 (畫面顯示 [2/15]) */
    k(im, 0x20, 0x39, 1, 0, 0);         /* Ctrl+Space -> 中文 */
    k(im, 'u', 0, 0, 0, 0);
    k(im, '4', 0, 0, 0, 0);
    k(im, '=', 0, 0, 0, 0);
    meow_log("candidate paging demo (page 2)\n");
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
    int test = 0, demo = 0, dump = 0, file = 0, i;
    char *fin = 0, *fout = 0;
    int rc;

    for (i = 1; i < argc; i++)
        if (argv[i][0] == '-' || argv[i][0] == '/') {
            int c = argv[i][1];
            if (c == 't' || c == 'T') test = 1;
            if (c == 'd' || c == 'D') dump = 1;
            if (c == 'a' || c == 'A') demo = 1;
            if (c == 'f' || c == 'F') {
                file = 1;
                if (i + 1 < argc) fin = argv[++i];
                if (i + 1 < argc) fout = argv[++i];
            }
        }

    /* 外部工具：要求常駐 dump 畫面並離開 */
    if (dump) {
        tsr_multiplex(1);
        printf("MEOW: dump requested.\n");
        return 0;
    }

    /* 檔案驅動模式: 讀取按鍵腳本，經由真正的 ime_key 產生 Big5 位元組。
     * 不開視訊，適合大量/決定性測試 (例如整篇洛神賦)。          */
    if (file) {
        int infd, outfd;
        unsigned char kb;
        unsigned long nkeys = 0, nchars = 0;
        if (!fin || !fout) {
            printf("usage: MEOW /F KEYS.BIN OUT.BIN\n");
            return 1;
        }
        rc = ime_load("ZHUYIN.TBL");
        if (rc != 0) {
            printf("MEOW: cannot open ZHUYIN.TBL (rc=%d)\n", rc);
            return 1;
        }
        ime_init(&im);
        im.mode = IME_ZH;            /* 檔案驅動: 直接以中文模式解讀大千鍵 */
        infd = open(fin, O_RDONLY | O_BINARY);
        if (infd < 0) {
            printf("MEOW: cannot open %s\n", fin);
            return 1;
        }
        outfd = open(fout, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0);
        if (outfd < 0) {
            close(infd);
            printf("MEOW: cannot create %s\n", fout);
            return 1;
        }
        for (;;) {
            unsigned short r;
            if (read(infd, &kb, 1) != 1)
                break;
            nkeys++;
            r = ime_key(&im, kb, 0, 0, 0);
            if (r != IME_UNHANDLED && r != 0) {
                unsigned char ob[2];
                if (r < 0x80) {
                    ob[0] = (unsigned char)r;
                    write(outfd, ob, 1);
                } else {
                    ob[0] = (unsigned char)(r >> 8);
                    ob[1] = (unsigned char)(r & 0xFF);
                    write(outfd, ob, 2);
                }
                nchars++;
            }
        }
        close(infd);
        close(outfd);
        printf("MEOW /F: keys=%lu committed=%lu\n", nkeys, nchars);
        return 0;
    }

    if (test) {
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
        printf("Meow CN self-test\n");
        screen_init(&im);
        selftest(&im);
        video_done();
        font_close();
        meow_log("done\n");
        if (logfd >= 0) close(logfd);
        return 0;
    }

    /* 預設：以常駐中文系統方式安裝 (回到真正的 DOS 提示字元) */
    return tsr_install(demo);
}
