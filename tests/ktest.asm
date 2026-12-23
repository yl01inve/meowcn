; KTEST.COM - 測試工具: 按鍵腳本走真正的 INT 16h 路徑，並擷取畫面
; KEYS.BIN 每筆 4 bytes: ascii, scan, BDA flags, 0
;   scan=FFh: 擷取畫面到 SNAP<ascii>.BIN (80x25 文字 4000 bytes + 4 planes)
; OUT.BIN: 應用程式收到的 (AL, AH)
        cpu 386
        org 0x100
        mov     ax, 0x3D00
        mov     dx, kname
        int     0x21
        jc      nokeys
        mov     bx, ax
        mov     ah, 0x3F
        mov     cx, 0x9000
        mov     dx, kbuf
        int     0x21
        shr     ax, 2
        mov     [nk], ax
        mov     ah, 0x3E
        int     0x21
        mov     si, kbuf
next:   cmp     word [nk], 0
        je      finish
        dec     word [nk]
        lodsd
        cmp     ah, 0xFF
        jne     key
        add     al, '0'
        mov     [sname+4], al
        call    snap
        jmp     next
key:    push    0x40
        pop     es
        mov     ebx, eax
        shr     ebx, 16
        and     byte [es:0x17], 0xF0
        or      [es:0x17], bl
        mov     cx, ax
        mov     ah, 0x05
        int     0x16
drain:  mov     ah, 0x11
        int     0x16
        jz      next
        mov     ah, 0x10
        int     0x16
        mov     di, [no]
        mov     [obuf+di], ax
        add     word [no], 2
        jmp     drain
finish: push    0x40
        pop     es
        and     byte [es:0x17], 0xF0
        mov     ah, 0x3C
        xor     cx, cx
        mov     dx, oname
        int     0x21
        mov     bx, ax
        mov     ah, 0x40
        mov     cx, [no]
        mov     dx, obuf
        int     0x21
        mov     ah, 0x3E
        int     0x21
        mov     ax, 0x4C00
        int     0x21
nokeys: mov     byte [sname+4], '0'
        call    snap
        mov     ax, 0x4C00
        int     0x21

snap:   pusha
        push    cs
        pop     es
        mov     ax, 0xD701              ; 重畫; BX = 畫面起點
        int     0x2F
        mov     [fbase], bx
        mov     ah, 0x3C
        xor     cx, cx
        mov     dx, sname
        int     0x21
        mov     [fh], ax
        push    ds                      ; 文字緩衝區
        push    0xB800
        pop     ds
        xor     si, si
        mov     di, buf
        mov     cx, 2000
        rep     movsw
        pop     ds
        mov     cx, 4000
        call    wr
        xor     bx, bx                  ; BL = plane
.plane: mov     bp, [fbase]
        mov     byte [left], 4
.chunk: cli
        mov     dx, 0x3CE
        mov     ah, bl
        mov     al, 4
        out     dx, ax
        push    ds
        push    0xA000
        pop     ds
        mov     si, bp                  ; SI 以 64K 回繞
        mov     di, buf
        mov     cx, 4800
        rep     movsw
        pop     ds
        mov     ax, 0x0004
        out     dx, ax
        sti
        mov     cx, 9600
        call    wr
        add     bp, 9600
        dec     byte [left]
        jnz     .chunk
        inc     bl
        cmp     bl, 4
        jb      .plane
        mov     bx, [fh]
        mov     ah, 0x3E
        int     0x21
        popa
        ret
wr:     pusha
        mov     bx, [fh]
        mov     ah, 0x40
        mov     dx, buf
        int     0x21
        popa
        ret

kname   db 'KEYS.BIN',0
oname   db 'OUT.BIN',0
sname   db 'SNAP0.BIN',0
nk      dw 0
no      dw 0
fh      dw 0
fbase   dw 0
left    db 0
buf     equ 0x2000
kbuf    equ 0x5000
obuf    equ 0xE000
