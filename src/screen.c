/* 小貓中文系統 - 螢幕格線 (半形8x16/全形16x16 混排)
 * GPL-3.0-or-later
 */
#include "meow.h"
#include <string.h>
#include <io.h>
#include <fcntl.h>

static unsigned short scr[SCR_ROWS * SCR_COLS];
int cur_row, cur_col;

/* 只重繪有變動的列，大幅提昇在 EMU 下的反應速度 */
static unsigned char row_dirty[SCR_ROWS];
static int prev_cur_row = -1, prev_cur_col = -1;

static void mark_dirty(int r)
{
    if (r >= 0 && r < SCR_ROWS)
        row_dirty[r] = 1;
}

static void mark_all_dirty(void)
{
    int i;
    for (i = 0; i < SCR_ROWS; i++)
        row_dirty[i] = 1;
}

/* 各列配色 */
static unsigned char row_fg(int r)
{
    if (r == ROW_CAND) return 15;
    if (r == ROW_STATUS) return 0;
    return 15;
}
static unsigned char row_bg(int r)
{
    if (r == ROW_CAND) return 5;
    if (r == ROW_STATUS) return 7;
    return 1;
}

void scr_clear(void)
{
    int i;
    for (i = 0; i < SCR_ROWS * SCR_COLS; i++)
        scr[i] = (unsigned short)' ';
    cur_row = TEXT_TOP;
    cur_col = 0;
    mark_all_dirty();
}

static void scroll_up(void)
{
    int r, c;
    for (r = TEXT_TOP; r < TEXT_BOT; r++)
        for (c = 0; c < SCR_COLS; c++)
            scr[r * SCR_COLS + c] = scr[(r + 1) * SCR_COLS + c];
    for (c = 0; c < SCR_COLS; c++)
        scr[TEXT_BOT * SCR_COLS + c] = (unsigned short)' ';
    mark_all_dirty();
}

void scr_newline(void)
{
    cur_col = 0;
    cur_row++;
    if (cur_row > TEXT_BOT) {
        scroll_up();
        cur_row = TEXT_BOT;
    }
}

static void place(int row, int col, unsigned short c)
{
    int w = IS_ASCII(c) ? 1 : 2;
    if (row < 0 || row >= SCR_ROWS || col < 0 || col >= SCR_COLS)
        return;
    if (w == 2 && col + 1 >= SCR_COLS)
        return;                        /* 視窗邊緣放不下全形 */
    scr[row * SCR_COLS + col] = c;
    if (w == 2)
        scr[row * SCR_COLS + col + 1] = C_CONT;
    mark_dirty(row);
}

void scr_putc(unsigned short c)
{
    int w = IS_ASCII(c) ? 1 : 2;
    if (cur_col + w > SCR_COLS)
        scr_newline();
    place(cur_row, cur_col, c);
    cur_col += w;
}

/* 逐位元組輸出；跨呼叫記住 Big5 lead byte */
static int lead_pend = -1;

void scr_reset_lead(void)
{
    lead_pend = -1;
}

void scr_put_byte(unsigned char b)
{
    if (lead_pend >= 0) {
        unsigned short code = (unsigned short)((lead_pend << 8) | b);
        lead_pend = -1;
        scr_putc(code);
        return;
    }
    if (b >= 0xA1 && b <= 0xF9) {
        lead_pend = b;
        return;
    }
    switch (b) {
    case '\r': cur_col = 0; return;
    case '\n': scr_newline(); return;
    case 8:    scr_backspace(); return;
    case 7:    return;                 /* bell: 忽略 */
    case '\t': {
        int k;
        for (k = 0; k < 4; k++) scr_putc(' ');
        return;
    }
    default:
        if (b >= 0x20)
            scr_putc(b);
        return;
    }
}

void scr_put_bytes(const unsigned char *p, int n)
{
    int i;
    for (i = 0; i < n; i++)
        scr_put_byte(p[i]);
}

void scr_goto(int row, int col)
{
    cur_row = row;
    cur_col = col;
}

void scr_putc_at(int row, int col, unsigned short c, int *newcol)
{
    place(row, col, c);
    if (newcol)
        *newcol = col + (IS_ASCII(c) ? 1 : 2);
}

void scr_clr_row(int row)
{
    int c;
    if (row < 0 || row >= SCR_ROWS) return;
    for (c = 0; c < SCR_COLS; c++)
        scr[row * SCR_COLS + c] = (unsigned short)' ';
    mark_dirty(row);
}

void scr_backspace(void)
{
    int old_row = cur_row;
    if (cur_col > 0) {
        int c = cur_col - 1;
        if (scr[cur_row * SCR_COLS + c] == C_CONT)
            c--;                        /* 全形字的前半格 */
        if (c < 0) c = 0;
        scr[cur_row * SCR_COLS + c] = (unsigned short)' ';
        if (c + 1 < SCR_COLS && scr[cur_row * SCR_COLS + c + 1] == C_CONT)
            scr[cur_row * SCR_COLS + c + 1] = (unsigned short)' ';
        cur_col = c;
    } else if (cur_row > TEXT_TOP) {
        int c;
        cur_row--;
        for (c = SCR_COLS - 1; c >= 0; c--)
            if (scr[cur_row * SCR_COLS + c] != (unsigned short)' ')
                break;
        cur_col = (c < 0) ? 0 : c + 1;
    }
    mark_dirty(old_row);
    mark_dirty(cur_row);
}

void scr_str(int row, int col, const char *s)
{
    int c = col;
    while (*s) {
        unsigned char b = (unsigned char)*s++;
        unsigned short code;
        int w;
        if (b >= 0xA1) {
            unsigned char b2 = (unsigned char)*s++;
            code = (unsigned short)((b << 8) | b2);
            w = 2;
        } else {
            code = b;
            w = 1;
        }
        if (c + w <= SCR_COLS) {
            scr[row * SCR_COLS + c] = code;
            if (w == 2)
                scr[row * SCR_COLS + c + 1] = C_CONT;
        }
        c += w;
    }
    mark_dirty(row);
}

void scr_putb(const char *s)
{
    while (*s) {
        unsigned char b = (unsigned char)*s++;
        if (b == '\r') { cur_col = 0; continue; }
        if (b == '\n') { scr_newline(); continue; }
        if (b == '\t') { scr_putc(' '); scr_putc(' '); scr_putc(' '); scr_putc(' '); continue; }
        if (b >= 0xA1) {
            unsigned char b2 = (unsigned char)*s++;
            scr_putc((unsigned short)((b << 8) | b2));
        } else if (b >= 0x20) {
            scr_putc(b);
        }
    }
}

void scr_render(void)
{
    int r, c;
    unsigned char buf[32];

    /* 游標移動時，舊列與新列都要重繪 */
    if (prev_cur_row != cur_row || prev_cur_col != cur_col) {
        mark_dirty(prev_cur_row);
        mark_dirty(cur_row);
        prev_cur_row = cur_row;
        prev_cur_col = cur_col;
    }

    for (r = 0; r < SCR_ROWS; r++) {
        unsigned char fg, bg;
        if (!row_dirty[r])
            continue;
        row_dirty[r] = 0;
        fg = row_fg(r);
        bg = row_bg(r);
        for (c = 0; c < SCR_COLS; c++) {
            unsigned short code = scr[r * SCR_COLS + c];
            int bpr;
            if (code == C_CONT)
                continue;
            bpr = font_glyph(code, buf);
            if (IS_FULLASCII(code)) {
                /* 全形: 在 16px 格中靠左繪半形字 */
                video_glyph(c * 8, r * 16, buf, 1, fg, bg);
            } else {
                video_glyph(c * 8, r * 16, buf, bpr, fg, bg);
            }
        }
    }
    /* 游標 (只在目前列重繪後才需要畫) */
    if (cur_row >= 0 && cur_row < SCR_ROWS && cur_col < SCR_COLS) {
        int cw = IS_ASCII(scr[cur_row * SCR_COLS + cur_col]) ? 8 : 16;
        video_fill(cur_col * 8, cur_row * 16 + 13, cw, 3, 15);
    }
}

void scr_dump_txt(const char *path)
{
    int fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0);
    int r, c;
    if (fd < 0)
        return;
    for (r = 0; r < SCR_ROWS; r++) {
        for (c = 0; c < SCR_COLS; c++) {
            unsigned short code = scr[r * SCR_COLS + c];
            unsigned char out[2];
            if (code == C_CONT) continue;
            if (code < 0x80) {
                out[0] = (unsigned char)code;
                write(fd, out, 1);
            } else if (IS_BIG5(code)) {
                out[0] = (unsigned char)(code >> 8);
                out[1] = (unsigned char)(code & 0xFF);
                write(fd, out, 2);
            } else {
                const char *ph;
                if (IS_SYM(code))      ph = "[ㄅ]";
                else if (IS_TONE(code)) ph = "[T]";
                else                    ph = "[?]";
                write(fd, ph, 3);
            }
        }
        write(fd, "\r\n", 2);
    }
    close(fd);
}
