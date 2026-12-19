/* 小貓中文系統 (Meow CN) - 常駐中文系統 (ET3 風格 TSR)
 * GPL-3.0-or-later
 *
 * 常駐後攔截 DOS/BIOS 主控台 I/O：
 *   INT 21h AH=02/06/09/40 -> 攔 DOS 字元輸出 (DOSBox 的 CON 不經 INT10 IVT)
 *   INT 10h                -> 攔 BIOS 文字 API，維持 640x480x16 虛擬主控台
 *   INT 16h                -> 注音輸入法 (輪詢 BDA 鍵盤環，必要時 sti;hlt)
 *   INT 08h                -> 游標/自動示範計時 (不在 IRQ 中寫 VRAM)
 *   INT 2Fh                -> 常駐服務多工 (dump/log)
 *
 * 注意: 本檔必須以 OpenWatcom -zu (假設 SS != DS) 編譯。中斷處理常式
 *       執行於被中斷行程的堆疊，若編譯器以 ss: 存取 DGROUP，會讀寫到
 *       別的行程而遺失常駐狀態。build.sh / Makefile 已加上 -zu。
 */
#include "meow.h"
#include "dachen.h"
#include <i86.h>
#include <dos.h>
#include <io.h>
#include <fcntl.h>
#include <string.h>
#include <stdio.h>
#include <stdarg.h>

/* ---- 常駐全域 ---------------------------------------------------------- */
static void (__interrupt __far *old10)(void);
static void (__interrupt __far *old16)(void);
static void (__interrupt __far *old21)(void);
static void (__interrupt __far *old08)(void);
static void (__interrupt __far *old1c)(void);
static void (__interrupt __far *old28)(void);
static void (__interrupt __far *old2f)(void);

static ime_t im;
static int   installed;          /* 已常駐 */
static int   reentry;            /* 正在自己的 INT21 輸出處理中 */
static int   nested_io;          /* 常駐程式自己做 DOS 檔案 I/O */

/* 已確定輸入的位元組佇列 (Big5/ASCII)，供 INT16h 回給 DOS */
#define OUTQ_N 64
static unsigned char outq[OUTQ_N];
static int outq_head, outq_tail;

/* 記錄檔緩衝 (常駐) */
static unsigned char logbuf[512];
static int loglen;

/* 自動示範 */
static int demo_on;
static unsigned int demoticks;
static int demo_step;
static int dump_no;

/* 游標閃爍 */
static int blink;

/* ---- 鍵盤環 (BDA 0x40:0x1A..0x3E) ------------------------------------- */
#define BDA_FLAGS 0x17
#define BDA_HEAD  0x1A
#define BDA_TAIL  0x1C
#define BDA_BUF   0x1E
#define BDA_END   0x3E
#define BIOS_ROWS 0x84

static int kbd_get(int *scan, int *ascii)
{
    unsigned head = *(unsigned short __far *)MK_FP(0x40, BDA_HEAD);
    unsigned tail = *(unsigned short __far *)MK_FP(0x40, BDA_TAIL);
    unsigned short k;
    if (head == tail)
        return 0;
    k = *(unsigned short __far *)MK_FP(0x40, head);
    head += 2;
    if (head >= BDA_END) head = BDA_BUF;
    *(unsigned short __far *)MK_FP(0x40, BDA_HEAD) = head;
    *scan = (int)(k >> 8);
    *ascii = (int)(k & 0xFF);
    return 1;
}

static void kbd_put(int scan, int ascii)
{
    unsigned head = *(unsigned short __far *)MK_FP(0x40, BDA_HEAD);
    unsigned tail = *(unsigned short __far *)MK_FP(0x40, BDA_TAIL);
    unsigned newtail = tail + 2;
    if (newtail >= BDA_END) newtail = BDA_BUF;
    if (newtail == head)
        return;                             /* full */
    *(unsigned short __far *)MK_FP(0x40, tail) =
        (unsigned short)(((scan & 0xFF) << 8) | (ascii & 0xFF));
    *(unsigned short __far *)MK_FP(0x40, BDA_TAIL) = newtail;
}

static int modifiers(int *ctrl, int *alt, int *shift)
{
    unsigned char f = *(unsigned char __far *)MK_FP(0x40, BDA_FLAGS);
    *ctrl = (f & 0x04) ? 1 : 0;
    *alt = (f & 0x08) ? 1 : 0;
    *shift = (f & 0x03) ? 1 : 0;
    return 0;
}

/* ---- 常駐記錄檔 -------------------------------------------------------- */
void tsr_log_byte(unsigned char b)
{
    if (loglen < (int)sizeof logbuf)
        logbuf[loglen++] = b;
}

static void log_flush(void)
{
    if (loglen > 0) {
        int fd;
        nested_io = 1;
        fd = open("MEOWLOG.TXT", O_WRONLY | O_CREAT | O_APPEND | O_BINARY, 0);
        if (fd >= 0) {
            write(fd, logbuf, loglen);
            close(fd);
        }
        nested_io = 0;
        loglen = 0;
    }
}

/* ---- 安裝期記憶體記錄 (MEMLOG.TXT，驗證字型是否進 XMS) ----------------- */
static int memlog_fd = -1;

static void memlog_open(void)
{
    memlog_fd = open("MEMLOG.TXT",
                     O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0);
}

static void memlog_close(void)
{
    if (memlog_fd >= 0) { close(memlog_fd); memlog_fd = -1; }
}

static void memlogf(const char *fmt, ...)
{
    char buf[160];
    va_list ap;
    int n;
    if (memlog_fd < 0)
        return;
    va_start(ap, fmt);
    n = vsprintf(buf, fmt, ap);
    va_end(ap);
    if (n > 0 && n < (int)sizeof buf)
        write(memlog_fd, buf, n);
}

/* ---- 已確定輸入位元組佇列 --------------------------------------------- */
static void outq_push(unsigned char b)
{
    int nt = outq_tail + 1;
    if (nt >= OUTQ_N) nt = 0;
    if (nt == outq_head)
        return;                             /* full */
    outq[outq_tail] = b;
    outq_tail = nt;
}

static int outq_pop(void)
{
    unsigned char b;
    if (outq_head == outq_tail)
        return -1;
    b = outq[outq_head];
    outq_head++;
    if (outq_head >= OUTQ_N) outq_head = 0;
    return b;
}

static int outq_empty(void) { return outq_head == outq_tail; }

/* 把儲存格碼轉為 DOS 位元組流，並寫入記錄緩衝 */
static void outq_push_code(unsigned short code)
{
    unsigned char hi, lo;
    if (code < 0x80) {
        outq_push((unsigned char)code);
        tsr_log_byte((unsigned char)code);
    } else if (IS_FULLASCII(code)) {
        hi = (unsigned char)(code & 0x7F);
        outq_push(hi);
        tsr_log_byte(hi);
    } else {
        hi = (unsigned char)(code >> 8);
        lo = (unsigned char)(code & 0xFF);
        outq_push(hi);
        outq_push(lo);
        tsr_log_byte(hi);
        tsr_log_byte(lo);
    }
}

/* 回傳 -1=交給 DOS; 0=已消耗; 1=已產生輸出 */
int tsr_ime_key(int ascii, int scan, int ctrl, int alt, int shift)
{
    unsigned short r;
    if (ctrl && (ascii == 0x20 || ascii == 0)) {
        im.mode = (im.mode == IME_ZH) ? IME_EN : IME_ZH;
        ime_reset(&im);
        return 0;
    }
    if (shift && ascii == 0x20) {
        im.full = !im.full;
        ime_reset(&im);
        return 0;
    }
    /* Esc 在中文模式下清空可見輸入區 (與非常駐路徑的 feed() 一致) */
    if (ascii == 0x1B && !ctrl && !alt && im.mode == IME_ZH) {
        int rr;
        ime_reset(&im);
        for (rr = TEXT_TOP; rr <= TEXT_BOT; rr++)
            scr_clr_row(rr);
        cur_row = TEXT_TOP;
        cur_col = 6;
        return 0;
    }
    r = ime_key(&im, ascii, scan, ctrl, alt);
    if (r == IME_UNHANDLED)
        return -1;
    if (r != 0) {
        outq_push_code(r);
        return 1;
    }
    return 0;
}

/* ---- 狀態列 / 候選字列 ------------------------------------------------ */
static void draw_status(void)
{
    unsigned short cells[10];
    int n, k, col = 54;
    scr_clr_row(ROW_STATUS);
    scr_str(ROW_STATUS, 0, LBL_MEOW);
    scr_str(ROW_STATUS, 9, im.mode == IME_ZH ? LBL_ZH : LBL_EN);
    scr_str(ROW_STATUS, 15, im.full ? LBL_FULL : LBL_HALF);
    scr_str(ROW_STATUS, 23, LBL_TOGGLE);
    n = ime_preedit_cells(&im, cells);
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

static void draw_cands(void)
{
    int col, k;
    scr_clr_row(ROW_CAND);
    if (im.mode == IME_ZH && im.ncand > 0) {
        scr_str(ROW_CAND, 0, LBL_SELWORD);
        col = 7;
        for (k = 0; k < im.ncand && k < IME_PAGE; k++) {
            char nb[4];
            nb[0] = (char)('1' + k);
            nb[1] = ':';
            nb[2] = 0;
            scr_str(ROW_CAND, col, nb);
            col += 2;
            scr_putc_at(ROW_CAND, col, im.cand[k], &col);
            col++;
        }
        draw_page_ind(im.page, im.ntotal);
    } else {
        scr_str(ROW_CAND, 0, LBL_ENTRY);
    }
}

void tsr_render(void)
{
    draw_status();
    draw_cands();
    scr_render();
}

/* ---- 讓出 CPU 等硬體中斷 (避免 DOSBox 舊 INT16 忙等) ------------------ */
static void wait_irq(void);
#pragma aux wait_irq = "sti" "hlt" "cli" modify exact [];

/* ---- INT 21h: DOS 字元輸出攔截 ---------------------------------------- */
void __interrupt __far new21(union INTPACK r)
{
    if (reentry || nested_io)
        _chain_intr(old21);
    switch (r.h.ah) {
    case 0x02:                          /* 輸出字元 DL */
        reentry = 1;
        scr_put_byte((unsigned char)r.h.dl);
        tsr_render();
        reentry = 0;
        r.h.al = r.h.dl;
        return;
    case 0x06:                          /* 直接主控台 I/O */
        if (r.h.dl == 0xFF)
            _chain_intr(old21);         /* DL=FF 為輸入，交給 DOS */
        reentry = 1;
        scr_put_byte((unsigned char)r.h.dl);
        tsr_render();
        reentry = 0;
        return;
    case 0x09: {                        /* 輸出 '$' 結尾字串 */
        unsigned char __far *p = (unsigned char __far *)MK_FP(r.w.ds, r.w.dx);
        reentry = 1;
        while (*p != '$' && *p != 0) {
            scr_put_byte(*p);
            p++;
        }
        tsr_render();
        reentry = 0;
        return;
    }
    case 0x40:                          /* 寫檔案；僅攔 stdout/stderr */
        if (r.w.bx == 1 || r.w.bx == 2) {
            unsigned char __far *p = (unsigned char __far *)MK_FP(r.w.ds, r.w.dx);
            int n = (int)r.w.cx, i;
            reentry = 1;
            for (i = 0; i < n; i++)
                scr_put_byte(p[i]);
            tsr_render();
            reentry = 0;
            r.w.ax = r.w.cx;
            return;
        }
        _chain_intr(old21);
    default:
        _chain_intr(old21);
    }
}

/* ---- INT 10h: BIOS 文字 API (維持 mode 12h) --------------------------- */
void __interrupt __far new10(union INTPACK r)
{
    switch (r.h.ah) {
    case 0x00:                          /* set mode: 保持 mode 12h，但不清畫面 */
        if (r.h.al == 0x12)
            _chain_intr(old10);
        return;
    case 0x02:                          /* set cursor: DH=row, DL=col */
        scr_goto(r.h.dh, r.h.dl);
        return;
    case 0x03:                          /* get cursor */
        r.h.dh = (unsigned char)cur_row;
        r.h.dl = (unsigned char)cur_col;
        return;
    case 0x0A: {                        /* write char, advance cursor */
        int n = (int)r.w.cx, i;
        reentry = 1;
        for (i = 0; i < n; i++)
            scr_put_byte((unsigned char)r.h.al);
        tsr_render();
        reentry = 0;
        return;
    }
    case 0x09: {                        /* write char + attr, no advance */
        reentry = 1;
        scr_put_byte((unsigned char)r.h.al);
        tsr_render();
        reentry = 0;
        return;
    }
    case 0x0E:                          /* teletype */
        reentry = 1;
        scr_put_byte((unsigned char)r.h.al);
        tsr_render();
        reentry = 0;
        return;
    case 0x0F:                          /* get video state -> 80x25? 回報 12h */
        r.h.al = 0x12;
        r.h.ah = 80;
        r.h.bh = 0;
        return;
    case 0x13:                          /* write string ES:BP */
        reentry = 1;
        scr_put_bytes((unsigned char __far *)MK_FP(r.w.es, r.w.bp), (int)r.w.cx);
        tsr_render();
        reentry = 0;
        return;
    default:
        _chain_intr(old10);
    }
}

/* ---- INT 16h: 鍵盤 + 注音輸入法 --------------------------------------- */
static void resident_dump(void);      /* F11 快照 */
void __interrupt __far new16(union INTPACK r)
{
    if (r.h.ah != 0x00 && r.h.ah != 0x10)
        _chain_intr(old16);
    if (!outq_empty()) {
        r.h.al = (unsigned char)outq_pop();
        r.h.ah = 0;
        return;
    }
    for (;;) {
        int scan, ascii, ctrl, alt, shift, res;
        if (kbd_get(&scan, &ascii)) {
            modifiers(&ctrl, &alt, &shift);
            if (scan == 0x7E) {         /* 示範用: Ctrl+Space */
                ctrl = 1; ascii = 0x20; scan = 0x39;
            } else if (scan == 0x7F) {  /* 示範用: Shift+Space */
                shift = 1; ascii = 0x20; scan = 0x39;
            }
            if (scan == 0x85) {         /* F11: 常駐螢幕快照 */
                resident_dump();
                continue;
            }
            res = tsr_ime_key(ascii, scan, ctrl, alt, shift);
            if (res < 0) {              /* 直接放行，保留掃描碼 */
                r.h.al = (unsigned char)ascii;
                r.h.ah = (unsigned char)scan;
                return;
            }
            if (res > 0 && !outq_empty()) {
                r.h.al = (unsigned char)outq_pop();
                r.h.ah = 0;
                return;
            }
            tsr_render();
            continue;
        }
        /* 環空：重畫後讓出 CPU，醒來再檢查（不呼叫舊 INT16，避免漏字） */
        tsr_render();
        wait_irq();
    }
}

/* ---- 常駐服務: dump 畫面 / 記錄檔 -------------------------------------- */
static void resident_dump(void)
{
    char name[16];
    unsigned int n;
    nested_io = 1;
    n = (unsigned int)++dump_no;
    if (n > 9) n = 9;
    name[0] = 'S'; name[1] = 'C'; name[2] = 'R';
    name[3] = (char)('0' + n);
    name[4] = '.'; name[5] = 'T'; name[6] = 'X'; name[7] = 'T'; name[8] = 0;
    tsr_render();
    scr_dump_txt(name);
    name[5] = 'P'; name[6] = 'P'; name[7] = 'M';
    video_snapshot_ppm(name);
    log_flush();
    nested_io = 0;
}

/* ---- INT 2Fh: 多工 (0xB0) --------------------------------------------- */
void __interrupt __far new2f(union INTPACK r)
{
    if (r.h.ah == 0xB0) {
        if (r.h.al == 0x00) {
            r.h.al = 0xFF;              /* 已在常駐 */
            return;
        }
        if (r.h.al == 0x01) {
            if (installed)
                resident_dump();
            r.h.al = 0x01;
            return;
        }
        return;
    }
    _chain_intr(old2f);
}

void tsr_multiplex(int al)
{
    union REGS r;
    r.h.ah = 0xB0;
    r.h.al = (unsigned char)al;
    int86(0x2F, &r, &r);
}

/* ---- INT 08h: 計時 + 自動示範 ----------------------------------------- */
static unsigned int ticks;
static unsigned int demo_wait;
static const char demo_script[] =
    "echo HELLO\r"                    /* A/B: 真實提示列 + ASCII 回顯 */
    "dir\r"                           /* B: DIR 輸出 */
    "type BIG5.TXT\r"                  /* C: Big5 檔顯示 */
    "\003"                            /* 螢幕快照 SCR1 */
    "echo "                           /* 英數模式輸入指令 */
    "\001"                            /* Ctrl+Space -> 中文 */
    "vul3 al  5j/  jp6 "               /* 小貓中文 (一聲用兩個空白) */
    "\r"                              /* -> echo 小貓中文 */
    "\003"                            /* 螢幕快照 SCR2 (中文/半形) */
    "\002"                            /* Shift+Space -> 全形 */
    "\003"                            /* 螢幕快照 SCR3 (中文/全形) */
    "\002"                            /* Shift+Space -> 半形 */
    "\001"                            /* Ctrl+Space -> 英數 */
    "exit\r";

static int kbd_room(void)
{
    unsigned head = *(unsigned short __far *)MK_FP(0x40, BDA_HEAD);
    unsigned tail = *(unsigned short __far *)MK_FP(0x40, BDA_TAIL);
    int free16 = (int)((head - tail - 2) & 0x1F) / 2;
    return free16;
}

void __interrupt __far new08(union INTPACK r)
{
    ticks++;
    if (demo_on) {
        if (demo_wait > 0)
            demo_wait--;
        else if (kbd_room() > 0) {
            unsigned char c = (unsigned char)demo_script[demo_step];
            if (c == 0) {
                demo_on = 0;
            } else {
                demo_step++;
                if (c == 0x01) {
                    kbd_put(0x7E, 0x20);    /* Ctrl+Space */
                } else if (c == 0x02) {
                    kbd_put(0x7F, 0x20);    /* Shift+Space */
                } else if (c == 0x03) {
                    kbd_put(0x85, 0);       /* F11 -> 螢幕快照 */
                } else {
                    kbd_put(0, c);
                }
                demo_wait = 3;
            }
        }
    }
    _chain_intr(old08);
}

void __interrupt __far new1c(union INTPACK r) { _chain_intr(old1c); }
void __interrupt __far new28(union INTPACK r) { _chain_intr(old28); }

/* ---- 安裝用 PSP / MCB 工具 -------------------------------------------- */
static unsigned get_psp(void)
{
    union REGS r;
    r.h.ah = 0x62;
    int86(0x21, &r, &r);
    return r.x.bx;
}

static unsigned my_block_paras(void)
{
    unsigned char far *mcb = (unsigned char far *)MK_FP(get_psp() - 1, 0);
    return (unsigned)(mcb[3] | (mcb[4] << 8));
}

/* ---- 常駐安裝 ---------------------------------------------------------- */
int tsr_install(int demo)
{
    union REGS r;
    int rc;
    int xms_present;
    unsigned mode, xms_handle, conv_paras;
    unsigned long fbytes;
    unsigned free_before, free_after_font, free_after_tbl;

    setvbuf(stdout, NULL, _IONBF, 0);

    r.h.ah = 0xB0;
    r.h.al = 0x00;
    int86(0x2F, &r, &r);
    if (r.h.al == 0xFF) {
        printf("MEOW: already resident.\n");
        return 1;
    }

    rc = font_open("MEOW.FNT", "ASCII.FNT", "SYM.FNT");
    if (rc != 0) {
        printf("MEOW: cannot open font files (rc=%d)\n", rc);
        return 2;
    }

    /* 記憶體記錄：XMS 偵測須在裝中斷向量前 (DS==DGROUP) */
    xms_present = font_xms_init();
    memlog_open();
    free_before = largest_free_kb();
    memlogf("freeCnvKB_before=%u\n", free_before);
    memlogf("xms_present=%d xms_freeKB=%u\n",
            xms_present, font_xms_free_kb());

    /* 先載入 Big5 一級字到常駐記憶體，常駐後不必再碰磁碟 */
    rc = font_preload((long)(0xC6 - BIG5_LEAD_MIN + 1) * BIG5_LOW_COUNT * CJK_GLYPH_BYTES);
    font_close();
    if (rc != 0) {
        printf("MEOW: font preload failed (rc=%d)\n", rc);
        memlog_close();
        return 2;
    }
    font_meminfo(&mode, &fbytes, &xms_handle, &conv_paras);
    free_after_font = largest_free_kb();
    memlogf("font_mode=%s xms_handle=%x font_bytes=%lu\n",
            mode == 2 ? "XMS" : mode == 1 ? "CONV" : "none",
            xms_handle, fbytes);
    memlogf("freeCnvKB_after_font=%u\n", free_after_font);

    rc = ime_load("ZHUYIN.TBL");
    if (rc != 0) {
        printf("MEOW: cannot open ZHUYIN.TBL (rc=%d)\n", rc);
        memlog_close();
        return 3;
    }
    free_after_tbl = largest_free_kb();
    memlogf("zytab_paras=%u\n", ime_tbl_paras());
    memlogf("freeCnvKB_after_tbl=%u\n", free_after_tbl);
    memlogf("blockParas=%u\n", my_block_paras());
    memlogf("conv_font_paras=%u\n",
            (mode == 1) ? (unsigned)conv_paras : 0);
    memlog_close();
    ime_init(&im);

    video_init();
    video_clear(1);
    scr_clear();
    scr_reset_lead();
    /* 告訴 BIOS/DOS 這個圖形模式下只有 25 列文字 */
    *(unsigned char __far *)MK_FP(0x40, BIOS_ROWS) = 24;

    demo_on = demo;
    demo_step = 0;
    demo_wait = 60;
    outq_head = outq_tail = 0;
    loglen = 0;
    reentry = 0;
    nested_io = 0;

    old10 = _dos_getvect(0x10);
    old16 = _dos_getvect(0x16);
    old21 = _dos_getvect(0x21);
    old08 = _dos_getvect(0x08);
    old1c = _dos_getvect(0x1c);
    old28 = _dos_getvect(0x28);
    old2f = _dos_getvect(0x2f);

    _dos_setvect(0x10, (void (__interrupt __far *)())new10);
    _dos_setvect(0x16, (void (__interrupt __far *)())new16);
    _dos_setvect(0x08, (void (__interrupt __far *)())new08);
    _dos_setvect(0x1c, (void (__interrupt __far *)())new1c);
    _dos_setvect(0x28, (void (__interrupt __far *)())new28);
    _dos_setvect(0x2f, (void (__interrupt __far *)())new2f);
    _dos_setvect(0x21, (void (__interrupt __far *)())new21); /* 最後裝 */

    installed = 1;
    tsr_render();
    scr_putb("Meow CN resident (ET3-style TSR).\r\n"
             "Ctrl+Space=CN/EN  Shift+Space=full/half\r\n");
    tsr_render();

    fflush(stdout);
    _dos_keep(0, my_block_paras());
    return 0;
}
