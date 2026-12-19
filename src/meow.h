/* 小貓中文系統 (Meow CN) - 共用標頭
 * GPL-3.0-or-later
 */
#ifndef MEOW_H
#define MEOW_H

#include "meowdata.h"
#include "labels.h"

/* ---- 螢幕格線 ---------------------------------------------------------- */
#define SCR_COLS 80              /* 半形格子數 (8 dots each)   */
#define SCR_ROWS 30              /* 16 dots each               */

/* 文字區 (可捲動)；DOS 認為只有 25 列 (0..24) */
#define TEXT_TOP 0
#define TEXT_BOT 24
/* 候選字列 / 狀態列 */
#define ROW_CAND 25
#define ROW_STATUS 26

/* ---- 儲存格編碼 (unsigned short) -------------------------------------- */
/* 0x0000-0x007F : ASCII
 * 0x0201-0x0237 : 注音符號 code 1..37
 * 0x02D1-0x02D5 : 聲調 1..5
 * 0xA140-0xF9FE : Big5                        */
#define C_SYM_BASE  0x0200
#define C_TONE_BASE 0x02D0
#define C_FULL_BASE 0x0300
#define C_CONT      0xFFFF
#define IS_FULLASCII(c) ((c) >= C_FULL_BASE && (c) < (C_FULL_BASE | 0x80))
#define C_SYM(n)    ((unsigned short)(C_SYM_BASE | (n)))
#define C_TONE(n)   ((unsigned short)(C_TONE_BASE | (n)))
#define IS_ASCII(c) ((c) < 0x80)
#define IS_SYM(c)   ((c) >= (C_SYM_BASE | 1) && (c) <= (C_SYM_BASE | 37))
#define IS_TONE(c)  ((c) >= (C_TONE_BASE | 1) && (c) <= (C_TONE_BASE | 5))
#define IS_WIDE(c)  (!IS_ASCII(c))
#define IS_BIG5(c)  ((c) >= 0xA140)

/* ---- video.c ----------------------------------------------------------- */
void video_init(void);              /* 進入 640x480x16 (mode 12h)       */
void video_done(void);              /* 回到文字模式 3h                   */
void video_clear(unsigned char bg);
void video_fill(int x, int y, int w, int h, unsigned char color);
void video_glyph(int x, int y, const unsigned char *g, int bytes_per_row,
                 unsigned char fg, unsigned char bg);
void video_snapshot_ppm(const char *path);
unsigned char video_pal_r(int i);
unsigned char video_pal_g(int i);
unsigned char video_pal_b(int i);

/* ---- font.c ------------------------------------------------------------ */
int  font_open(const char *cjk, const char *ascii, const char *sym);
int  font_preload(long maxbytes);
void font_close(void);
/* 取得字型點陣，回傳 bytes-per-row (1=半形, 2=全形) */
int  font_glyph(unsigned short code, unsigned char *out32);
void font_stats(unsigned long *cjk_reads, unsigned long *cache_hits,
                unsigned long *cache_miss);
/* 字型目前存放位置: mode 0=none/cache, 1=CONV, 2=XMS */
int  font_meminfo(unsigned *mode, unsigned long *bytes,
                  unsigned *xms_handle, unsigned *conv_paras);
/* XMS 偵測 / 可用量 (KB)，供安裝時記錄 */
int  font_xms_init(void);
unsigned font_xms_free_kb(void);

/* ---- screen.c ---------------------------------------------------------- */
void scr_clear(void);
void scr_putc(unsigned short c);
void scr_put_byte(unsigned char b);         /* 逐位元組輸出 (含 Big5 lead 狀態) */
void scr_put_bytes(const unsigned char *p, int n);
void scr_reset_lead(void);
void scr_putb(const char *big5z);           /* 直接輸出 Big5/ASCII 字串 */
void scr_str(int row, int col, const char *big5z);  /* 絕對位置 */
void scr_putc_at(int row, int col, unsigned short c, int *newcol);
void scr_clr_row(int row);
void scr_backspace(void);
void scr_goto(int row, int col);
void scr_newline(void);
void scr_render(void);
void scr_set_attr(unsigned char fg, unsigned char bg);
void scr_dump_txt(const char *path);
extern int cur_row, cur_col;

/* ---- ime.c ------------------------------------------------------------- */
unsigned ime_tbl_paras(void);        /* ZHUYIN.TBL 配置的 paragraphs */
#define IME_UNHANDLED 0xFFFF
#define IME_EN 0
#define IME_ZH 1

#define IME_PAGE 9                /* 每頁候選字數                */

typedef struct {
    int mode;                 /* IME_EN / IME_ZH            */
    int full;                 /* 全形                        */
    unsigned short pre[8];    /* preedit (symbol/tone codes)*/
    int npre;                 /* 0..8                        */
    int tone;                 /* 0=none, 1..5                */
    int punct;                /* 標點前導鍵已按下 (0/1)       */
    unsigned short cand[IME_PAGE]; /* 本頁候選 (Big5 codes)  */
    int ncand;                /* 本頁候選數 (0..9)           */
    int ntotal;               /* 符合的候選總數              */
    int page;                 /* 目前頁 (0-based)            */
} ime_t;

int  ime_load(const char *path);
void ime_init(ime_t *im);
void ime_reset(ime_t *im);
/* 回傳： -1 未處理; 0 已處理無輸出; else 產生的儲存格碼(要輸出) */
unsigned short ime_key(ime_t *im, int ascii, int scan, int ctrl, int alt);
/* 取得目前 preedit 的顯示用儲存格序列 (symbols+tone) */
int  ime_preedit_cells(ime_t *im, unsigned short *out);

/* ---- meow.c ------------------------------------------------------------ */
void meow_log(const char *s);
void meow_logf(const char *fmt, ...);
unsigned largest_free_kb(void);      /* MCB 走訪: 空閒傳統記憶體 KB */

/* ---- tsr.c ------------------------------------------------------------- */
int  tsr_install(int demo);         /* 常駐安裝；成功不回傳       */
void tsr_multiplex(int al);         /* 外部呼叫常駐服務 (dump 等) */
void tsr_render(void);              /* 重畫虛擬主控台 + 狀態列     */
int  tsr_ime_key(int ascii, int scan, int ctrl, int alt, int shift);
void tsr_log_byte(unsigned char b);

#endif
