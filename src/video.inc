; ---- video.inc: XMS 存取與虛擬文字模式的繪製 ------------------------------

; EAX = EMB 內位移, CX = 長度 (偶數), DI = 本段目的位址
xms_read:
        pushad
        movzx   ecx, cx
        mov     [xm_len], ecx
        mov     bx, [xms_handle]
        mov     [xm_sh], bx
        mov     [xm_so], eax
        mov     word [xm_dh], 0         ; handle 0: 目的為 seg:off
        mov     [xm_do], di
        mov     [xm_do+2], cs
        mov     si, xm_len
        mov     ah, 0x0B
        call    far [xms_entry]
        popad
        ret

; EAX = EMB 內位移 -> AX = 該處的 word
xms_word:
        push    cx
        push    di
        mov     cx, 2
        mov     di, wbuf
        call    xms_read
        pop     di
        pop     cx
        mov     ax, [wbuf]
        ret

set_start:                              ; CRTC 顯示起點 = fb
        push    ax
        push    dx
        mov     dx, 0x3D4
        mov     al, 0x0C
        mov     ah, [cs:fb+1]
        out     dx, ax
        mov     al, 0x0D
        mov     ah, [cs:fb]
        out     dx, ax
        pop     dx
        pop     ax
        ret

%macro GCOUT 2                          ; index, value
        mov     ax, ((%2) << 8) | (%1)
        out     dx, ax
%endmacro

; 進入繪圖狀態: 四平面, write mode 3。ES = A000 (映射固定為 128K)
draw_begin:
        mov     dx, 0x3C4
        in      al, dx
        mov     [sv_seq], al
        mov     ax, 0x0F02
        out     dx, ax
        mov     dx, 0x3CE
        in      al, dx
        mov     [sv_gc], al
        GCOUT   1, 0
        GCOUT   3, 0
        GCOUT   4, 0
        GCOUT   5, 3
        GCOUT   8, 0xFF
        mov     ax, 0xA000
        mov     es, ax
        ret

; 回到應用程式狀態: 只寫 plane 0, write mode 0 (B800 即文字緩衝區)
draw_end:
        mov     dx, 0x3CE
        GCOUT   0, 0
        GCOUT   4, 0
        GCOUT   5, 0
        mov     al, [sv_gc]
        out     dx, al
        mov     dx, 0x3C4
        mov     ax, 0x0102
        out     dx, ax
        mov     al, [sv_seq]
        out     dx, al
        ret

; AL 是否為 CP437 表格/方塊字元 (B0-DF) -> CF=1 是
isbox:
        cmp     al, 0xB0
        jb      .no
        cmp     al, 0xE0
        ret                             ; CF=1 表示 < E0
.no:    clc
        ret

; BP = 欄*2。CF=1: 上下兩列同欄都是含直線的框線字元
vline_neighbors:
        push    ax
        push    bx
        push    gs
        push    0xB800
        pop     gs
        mov     bx, [nb_row]            ; 本列的 B800 位移
        add     bx, bp
        cmp     byte [nb_num], 0
        je      .no
        cmp     byte [nb_num], TROWS-1
        jae     .no
        mov     al, [gs:bx-160]
        call    isvert
        jnc     .no
        mov     al, [gs:bx+160]
        call    isvert
        jnc     .no
        pop     gs
        pop     bx
        pop     ax
        stc
        ret
.no:    pop     gs
        pop     bx
        pop     ax
        clc
        ret

; AL 是否為帶直線的框線字元 (B3-DA，但橫線 C4/CD 除外)
isvert:
        cmp     al, 0xB3
        jb      .no
        cmp     al, 0xDA
        ja      .no
        cmp     al, 0xC4
        je      .no
        cmp     al, 0xCD
        je      .no
        stc
        ret
.no:    clc
        ret

; DS:SI = 一列 (字元,屬性)*80, BX = 欄 -> CF=1 表示此欄起是一個 Big5 字
is_pair:
        cmp     byte [pairing], 0
        je      .no0
        cmp     bx, 79
        jae     .no0
        push    ax
        push    bp
        push    di
        mov     bp, bx
        add     bp, bp
        mov     al, [ds:bp+si]
        cmp     al, 0xA1
        jb      .no
        cmp     al, 0xF9
        ja      .no
        mov     ah, [ds:bp+si+2]
        cmp     ah, 0x40
        jb      .no
        cmp     ah, 0x7E
        jbe     .trail_ok
        cmp     ah, 0xA1
        jb      .no
        cmp     ah, 0xFF
        je      .no
.trail_ok:
        cmp     al, 0xB3                ; 可能是角落/直線
        jb      .notln
        cmp     al, 0xDA
        ja      .notln
        cmp     bp, 0                   ; 緊接在橫線後: 表格
        je      .vert
        cmp     byte [ds:bp+si-2], 0xC4
        je      .no
        cmp     byte [ds:bp+si-2], 0xCD
        je      .no
.vert:  cmp     byte [nb_ok], 0         ; 上下列同欄也是直線: 表格
        je      .notln
        call    vline_neighbors
        jc      .no
.notln: call    isbox
        jnc     .yes
        xchg    al, ah
        call    isbox
        jnc     .yes
        ; 兩個位元組都像表格字元: 找出整段，若含連續相同的橫線/網底就當表格
        push    bx
        mov     bx, bp
.back:  test    bx, bx
        jz      .fwd
        mov     al, [si+bx-2]
        call    isbox
        jnc     .fwd
        sub     bx, 2
        jmp     .back
.fwd:   cmp     bx, 158
        jae     .byes
        mov     al, [si+bx]
        call    isbox
        jnc     .byes
        mov     al, [si+bx+2]
        call    isbox
        jnc     .byes
        cmp     al, [si+bx]
        jne     .next
        cmp     al, 0xC4
        je      .bno
        cmp     al, 0xCD
        je      .bno
        cmp     al, 0xB0
        jb      .next
        cmp     al, 0xB2
        jbe     .bno
        cmp     al, 0xDB
        jb      .next
        cmp     al, 0xDF
        jbe     .bno
.next:  add     bx, 2
        jmp     .fwd
.byes:  pop     bx
        jmp     .yes
.bno:   pop     bx
        jmp     .no
.yes:   pop     di
        pop     bp
        pop     ax
        stc
        ret
.no:    pop     di
        pop     bp
        pop     ax
.no0:   clc
        ret

; 畫一個 8x18 格。FS:SI=點陣, CL=點陣列距, CH=1 上下延伸 (表格線),
; ES:DI=左上角, AH=屬性。
draw_cell:
        pusha
        mov     bl, ah
        shr     bl, 4
        xor     bh, bh
        add     bx, [scratch]
        mov     al, [es:bx]             ; 背景色載入 latch
        and     ah, 0x0F
        xor     al, al                  ; set/reset = 前景色
        mov     dx, 0x3CE
        out     dx, ax
        movzx   bp, cl
        xor     al, al
        test    ch, ch
        jz      .top
        mov     al, [fs:si]
.top:   mov     [es:di], al
%assign k 80
%rep 16                                 ; 展開: 重畫是最花時間的部分
        mov     al, [fs:si]
        mov     [es:di+k], al
        add     si, bp
%assign k k+80
%endrep
        test    ch, ch
        jnz     .bot
        xor     al, al
.bot:   mov     [es:di+17*80], al
        popa
        ret

; 空白格: 只填背景 (ES:DI, AH=屬性)
draw_blank:
        push    ax
        push    bx
        mov     bl, ah
        shr     bl, 4
        xor     bh, bh
        add     bx, [scratch]
        mov     al, [es:bx]
        xor     al, al
%assign k 0
%rep 18
        mov     [es:di+k], al
%assign k k+80
%endrep
        pop     bx
        pop     ax
        ret

; DS:SI = 一列資料, DI = 該列在顯示記憶體的起點
draw_row:
        pushad
        push    fs
        xor     bx, bx
.col:   mov     bp, bx
        add     bp, bp
        call    is_pair
        jnc     .single
        movzx   eax, byte [ds:bp+si]
        sub     al, 0xA1
        imul    eax, eax, 157
        movzx   ecx, byte [ds:bp+si+2]
        cmp     cl, 0xA1
        jb      .lo
        sub     cl, 0xA1-63-0x40
.lo:    sub     cl, 0x40
        add     eax, ecx
        shl     eax, 5
        add     eax, [hdr+H_FONT]
        mov     cx, 32
        push    di
        mov     di, gbuf
        call    xms_read
        pop     di
        push    si
        push    di
        add     di, bx
        push    cs
        pop     fs
        mov     ah, [ds:bp+si+1]
        mov     dh, [ds:bp+si+3]
        mov     si, gbuf
        mov     cx, 2                   ; CL=列距 2, CH=0
        call    draw_cell
        mov     ah, dh
        inc     si
        inc     di
        call    draw_cell
        pop     di
        pop     si
        add     bx, 2
        jmp     .cont
.single:
        mov     al, [ds:bp+si]
        mov     ah, [ds:bp+si+1]
        push    si
        push    di
        add     di, bx
        cmp     al, ' '
        je      .blank
        test    al, al
        jz      .blank
        mov     cx, 1
        cmp     al, 0xB0
        jb      .nobox
        cmp     al, 0xDF
        ja      .nobox
        mov     ch, 1
.nobox: movzx   dx, al
        shl     dx, 4
        lfs     si, [rom_font]
        add     si, dx
        call    draw_cell
        jmp     .sdone
.blank: call    draw_blank
.sdone: pop     di
        pop     si
        inc     bx
.cont:  cmp     bx, 80
        jb      .col
        pop     fs
        popad
        ret

; 以 XOR 畫/擦游標 (DI = 位置)。呼叫端須在繪圖狀態
xor_cursor:
        pusha
        mov     dx, 0x3CE
        GCOUT   5, 0
        GCOUT   3, 0x18
        mov     cx, 3
.l:     mov     al, [es:di]
        mov     byte [es:di], 0xFF
        add     di, 80
        loop    .l
        GCOUT   3, 0
        GCOUT   5, 3
        popa
        ret

cursor_erase:
        cmp     word [cur_drawn], 0xFFFF
        je      .done
        push    di
        mov     di, [cur_drawn]
        call    xor_cursor
        pop     di
        mov     word [cur_drawn], 0xFFFF
.done:  ret

; B800:SI 的一列 -> rowbuf (保留所有暫存器)
fetch_row:
        pusha
        push    ds
        push    es
        push    cs
        pop     es
        push    0xB800
        pop     ds
        mov     di, rowbuf
        mov     cx, 80
        rep     movsw
        pop     es
        pop     ds
        popa
        ret

; ---- 重畫: 比對文字緩衝區，畫出變動的列、游標、狀態列 ---------------------
refresh:
        cmp     byte [cs:active], 0
        je      .out
        cmp     byte [cs:busy], 0
        jne     .out
        mov     byte [cs:busy], 1
        pushad
        push    ds
        push    es
        push    fs
        push    cs
        pop     ds
        cld
        call    apply_hotkey
        call    draw_begin
        push    0x40
        pop     fs
        ; 游標應在的位置 -> BP (FFFF = 不顯示)
        mov     bp, 0xFFFF
        test    byte [fs:0x61], 0x20
        jnz     .havecur
        test    byte [tick], 8
        jnz     .havecur
        movzx   bx, byte [fs:0x62]
        and     bx, 7
        add     bx, bx
        mov     cx, [fs:0x50+bx]       ; CL=欄 CH=列
        cmp     ch, TROWS
        jae     .havecur
        cmp     cl, 80
        jae     .havecur
        mov     [cur_row], ch
        movzx   ax, ch
        imul    ax, ax, ROWB
        xor     ch, ch
        add     ax, cx
        add     ax, [fb]
        add     ax, 15*80
        mov     bp, ax
.havecur:
        cmp     bp, [cur_drawn]
        je      .rows
        call    cursor_erase
.rows:
        mov     bx, [fs:0x4E]           ; 目前文字頁
        and     bx, 0x7000
        xor     edx, edx                ; EDX = 需重畫的列
        xor     cx, cx                  ; CL = 列
.row:
        push    cx
        push    edx
        imul    si, cx, 160
        mov     di, si
        add     di, [shadow]            ; DI = 影子位移 (plane 1)
        add     si, bx                  ; SI = 文字位移
        call    fetch_row
        mov     dx, 0x3CE
        GCOUT   4, 1                    ; 讀影子
        push    di
        mov     si, rowbuf
        mov     cx, 80
        repe    cmpsw
        pop     di
        mov     ax, 0x0004
        out     dx, ax                  ; pop/mov/out 不影響旗標
        jne     .changed
        cmp     byte [force], 0
        je      .same
.changed:
        GCOUT   5, 0                    ; 更新影子
        mov     dx, 0x3C4
        mov     ax, 0x0202
        out     dx, ax
        mov     si, rowbuf
        mov     cx, 80
        rep     movsw
        mov     ax, 0x0F02
        out     dx, ax
        mov     dx, 0x3CE
        GCOUT   5, 3
        pop     edx
        pop     cx
        bts     edx, ecx
        jmp     .nrow
.same:  pop     edx
        pop     cx
.nrow:  inc     cx
        cmp     cx, TROWS
        jb      .row

        ; 直線框字元的判定要看上下列，所以相鄰列若含直線也一併重畫
        mov     eax, edx
        shl     eax, 1
        mov     edi, edx
        shr     edi, 1
        or      edi, eax
        xor     ecx, ecx
.exp:   bt      edi, ecx
        jnc     .noexp
        bt      edx, ecx
        jc      .noexp
        imul    si, cx, 160
        add     si, bx
        call    fetch_row
        mov     si, rowbuf
.scan:  mov     al, [si]
        call    isvert
        jc      .has
        add     si, 2
        cmp     si, rowbuf+160
        jb      .scan
        jmp     .noexp
.has:   bts     edx, ecx
.noexp: inc     cx
        cmp     cx, TROWS
        jb      .exp

        xor     ecx, ecx
.draw:  bt      edx, ecx
        jnc     .nodraw
        cmp     word [cur_drawn], 0xFFFF
        je      .nocur
        cmp     [cur_row], cl
        jne     .nocur
        mov     word [cur_drawn], 0xFFFF ; 整列重畫會蓋掉游標
.nocur: imul    si, cx, 160
        add     si, bx
        call    fetch_row
        mov     [nb_row], si
        mov     [nb_num], cl
        mov     byte [nb_ok], 1
        mov     al, [raw]
        xor     al, 1
        mov     [pairing], al
        imul    di, cx, ROWB
        add     di, [fb]
        mov     si, rowbuf
        call    draw_row
.nodraw:
        inc     cx
        cmp     cx, TROWS
        jb      .draw

        cmp     bp, 0xFFFF
        je      .status
        cmp     word [cur_drawn], 0xFFFF
        jne     .status
        mov     di, bp
        call    xor_cursor
        mov     [cur_drawn], bp
.status:
        mov     al, [sdirty]
        or      al, [force]
        jz      .done
        mov     byte [sdirty], 0
        call    build_status
        mov     byte [pairing], 1
        mov     byte [nb_ok], 0
        mov     si, sline
        mov     di, [fb]
        add     di, STATUS_Y*80
        call    draw_row
        ; 分隔線: write mode 3, 灰色 latch
        mov     bx, [scratch]
        mov     al, [es:bx]
        mov     dx, 0x3CE
        mov     ax, 0x0700
        out     dx, ax
        mov     di, [fb]
        add     di, SEP_Y*80
        mov     cx, 80
        mov     al, 0xFF
        rep     stosb
.done:  mov     byte [force], 0
        call    draw_end
        pop     fs
        pop     es
        pop     ds
        popad
        mov     byte [cs:busy], 0
.out:   ret

; ---- 進入中文模式 (取代 BIOS mode 2/3) -----------------------------------
; 先讓 BIOS 真的設成 mode 3 (BIOS / DOSBox 內部狀態、BIOS 資料區、調色盤都
; 自然正確)，再自行寫暫存器切成 640x480 平面模式。BIOS 之後仍照文字模式
; 寫 B800。
set_mode:
        pushad
        push    ds
        push    es
        push    cs
        pop     ds
        cld
        mov     byte [active], 0
        mov     ax, 0x0003
        pushf
        call    far [old10]
        call    program_vga
        call    probe_wrap
        call    set_start
        call    draw_begin
        GCOUT   5, 0
        mov     di, [fb]
        mov     cx, 480*80
        xor     al, al
        rep     stosb
        GCOUT   5, 2
        mov     di, [scratch]
        xor     al, al
.clr:   stosb
        inc     al
        cmp     al, 16
        jb      .clr
        GCOUT   5, 0
        mov     dx, 0x3C4
        mov     ax, 0x0102
        out     dx, ax
        push    0xB800
        pop     es
        xor     di, di
        mov     ax, 0x0720
        mov     cx, 0x2000              ; 文字緩衝區 B800:0000-3FFF
        rep     stosw
        call    draw_end
        mov     word [cur_drawn], 0xFFFF
        mov     byte [force], 1
        mov     byte [active], 1
        pop     es
        pop     ds
        popad
        ret

; B800:0 落在 plane 的哪裡？128K 映射下真實 VGA / DOSBox 以 64K 回繞
; (= plane 位移 8000h)，有些模擬器不回繞 (18000h)。回繞時可見畫面要避開
; 8000h-BFFFh，故起點放 C000h (跨 64K 接回 0)；否則起點放 0。
probe_wrap:
        mov     dx, 0x3C4
        mov     ax, 0x0102
        out     dx, ax
        push    ds
        push    es
        push    0xB800
        pop     ds
        push    0xA000
        pop     es
        mov     cx, 0xA55A
        xor     bx, bx
        mov     [0], cx
        cmp     [es:0x8000], cx
        jne     .done
        not     cx
        mov     [0], cx
        cmp     [es:0x8000], cx
        jne     .done
        mov     bx, 0xC000
.done:  pop     es
        pop     ds
        mov     [fb], bx
        lea     ax, [bx+0x9700]         ; 畫面之後: latch 色盤與影子
        mov     [scratch], ax
        add     ax, 0x100
        mov     [shadow], ax
        ret

; 寫入 640x480x16 (mode 12h) 的 VGA 暫存器
program_vga:
        mov     dx, 0x3C2
        mov     al, 0xE3
        out     dx, al
        mov     si, vga_seq
        mov     dx, 0x3C4
        mov     cx, 6
.seq:   lodsw
        out     dx, ax
        loop    .seq
        mov     dx, 0x3D4
        mov     al, 0x11                ; 解除 CRTC 0-7 寫入保護
        out     dx, al
        inc     dx
        in      al, dx
        and     al, 0x7F
        out     dx, al
        dec     dx
        xor     bl, bl
.crtc:  mov     al, bl
        mov     ah, [si]
        inc     si
        out     dx, ax
        inc     bl
        cmp     bl, 25
        jb      .crtc
        mov     dx, 0x3CE
        xor     bl, bl
.gc:    mov     al, bl
        mov     ah, [si]
        inc     si
        out     dx, ax
        inc     bl
        cmp     bl, 9
        jb      .gc
        mov     dx, 0x3DA
        in      al, dx                  ; 重設屬性控制器 flip-flop
        mov     dx, 0x3C0
        xor     bl, bl
.atc:   mov     al, bl
        out     dx, al
        mov     al, [si]
        inc     si
        out     dx, al
        inc     bl
        cmp     bl, 21
        jb      .atc
        mov     al, 0x20                ; 開啟顯示
        out     dx, al
        ret

vga_seq dw      0x0100, 0x0101, 0x0F02, 0x0003, 0x0604, 0x0300
        ; CRTC 0-18h
        db      0x5F,0x4F,0x50,0x82,0x54,0x80,0x0B,0x3E,0x00,0x40,0,0,0,0,0,0
        db      0xEA,0x8C,0xDF,0x28,0x00,0xE7,0x04,0xE3,0xFF
        ; GC 0-8
        db      0,0,0,0,0,0,0x01,0x0F,0xFF
        ; 屬性控制器 0-14h
        db      0,1,2,3,4,5,0x14,7,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F
        db      0x01,0x00,0x0F,0x00,0x00
