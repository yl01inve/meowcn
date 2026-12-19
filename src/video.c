/* 小貓中文系統 - VGA 640x480x16 (mode 12h) 繪圖
 * GPL-3.0-or-later
 */
#include "meow.h"
#include <i86.h>
#include <conio.h>
#include <io.h>
#include <fcntl.h>

/* VGA 顯示記憶體; 使用 MK_FP 以確保 large model 下 segment:offset 正確 */
#define VGA ((unsigned char far *)MK_FP(0xA000, 0))

static void set_mask(unsigned char m)
{
    outp(0x3C4, 0x02);
    outp(0x3C5, m);
}

static void set_read_plane(unsigned char p)
{
    /* Read Map Select 在 Graphics Controller (0x3CE index 4) */
    outp(0x3CE, 0x04);
    outp(0x3CF, p);
}

static unsigned char pal[16][3] = {
    {0, 0, 0},    {0, 0, 42},   {0, 42, 0},   {0, 42, 42},
    {42, 0, 0},   {42, 0, 42},  {42, 21, 0},  {42, 42, 42},
    {21, 21, 21}, {21, 21, 63}, {21, 63, 21}, {21, 63, 63},
    {63, 21, 21}, {63, 21, 63}, {63, 63, 21}, {63, 63, 63}
};

void video_init(void)
{
    union REGS r;
    int i;
    r.w.ax = 0x0012;                 /* mode 12h */
    int86(0x10, &r, &r);
    outp(0x3C8, 0);
    for (i = 0; i < 16; i++) {
        outp(0x3C9, pal[i][0]);
        outp(0x3C9, pal[i][1]);
        outp(0x3C9, pal[i][2]);
    }
}

void video_done(void)
{
    union REGS r;
    r.w.ax = 0x0003;                 /* 回到 80x25 文字模式 */
    int86(0x10, &r, &r);
}

void video_fill(int x, int y, int w, int h, unsigned char color)
{
    int row, p, nb = w >> 3;
    unsigned int off;
    if (nb <= 0 || h <= 0)
        return;
    for (row = y; row < y + h && row < 480; row++) {
        off = (unsigned int)row * 80 + (x >> 3);
        for (p = 0; p < 4; p++) {
            unsigned char v = (color & (1 << p)) ? 0xFF : 0x00;
            int b;
            set_mask(1 << p);
            for (b = 0; b < nb; b++)
                VGA[off + b] = v;
        }
    }
}

void video_clear(unsigned char bg)
{
    video_fill(0, 0, 640, 480, bg);
}

static unsigned char pato(int f, int b, unsigned char g)
{
    if (f && !b) return g;
    if (!f && b) return (unsigned char)~g;
    if (f && b)  return 0xFF;
    return 0x00;
}

void video_glyph(int x, int y, const unsigned char *g, int bpr,
                 unsigned char fg, unsigned char bg)
{
    int r, bc, p;
    unsigned int base = (unsigned int)y * 80 + (x >> 3);
    for (r = 0; r < 16; r++) {
        for (bc = 0; bc < bpr; bc++) {
            unsigned char g8 = g[r * bpr + bc];
            unsigned char d[4];
            int used[4];
            unsigned int off = base + r * 80 + bc;
            for (p = 0; p < 4; p++) {
                d[p] = pato((fg >> p) & 1, (bg >> p) & 1, g8);
                used[p] = 0;
            }
            for (p = 0; p < 4; p++) {
                int q, mask = 0;
                if (used[p]) continue;
                for (q = p; q < 4; q++)
                    if (!used[q] && d[q] == d[p]) {
                        used[q] = 1;
                        mask |= (1 << q);
                    }
                set_mask((unsigned char)mask);
                VGA[off] = d[p];
            }
        }
    }
}

void video_snapshot_ppm(const char *path)
{
    int fd, y, bx, bit, p;
    static unsigned char line[640 * 3];
    fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0);
    if (fd < 0)
        return;
    write(fd, "P6\n640 480\n255\n", 15);
    for (y = 0; y < 480; y++) {
        unsigned int rowbase = (unsigned int)y * 80;
        for (bx = 0; bx < 80; bx++) {
            unsigned char pl[4];
            for (p = 0; p < 4; p++) {
                set_read_plane((unsigned char)p);
                pl[p] = VGA[rowbase + bx];
            }
            for (bit = 0; bit < 8; bit++) {
                unsigned char m = (unsigned char)(0x80 >> bit);
                int idx = 0, px = bx * 8 + bit;
                for (p = 0; p < 4; p++)
                    if (pl[p] & m)
                        idx |= (1 << p);
                line[px * 3 + 0] = (unsigned char)(pal[idx][0] << 2);
                line[px * 3 + 1] = (unsigned char)(pal[idx][1] << 2);
                line[px * 3 + 2] = (unsigned char)(pal[idx][2] << 2);
            }
        }
        write(fd, line, 640 * 3);
    }
    close(fd);
}

unsigned char video_pal_r(int i) { return (unsigned char)(pal[i & 15][0] << 2); }
unsigned char video_pal_g(int i) { return (unsigned char)(pal[i & 15][1] << 2); }
unsigned char video_pal_b(int i) { return (unsigned char)(pal[i & 15][2] << 2); }
