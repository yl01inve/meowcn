; ============================================================================
; 小貓中文系統 2.0 (Meow CN) - ET3 風格常駐中文系統
; GPL-3.0-or-later
;
; 建置: nasm -f bin -Isrc/ -o build/MEOW.COM src/meow.asm
;
; 原理 (虛擬文字模式):
;   先讓 BIOS 設成 mode 3，再把 VGA 改成 640x480x16 平面模式，記憶體映射設
;   為 128K、只開 plane 0、write mode 0。對程式而言 B800 就是一般的文字緩衝
;   區，所以 DOS、BIOS、直接寫屏的程式都照常運作；緩衝區位於螢幕外的顯示
;   記憶體，不佔傳統記憶體。計時中斷比對緩衝區與影子副本 (plane 1)，有變
;   動的列才重畫成中文。
;   (不能用 B800 32K 映射: DOSBox 會因此切成 CGA 模式。)
;
; 記憶體: 常駐程式碼放 UMB (沒有 UMB 才留在傳統記憶體)，字型與碼表放 XMS。
; ============================================================================
        cpu     386
        org     0x100

VERSION         equ     0x0200

TROWS           equ     25
ROWH            equ     18              ; 每列 18 點 (16 點字 + 上下各 1 點)
ROWB            equ     ROWH*80
SEP_Y           equ     453             ; 分隔線
STATUS_Y        equ     456             ; 狀態/輸入列

; MEOW.DAT 表頭 (見 tools/mkdata.py)
H_FONT          equ     8
H_ZY            equ     12
H_CJ            equ     20
H_SX            equ     28
H_AS            equ     36
H_SYM           equ     44
H_FULL          equ     52
H_PUNCT         equ     56
H_KBD           equ     60
H_KBDET         equ     64
H_BPMF          equ     68
H_ROOTS         equ     72
H_LABEL         equ     76
H_TOTAL         equ     80
HDR_SIZE        equ     84

M_ZY            equ     0
M_CJ            equ     1
M_SX            equ     2
M_HEX           equ     3
M_SYM           equ     4
NMETHOD         equ     5

L_EN            equ     5               ; 標籤編號
L_HALF          equ     6
L_ASSOC         equ     8
L_TITLE         equ     9
L_ETEN          equ     10
L_RAW           equ     11

start:
        jmp     init

; ---- 常駐資料 --------------------------------------------------------------
        align   4
res_ver         dw      VERSION
old08           dd      0
old09           dd      0
old10           dd      0
old16           dd      0
old2f           dd      0
xms_entry       dd      0
xms_handle      dw      0
is_umb          db      0
psp_seg         dw      0

        align   4
hdr             times HDR_SIZE db 0
rom_font        dd      0
fb              dw      0               ; 可見畫面起點 (plane 位移)
scratch         dw      0               ; 16 bytes: 各色的 latch 來源
shadow          dw      0               ; 文字影子 (plane 1)

; 狀態
active          db      0               ; 1 = 中文顯示中
busy            db      0
force           db      0
sdirty          db      0               ; 狀態列需重畫
tick            db      0
in08            db      0
cool            db      0               ; 重畫冷卻剩餘 tick
t0              db      0
in16            db      0
pending_hk      db      0
raw             db      0               ; 1 = 不組合 Big5 (看 CP437 原碼)
pairing         db      0
nb_ok           db      0               ; is_pair 可參考上下列
nb_num          db      0
nb_row          dw      0               ; 本列的 B800 位移
cn              db      0
full            db      0
method          db      0
prevm           db      0
eten            db      0
punct           db      0
assoc_on        db      1
bsfix           db      1

; 組字中
zy              db      0,0,0,0         ; 聲母, 介音, 韻母, 聲調
nlet            db      0
letr            times 5 db 0

; 候選字
lmode           db      0               ; 0 無, 1 預覽, 2 選字, 3 聯想
        align   4
loff            dd      0
lcnt            dw      0
lpage           dw      0
ncand           dw      0
cand            times 9 dw 0

; 送給應用程式的鍵 (AX 值)
qh              db      0
qt              db      0
queue           times 32 dw 0

k_func          db      0
res_empty       db      0
res_ax          dw      0
cur_drawn       dw      0xFFFF
cur_row         db      0
sv_seq          db      0
sv_gc           db      0
k_ss            dw      0
k_sp            dw      0
i_ss            dw      0
i_sp            dw      0
i_ax            dw      0

        align   4
xm_len          dd      0               ; XMS AH=0Bh 搬移結構
xm_sh           dw      0
xm_so           dd      0
xm_dh           dw      0
xm_do           dd      0

rec             times 10 db 0
wbuf            dw      0
lbuf            times 8 db 0
gbuf            times 32 db 0
rowbuf          times 160 db 0
sline           times 160 db 0

%include "video.inc"
%include "ime.inc"
%include "isr.inc"

        align   2
                times 1024 db 0         ; XMS 驅動要求至少 256 bytes
stack_top:
res_end:
RES_LEN         equ     res_end - $$

%include "init.inc"
