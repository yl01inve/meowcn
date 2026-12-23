; ---- init.inc: 安裝與解除 (常駐後丟棄) -------------------------------------

%macro PRINT 1
        mov     dx, %1
        call    print
%endmacro

init:
        cld
        call    parse_args
        cmp     byte [opt_help], 0
        je      .nh
        PRINT   m_help
        jmp     exit_ok
.nh:    mov     ax, 0x3000
        int     0x21
        mov     [dosver], al
        mov     ax, 0xD700              ; 已常駐?
        int     0x2F
        cmp     al, 0xFF
        jne     .notres
        cmp     bx, 'MW'
        jne     .notres
        cmp     byte [opt_unload], 0
        jne     uninstall
        PRINT   m_already
        jmp     exit_err
.notres:
        cmp     byte [opt_unload], 0
        je      .inst
        PRINT   m_notres
        jmp     exit_err
.inst:  mov     ax, 0x1A00              ; VGA?
        int     0x10
        cmp     al, 0x1A
        jne     .novga
        cmp     bl, 7
        jb      .novga
        mov     ax, 0x4300              ; XMS?
        int     0x2F
        cmp     al, 0x80
        jne     .noxms
        mov     ax, 0x4310
        int     0x2F
        mov     [xms_entry], bx
        mov     [xms_entry+2], es
        call    load_data
        jc      exit_err

        mov     ax, 0x1130              ; VGA BIOS 8x16 字型
        mov     bh, 6
        int     0x10
        mov     [rom_font], bp
        mov     [rom_font+2], es

        mov     si, vectors
.gv:    mov     al, [si]
        test    al, al
        jz      .gvd
        mov     ah, 0x35
        int     0x21
        mov     di, [si+1]
        mov     [di], bx
        mov     [di+2], es
        add     si, 5
        jmp     .gv
.gvd:
        mov     es, [0x2C]              ; 釋放環境區塊
        mov     ah, 0x49
        int     0x21
        mov     word [0x2C], 0

        ; 保存目前文字畫面
        push    0x40
        pop     es
        mov     al, [es:0x49]
        cmp     al, 3
        ja      .nosave
        cmp     al, 2
        jb      .nosave
        mov     ax, [es:0x50]
        mov     [save_cur], ax
        push    ds
        mov     si, [es:0x4E]
        push    0xB800
        pop     ds
        push    cs
        pop     es
        mov     di, savebuf
        mov     cx, 2000
        rep     movsw
        pop     ds
        mov     byte [saved], 1
.nosave:
        mov     [psp_seg], cs
        mov     al, [opt_eten]
        mov     [eten], al
        mov     al, [opt_nobs]
        xor     al, 1
        mov     [bsfix], al
        mov     al, [opt_noassoc]
        xor     al, 1
        mov     [assoc_on], al
        mov     al, [opt_cn]
        mov     [cn], al

        mov     ax, cs
        sub     ax, 0x0A                ; 低載: 常駐映像移到 PSP:0060
        mov     [res_seg], ax
        cmp     byte [opt_low], 0
        jne     .place
        call    alloc_umb
        jc      .place
        mov     byte [is_umb], 1
        sub     ax, 0x10                ; 使 offset 100h 落在區塊開頭
        mov     [res_seg], ax
.place: mov     al, [is_umb]
        mov     [my_umb], al
        ; 搬移常駐映像 (低載時往低位址搬，之後不可再寫常駐變數)
        mov     es, [res_seg]
        mov     si, 0x100
        mov     di, si
        mov     cx, RES_LEN
        rep     movsb

        mov     si, vectors             ; 掛上中斷
.sv:    mov     al, [si]
        test    al, al
        jz      .svd
        mov     dx, [si+3]
        push    ds
        mov     ds, [res_seg]
        mov     ah, 0x25
        int     0x21
        pop     ds
        add     si, 5
        jmp     .sv
.svd:
        mov     ax, 0x0003              ; 由常駐程式接手，進入中文模式
        int     0x10
        cmp     byte [saved], 0
        je      .banner
        push    0xB800
        pop     es
        mov     si, savebuf
        xor     di, di
        mov     cx, 2000
        rep     movsw
        mov     dx, [save_cur]
        mov     ah, 2
        xor     bh, bh
        int     0x10
.banner:
        PRINT   m_ok
        cmp     byte [my_umb], 0
        je      .low
        PRINT   m_umb
        mov     ax, 0x4C00
        int     0x21
.low:   PRINT   m_low
        mov     ax, (RES_LEN + 0x60 + 15) / 16
        call    print_bytes
        mov     dx, (RES_LEN + 0x60 + 15) / 16
        mov     ax, 0x3100
        int     0x21

.novga: PRINT   m_novga
        jmp     exit_err
.noxms: PRINT   m_noxms
exit_err:
        mov     ax, 0x4C01
        int     0x21
exit_ok:
        mov     ax, 0x4C00
        int     0x21

print:                                  ; DS:DX = 以 0 結尾的字串
        pusha
        mov     si, dx
.len:   cmp     byte [si], 0
        je      .w
        inc     si
        jmp     .len
.w:     mov     cx, si
        sub     cx, dx
        mov     bx, 1
        mov     ah, 0x40
        int     0x21
        popa
        ret

print_bytes:                            ; AX = paragraphs
        movzx   eax, ax
        shl     eax, 4
        mov     di, numend
        mov     ebx, 10
.d:     xor     edx, edx
        div     ebx
        add     dl, '0'
        dec     di
        mov     [di], dl
        test    eax, eax
        jnz     .d
        mov     dx, di
        call    print
        PRINT   m_bytes
        ret

parse_args:
        mov     si, 0x81
.n:     lodsb
        cmp     al, 13
        je      .done
        cmp     al, '/'
        je      .sw
        cmp     al, '-'
        jne     .n
.sw:    lodsb
        cmp     al, 13
        je      .done
        cmp     al, '?'
        je      .help
        and     al, 0xDF
        mov     di, switches
.f:     cmp     byte [di], 0
        je      .help
        cmp     al, [di]
        je      .hit
        add     di, 3
        jmp     .f
.hit:   mov     di, [di+1]
        mov     byte [di], 1
        jmp     .n
.help:  mov     byte [opt_help], 1
.done:  ret

; 開啟 MEOW.DAT (先找程式所在目錄，再找目前目錄) 並載入 XMS
load_data:
        push    es
        mov     es, [0x2C]
        xor     di, di
        xor     al, al
        mov     cx, 0x7FFF
.env:   repne   scasb
        cmp     byte [es:di], 0
        jne     .env
        add     di, 3                   ; 跳過結尾 0 與字串數
        mov     si, path
        xor     bx, bx                  ; BX = 最後一個 \ 之後
.cp:    mov     al, [es:di]
        inc     di
        mov     [si], al
        inc     si
        cmp     al, '\'
        jne     .nb
        mov     bx, si
.nb:    test    al, al
        jz      .cpd
        cmp     si, path+112
        jb      .cp
.cpd:   pop     es
        test    bx, bx
        jz      .cwd
        mov     di, bx
        push    ds
        pop     es
        mov     si, datname
        mov     cx, datname_len
        rep     movsb
        mov     dx, path
        mov     ax, 0x3D00
        int     0x21
        jnc     .open
.cwd:   mov     dx, datname
        mov     ax, 0x3D00
        int     0x21
        jnc     .open
        PRINT   m_nodat
        stc
        ret
.open:  mov     [fh], ax
        mov     bx, ax
        mov     ah, 0x3F
        mov     cx, HDR_SIZE
        mov     dx, hdr
        int     0x21
        jc      .bad
        cmp     ax, HDR_SIZE
        jne     .bad
        cmp     dword [hdr], 'MEOW'
        jne     .bad
        cmp     dword [hdr+4], 'DAT2'
        jne     .bad
        mov     eax, [hdr+H_TOTAL]
        add     eax, 1023
        shr     eax, 10
        mov     dx, ax
        mov     ah, 0x09                ; 配置 EMB
        call    far [xms_entry]
        cmp     ax, 1
        jne     .nomem
        mov     [xms_handle], dx

        mov     bx, [fh]
        xor     cx, cx
        xor     dx, dx
        mov     ax, 0x4200
        int     0x21
        xor     eax, eax
        mov     [load_off], eax
.rd:    mov     bx, [fh]
        mov     ah, 0x3F
        mov     cx, IOBUF_SIZE
        mov     dx, iobuf
        int     0x21
        jc      .ioerr
        test    ax, ax
        jz      .eof
        movzx   eax, ax
        inc     eax
        and     al, 0xFE
        mov     [xm_len], eax
        mov     word [xm_sh], 0
        mov     word [xm_so], iobuf
        mov     [xm_so+2], cs
        mov     ax, [xms_handle]
        mov     [xm_dh], ax
        mov     eax, [load_off]
        mov     [xm_do], eax
        add     eax, [xm_len]
        mov     [load_off], eax
        mov     si, xm_len
        mov     ah, 0x0B
        call    far [xms_entry]
        cmp     ax, 1
        je      .rd
.ioerr: mov     dx, [xms_handle]
        mov     ah, 0x0A
        call    far [xms_entry]
        jmp     .bad
.eof:   mov     eax, [load_off]
        cmp     eax, [hdr+H_TOTAL]
        jb      .ioerr
        mov     bx, [fh]
        mov     ah, 0x3E
        int     0x21
        clc
        ret
.nomem: PRINT   m_noemb
        stc
        ret
.bad:   PRINT   m_baddat
        stc
        ret

; 在 UMB 配置常駐區塊。CF=0: AX = 區段
alloc_umb:
        cmp     byte [dosver], 5
        jb      .fail
        mov     ax, 0x5800
        int     0x21
        mov     [old_strat], ax
        mov     ax, 0x5802
        int     0x21
        mov     [old_link], al
        mov     ax, 0x5803
        mov     bx, 1
        int     0x21
        jc      .fail
        mov     ax, 0x5801
        mov     bx, 0x0040              ; 只找高位記憶體
        int     0x21
        mov     ah, 0x48
        mov     bx, (RES_LEN + 15) / 16
        int     0x21
        jc      .restore
        cmp     ax, 0xA000
        jae     .got
        mov     es, ax
        mov     ah, 0x49
        int     0x21
        stc
        jmp     .restore
.got:   mov     [umb_seg], ax
        dec     ax
        mov     es, ax
        inc     ax
        mov     [es:1], ax              ; 區塊屬於自己，本程式結束後保留
        mov     di, 8
        mov     dword [es:di], 'MEOW'
        mov     dword [es:di+4], 0
        clc
.restore:
        pushf
        mov     ax, 0x5801
        mov     bx, [old_strat]
        int     0x21
        mov     ax, 0x5803
        movzx   bx, byte [old_link]
        int     0x21
        popf
        mov     ax, [umb_seg]
        ret
.fail:  stc
        ret

; ES = 常駐段
uninstall:
        cmp     word [es:res_ver], VERSION
        jne     .cant
        mov     [res_seg], es
        mov     si, vectors             ; 向量都還指向本程式才可解除
.ck:    mov     al, [si]
        test    al, al
        jz      .ckd
        mov     ah, 0x35
        int     0x21
        mov     ax, es
        cmp     ax, [res_seg]
        jne     .cant
        cmp     bx, [si+3]
        jne     .cant
        add     si, 5
        jmp     .ck
.ckd:
        push    ds                      ; 保存畫面文字
        push    0xB800
        pop     ds
        push    cs
        pop     es
        xor     si, si
        mov     di, savebuf
        mov     cx, 2000
        rep     movsw
        pop     ds
        push    0x40
        pop     es
        mov     ax, [es:0x50]
        mov     [save_cur], ax

        mov     si, vectors
.rs:    mov     al, [si]
        test    al, al
        jz      .rsd
        mov     di, [si+1]
        mov     es, [res_seg]
        push    ds
        lds     dx, [es:di]
        mov     ah, 0x25
        int     0x21
        pop     ds
        add     si, 5
        jmp     .rs
.rsd:   mov     es, [res_seg]
        mov     eax, [es:xms_entry]
        mov     [xms_entry], eax
        mov     dx, [es:xms_handle]
        mov     ah, 0x0A
        call    far [xms_entry]

        mov     es, [res_seg]
        mov     ax, [es:psp_seg]
        cmp     byte [es:is_umb], 0
        je      .free
        mov     ax, es
        add     ax, 0x10
.free:  mov     es, ax
        mov     ah, 0x49
        int     0x21

        mov     ax, 0x0003
        int     0x10
        push    0xB800
        pop     es
        mov     si, savebuf
        xor     di, di
        mov     cx, 2000
        rep     movsw
        mov     dx, [save_cur]
        mov     ah, 2
        xor     bh, bh
        int     0x10
        PRINT   m_unloaded
        jmp     exit_ok
.cant:  PRINT   m_cant
        jmp     exit_err

; ---- 初始化資料 ------------------------------------------------------------
; 向量號, 舊向量儲存處, 新處理常式
%macro VEC 3
        db      %1
        dw      %2, %3
%endmacro
vectors:
        VEC     0x2F, old2f, int2f
        VEC     0x09, old09, int09
        VEC     0x16, old16, int16
        VEC     0x10, old10, int10
        VEC     0x08, old08, int08
        db      0

switches:
        db      'U'
        dw      opt_unload
        db      'E'
        dw      opt_eten
        db      'L'
        dw      opt_low
        db      'N'
        dw      opt_nobs
        db      'P'
        dw      opt_noassoc
        db      'C'
        dw      opt_cn
        db      0

opt_help        db 0
opt_unload      db 0
opt_eten        db 0
opt_low         db 0
opt_nobs        db 0
opt_noassoc     db 0
opt_cn          db 0
saved           db 0
my_umb          db 0
dosver          db 0
old_link        db 0
old_strat       dw 0
umb_seg         dw 0
res_seg         dw 0
save_cur        dw 0
fh              dw 0
load_off        dd 0
datname         db 'MEOW.DAT', 0
datname_len     equ $ - datname
numbuf          times 10 db ' '
numend          db 0

%include "msg.inc"

path            times 128 db 0
savebuf         times 4000 db 0

IOBUF_SIZE      equ 16384
iobuf:                                  ; 不佔檔案大小
