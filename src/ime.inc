; ---- ime.inc: 輸入法引擎 --------------------------------------------------
; 所有碼表都在 XMS；常駐記憶體只留目前這一頁的候選字。

; 查表。BX = 表頭欄位 (H_ZY...), EAX = 鍵。CF=0: loff/lcnt 已設定
lookup:
        pushad
        mov     esi, [hdr+bx]           ; 索引起點
        mov     edx, [hdr+bx+4]         ; hi = 筆數
        xor     ebp, ebp                ; lo
.loop:  cmp     ebp, edx
        jae     .nf
        mov     ebx, ebp
        add     ebx, edx
        shr     ebx, 1
        push    eax
        imul    eax, ebx, 10
        add     eax, esi
        mov     cx, 10
        mov     di, rec
        call    xms_read
        pop     eax
        cmp     eax, [rec]
        je      .found
        jb      .lower
        lea     ebp, [ebx+1]
        jmp     .loop
.lower: mov     edx, ebx
        jmp     .loop
.found: mov     eax, [rec+4]
        mov     [loff], eax
        mov     ax, [rec+8]
        mov     [lcnt], ax
        popad
        clc
        ret
.nf:    popad
        stc
        ret

; 載入目前頁候選字
load_page:
        pushad
        mov     byte [sdirty], 1
        mov     word [ncand], 0
        cmp     byte [lmode], 0
        je      .done
        imul    ax, [lpage], 9
        mov     cx, [lcnt]
        sub     cx, ax
        jbe     .done
        cmp     cx, 9
        jbe     .n
        mov     cx, 9
.n:     mov     [ncand], cx
        movzx   eax, ax
        add     eax, eax
        add     eax, [loff]
        add     cx, cx
        mov     di, cand
        call    xms_read
.done:  popad
        ret

; AL = 模式
set_list:
        mov     [lmode], al
        mov     word [lpage], 0
        jmp     load_page

clear_list:
        mov     byte [lmode], 0
        mov     word [ncand], 0
        mov     byte [sdirty], 1
        ret

; -> AX = 總頁數
npages:
        mov     ax, [lcnt]
        add     ax, 8
        push    dx
        xor     dx, dx
        push    bx
        mov     bx, 9
        div     bx
        pop     bx
        pop     dx
        ret

page_next:
        call    npages
        mov     bx, [lpage]
        inc     bx
        cmp     bx, ax
        jb      page_set
        xor     bx, bx
        jmp     page_set
page_prev:
        mov     bx, [lpage]
        dec     bx
        jns     page_set
        call    npages
        dec     ax
        mov     bx, ax
page_set:
        mov     [lpage], bx
        jmp     load_page

; 清除組字狀態 (符號模式則重新列出符號表)
reset_comp:
        mov     dword [zy], 0
        mov     byte [nlet], 0
        mov     byte [punct], 0
        call    clear_list
        cmp     byte [cn], 0
        je      .done
        cmp     byte [method], M_SYM
        jne     .done
        push    eax
        mov     eax, [hdr+H_SYM]
        mov     [loff], eax
        mov     ax, [hdr+H_SYM+4]
        mov     [lcnt], ax
        pop     eax
        mov     al, 2
        jmp     set_list
.done:  ret

; AL = 輸入法
set_method:
        cmp     byte [method], M_SYM
        je      .keep
        mov     ah, [method]
        mov     [prevm], ah
.keep:  mov     [method], al
        mov     byte [cn], 1
        jmp     reset_comp

; ---- 輸出佇列 ------------------------------------------------------------
push_key:                               ; AX
        push    bx
        movzx   bx, byte [qt]
        mov     bh, bl
        inc     bh
        and     bh, 31
        cmp     bh, [qh]
        je      .full
        mov     [qt], bh
        xor     bh, bh
        add     bx, bx
        mov     [queue+bx], ax
.full:  pop     bx
        ret

emit_code:                              ; BX = ASCII 或 Big5
        push    ax
        xor     ah, ah
        test    bh, bh
        jz      .lo
        mov     al, bh
        call    push_key
.lo:    mov     al, bl
        call    push_key
        pop     ax
        ret

; 送出一個候選字/組好的字，並帶出聯想詞
commit:
        call    emit_code
        call    reset_comp
        cmp     byte [assoc_on], 0
        je      .done
        cmp     byte [method], M_SYM
        je      .done
        cmp     bh, 0xA4                ; 只有漢字才聯想
        jb      .done
        push    eax
        push    bx
        movzx   eax, bx
        mov     bx, H_AS
        call    lookup
        pop     bx
        pop     eax
        jc      .done
        mov     al, 3
        jmp     set_list
.done:  ret

; AX = 本頁第幾個 (0 起)
select:
        cmp     ax, [ncand]
        jae     .done
        push    bx
        mov     bx, ax
        add     bx, bx
        mov     bx, [cand+bx]
        cmp     byte [method], M_SYM
        jne     .c
        cmp     byte [lmode], 3
        je      .c
        call    emit_code
        pop     bx
        ret
.c:     call    commit
        pop     bx
.done:  ret

; AL = ASCII -> AL = 鍵盤配置碼 (0 = 不是注音鍵)
kbd_code:
        push    eax
        push    bx
        xor     bx, bx
        cmp     al, 128
        jae     .r
        movzx   eax, al
        mov     bx, ax
        and     al, 0xFE
        cmp     byte [eten], 0
        je      .std
        add     eax, [hdr+H_KBDET]
        jmp     .rd
.std:   add     eax, [hdr+H_KBD]
.rd:    call    xms_word
        test    bl, 1
        jz      .even
        mov     al, ah
.even:  mov     bl, al
.r:     mov     [wbuf], bl
        pop     bx
        pop     eax
        mov     al, [wbuf]
        ret

; -> EAX = 目前注音的查表鍵
zy_key:
        movzx   eax, byte [zy+3]
        shl     eax, 11
        push    edx
        movzx   edx, byte [zy+2]
        shl     edx, 7
        or      eax, edx
        movzx   edx, byte [zy+1]
        shl     edx, 5
        or      eax, edx
        movzx   edx, byte [zy]
        or      eax, edx
        pop     edx
        ret

zy_preview:
        call    clear_list
        cmp     dword [zy], 0
        je      .done
        call    zy_key
        mov     bx, H_ZY
        call    lookup
        jc      .done
        mov     al, 1
        jmp     set_list
.done:  ret

; AL = 聲調 1..5
zy_tone:
        mov     [zy+3], al
        call    zy_key
        mov     bx, H_ZY
        call    lookup
        jc      .no
        mov     al, 2
        jmp     set_list
.no:    mov     byte [zy+3], 0
        ret

; AL = 鍵。CF=1 表示已處理
compose_zy:
        cmp     al, ' '
        jne     .notsp
        cmp     dword [zy], 0
        je      .pass
        mov     al, 1
        call    zy_tone
        cmp     byte [zy+3], 0
        jne     .used
        xor     ax, ax                  ; 沒有一聲字: 取預覽的第一個
        call    select
        call    reset_if_composing
        jmp     .used
.notsp: cmp     al, 13
        jne     .key
        cmp     dword [zy], 0
        je      .pass
        xor     ax, ax
        call    select
        call    reset_if_composing
        jmp     .used
.key:   call    kbd_code
        test    al, al
        jz      .pass
        cmp     al, 38
        jae     .tone
        cmp     al, 22
        jae     .medfin
        mov     [zy], al
        jmp     .sym
.medfin:
        cmp     al, 25
        jae     .fin
        sub     al, 21
        mov     [zy+1], al
        jmp     .sym
.fin:   sub     al, 24
        mov     [zy+2], al
.sym:   mov     byte [zy+3], 0
        call    zy_preview
        jmp     .used
.tone:  cmp     dword [zy], 0
        je      .pass
        sub     al, 37
        call    zy_tone
.used:  stc
        ret
.pass:  clc
        ret

reset_if_composing:
        cmp     dword [zy], 0
        jne     reset_comp
        cmp     byte [nlet], 0
        jne     reset_comp
        ret

; -> EAX = 倉頡/簡易查表鍵
letters_key:
        push    bx
        push    cx
        push    edx
        xor     eax, eax
        xor     bx, bx
        mov     cx, 5
        cmp     byte [method], M_SX
        jne     .l
        mov     cx, 2
.l:     shl     eax, 5
        cmp     bl, [nlet]
        jae     .z
        movzx   edx, byte [letr+bx]
        sub     edx, 'a'-1
        or      eax, edx
.z:     inc     bx
        loop    .l
        pop     edx
        pop     cx
        pop     bx
        ret

; -> BX = 目前方法的索引欄位
letters_table:
        mov     bx, H_CJ
        cmp     byte [method], M_SX
        jne     .r
        mov     bx, H_SX
.r:     ret

letters_preview:
        call    clear_list
        cmp     byte [nlet], 0
        je      .done
        cmp     byte [method], M_SX     ; 簡易打滿兩碼直接進入選字
        jne     .look
        cmp     byte [nlet], 2
        jb      .done
.look:  call    letters_key
        call    letters_table
        call    lookup
        jc      .done
        mov     al, 1
        cmp     byte [method], M_SX
        jne     .set
        mov     al, 2
.set:   jmp     set_list
.done:  ret

compose_letters:
        cmp     al, ' '
        je      .finish
        cmp     al, 13
        je      .finish
        cmp     al, 'a'
        jb      .pass
        cmp     al, 'z'
        ja      .pass
        mov     ah, 5
        cmp     byte [method], M_SX
        jne     .max
        mov     ah, 2
.max:   cmp     [nlet], ah
        jae     .used
        movzx   bx, byte [nlet]
        mov     [letr+bx], al
        inc     byte [nlet]
        call    letters_preview
        jmp     .used
.finish:
        cmp     byte [nlet], 0
        je      .pass
        call    letters_key
        call    letters_table
        call    lookup
        jc      .used                   ; 無此碼: 保留字根讓使用者修改
        mov     al, 2
        call    set_list
        cmp     byte [method], M_CJ
        jne     .used
        cmp     word [lcnt], 1
        jne     .used
        xor     ax, ax
        call    select
.used:  stc
        ret
.pass:  clc
        ret

; 內碼輸入: 四位十六進位
compose_hex:
        mov     ah, al
        cmp     al, '0'
        jb      .pass
        cmp     al, '9'
        jbe     .ok
        and     ah, 0xDF
        cmp     ah, 'A'
        jb      .pass
        cmp     ah, 'F'
        ja      .pass
.ok:    movzx   bx, byte [nlet]
        mov     [letr+bx], ah
        inc     byte [nlet]
        mov     byte [sdirty], 1
        cmp     byte [nlet], 4
        jb      .used
        xor     dx, dx
        xor     bx, bx
.hx:    mov     al, [letr+bx]
        cmp     al, '9'
        jbe     .dig
        sub     al, 7
.dig:   sub     al, '0'
        shl     dx, 4
        or      dl, al
        inc     bx
        cmp     bx, 4
        jb      .hx
        mov     bx, dx
        cmp     bh, 0x81
        jb      .bad
        cmp     bh, 0xFE
        ja      .bad
        cmp     bl, 0x40
        jb      .bad
        call    commit
        jmp     .used
.bad:   call    reset_comp
.used:  stc
        ret
.pass:  clc
        ret

; CF=1: AL 在目前方法是可開始下一個字的組字鍵
is_compose_key:
        cmp     byte [method], M_ZY
        jne     .nzy
        push    ax
        call    kbd_code
        dec     al
        cmp     al, 37                  ; 碼 1..37
        pop     ax
        ret
.nzy:   cmp     byte [method], M_CJ
        je      .let
        cmp     byte [method], M_SX
        je      .let
        clc
        ret
.let:   cmp     al, 'a'
        jb      .no
        cmp     al, 'z'+1
        ret
.no:    clc
        ret

; ---- 整字刪除/移動 --------------------------------------------------------
; AL = 0: 游標左邊是一個中文字? 1: 游標所在是中文字? -> CF=1 是
whole_check:
        pushad
        push    fs
        push    gs
        mov     dl, al
        push    0x40
        pop     fs
        push    0xB800
        pop     gs
        movzx   bx, byte [fs:0x62]
        and     bx, 7
        add     bx, bx
        mov     cx, [fs:0x50+bx]       ; CL=欄 CH=列
        cmp     ch, TROWS
        jae     .no
        cmp     cl, 80
        jae     .no
        movzx   si, ch
        imul    si, si, 160
        mov     ax, [fs:0x4E]
        and     ax, 0x7000
        add     si, ax
        mov     [nb_row], si
        mov     [nb_num], ch
        mov     byte [nb_ok], 1
        mov     di, rowbuf
        mov     bp, 80
.copy:  mov     ax, [gs:si]
        mov     [di], ax
        add     si, 2
        add     di, 2
        dec     bp
        jnz     .copy
        mov     al, [raw]
        xor     al, 1
        mov     [pairing], al
        mov     si, rowbuf
        xor     ch, ch                  ; CX = 游標欄
        xor     bx, bx
        xor     dh, dh                  ; 上一個單位是否為中文
.walk:  cmp     bx, cx
        jae     .at
        xor     dh, dh
        call    is_pair
        jnc     .one
        inc     bx
        inc     dh
.one:   inc     bx
        jmp     .walk
.at:    jne     .no                     ; 游標在中文字中間
        test    dl, dl
        jnz     .right
        test    dh, dh
        jz      .no
        jmp     .yes
.right: call    is_pair
        jnc     .no
.yes:   pop     gs
        pop     fs
        popad
        stc
        ret
.no:    pop     gs
        pop     fs
        popad
        clc
        ret

; ---- 處理一個按鍵。AX = BIOS 鍵值 (AH 掃描碼, AL 字元) --------------------
process:
        cmp     byte [active], 0
        je      push_key
        push    fs
        push    0x40
        pop     fs
        mov     dl, [fs:0x17]           ; bit0-1 Shift, bit2 Ctrl, bit3 Alt
        pop     fs

        cmp     ah, 0x39
        jne     .nsp
        test    dl, 4
        jz      .shsp
        xor     byte [cn], 1            ; Ctrl+Space: 中/英
        jmp     reset_comp
.shsp:  test    dl, 3
        jz      .nsp
        cmp     al, ' '
        jne     .nsp
        xor     byte [full], 1          ; Shift+Space: 全/半形
        mov     byte [sdirty], 1
        ret
.nsp:
        test    al, al                  ; Alt+1..9: 選聯想詞
        jnz     .nalt
        cmp     ah, 0x78
        jb      .nalt
        cmp     ah, 0x80
        ja      .nalt
        cmp     byte [lmode], 3
        jne     push_key
        mov     al, ah
        sub     al, 0x78
        xor     ah, ah
        jmp     select
.nalt:
        test    dl, 8
        jnz     push_key
        test    dl, 4
        jz      .nctrl
        cmp     al, 0x1C                ; Ctrl+\ : 切換輸入法
        jne     .edit
        cmp     byte [cn], 0
        je      push_key
        mov     al, [method]
        inc     al
        cmp     al, NMETHOD
        jb      .sm
        xor     al, al
.sm:    jmp     set_method
.edit:  jmp     push_key                ; 其他 Ctrl 組合直接放行
.nctrl:
        ; 整字刪除/移動 (沒有在組字時)
        cmp     byte [bsfix], 0
        je      .noedit
        cmp     dword [zy], 0
        jne     .noedit
        cmp     byte [nlet], 0
        jne     .noedit
        cmp     byte [lmode], 2
        je      .noedit
        cmp     al, 8
        je      .eleft
        test    al, al
        jz      .ext
        cmp     al, 0xE0
        jne     .noedit
.ext:   cmp     ah, 0x4B
        je      .eleft
        cmp     ah, 0x4D
        je      .eright
        cmp     ah, 0x53
        jne     .noedit
.eright:
        push    ax
        mov     al, 1
        jmp     .echk
.eleft: push    ax
        mov     al, 0
.echk:  call    whole_check
        pop     ax
        jnc     .noedit
        call    clear_if_assoc
        call    push_key
        jmp     push_key
.noedit:
        cmp     byte [cn], 0
        jne     .chinese
.passthru:                              ; 英數: 全形時轉換
        cmp     byte [full], 0
        je      push_key
        test    ah, ah                  ; Alt+數字鍵輸入的字元不轉
        jz      push_key
        cmp     al, ' '
        jb      push_key
        cmp     al, 0x7E
        ja      push_key
        push    eax
        movzx   eax, al
        sub     eax, ' '
        add     eax, eax
        add     eax, [hdr+H_FULL]
        call    xms_word
        mov     bx, ax
        pop     eax
        jmp     emit_code

.chinese:
        call    clear_if_assoc
        cmp     byte [punct], 0
        je      .npun
        mov     byte [punct], 0
        mov     byte [sdirty], 1
        cmp     al, ' '
        jb      .npun
        cmp     al, 0x7E
        ja      .npun
        push    eax
        movzx   eax, al
        sub     eax, ' '
        add     eax, eax
        add     eax, [hdr+H_PUNCT]
        call    xms_word
        mov     bx, ax
        pop     eax
        test    bx, bx
        jz      .npun
        call    reset_comp
        jmp     emit_code
.npun:  cmp     al, '`'                 ; 標點前導鍵
        jne     .nlead
        xor     byte [punct], 1
        mov     byte [sdirty], 1
        ret
.nlead:
        cmp     byte [lmode], 2
        jne     .compose
        ; ---- 選字中 ----
        cmp     al, '1'
        jb      .nnum
        cmp     al, '9'
        ja      .nnum
        sub     al, '1'
        xor     ah, ah
        jmp     select
.nnum:  cmp     al, '-'
        je      page_prev
        cmp     al, '='
        je      page_next
        test    al, al
        jz      .nav
        cmp     al, 0xE0
        jne     .nnav
.nav:   cmp     ah, 0x49                ; PgUp / 左
        je      page_prev
        cmp     ah, 0x4B
        je      page_prev
        cmp     ah, 0x51                ; PgDn / 右
        je      page_next
        cmp     ah, 0x4D
        je      page_next
        jmp     push_key
.nnav:  cmp     al, ' '
        jne     .nspc
        cmp     byte [method], M_SX     ; 簡易/符號: 空白換頁
        je      .spg
        cmp     byte [method], M_SYM
        jne     .first
.spg:   cmp     word [lcnt], 9
        ja      page_next
.first: xor     ax, ax
        jmp     select
.nspc:  cmp     al, 13
        jne     .nent
        cmp     byte [method], M_SYM    ; 符號模式: Enter 交給程式
        je      push_key
        jmp     .first
.nent:  cmp     al, 27
        jne     .nesc
        cmp     byte [method], M_SYM
        jne     reset_comp
        mov     al, [prevm]
        mov     [method], al
        jmp     reset_comp
.nesc:  cmp     al, 8
        jne     .nbs
        cmp     byte [method], M_ZY
        jne     .bsl
        mov     byte [zy+3], 0
        jmp     zy_preview
.bsl:   cmp     byte [method], M_SYM
        je      push_key
        dec     byte [nlet]
        jmp     letters_preview
.nbs:   call    is_compose_key          ; 接著打下一個字: 先送出第一個
        jnc     push_key
        push    ax
        xor     ax, ax
        call    select
        pop     ax
        call    clear_list              ; 不理會剛帶出的聯想詞

        ; ---- 組字 ----
.compose:
        cmp     al, 27
        jne     .nesc2
        cmp     dword [zy], 0
        jne     reset_comp
        cmp     byte [nlet], 0
        jne     reset_comp
        jmp     push_key
.nesc2: cmp     al, 8
        jne     .dispatch
        cmp     dword [zy], 0
        je      .nbz
        mov     bx, 3                   ; 依序刪 聲調/韻母/介音/聲母
.bz:    cmp     byte [zy+bx], 0
        jne     .del
        dec     bx
        jns     .bz
.del:   mov     byte [zy+bx], 0
        jmp     zy_preview
.nbz:   cmp     byte [nlet], 0
        je      push_key
        dec     byte [nlet]
        cmp     byte [method], M_HEX
        jne     letters_preview
        mov     byte [sdirty], 1
        ret
.dispatch:
        test    al, al
        jz      push_key
        push    ax
        mov     bl, [method]
        cmp     bl, M_ZY
        jne     .d1
        call    compose_zy
        jmp     .dr
.d1:    cmp     bl, M_HEX
        jne     .d2
        call    compose_hex
        jmp     .dr
.d2:    cmp     bl, M_SYM
        je      .dn
        call    compose_letters
        jmp     .dr
.dn:    clc
.dr:    pop     ax
        jnc     .passthru
        ret

clear_if_assoc:
        cmp     byte [lmode], 3
        je      clear_list
        ret

; 熱鍵 (INT 9 只記錄掃描碼，在這裡套用)
apply_hotkey:
        cmp     byte [pending_hk], 0
        je      .done
        pushad
        mov     al, [pending_hk]
        mov     byte [pending_hk], 0
        cmp     al, 0x0B                ; Ctrl+Alt+0: 中文/原碼顯示
        jne     .m
        xor     byte [raw], 1
        mov     byte [force], 1
        jmp     .r
.m:     sub     al, 2                   ; Ctrl+Alt+1..5
        call    set_method
.r:     popad
.done:  ret

; ---- 狀態列 ----------------------------------------------------------------
; BL = 欄 (更新), BH = 屬性, AL = 字元
put_ch:
        push    di
        movzx   di, bl
        add     di, di
        mov     [sline+di], al
        mov     [sline+di+1], bh
        inc     bl
        pop     di
        ret

; AX = Big5
put_wide:
        push    ax
        mov     al, ah
        call    put_ch
        pop     ax
        jmp     put_ch

; AL = 標籤編號
put_label:
        pushad
        movzx   eax, al
        shl     eax, 3
        add     eax, [hdr+H_LABEL]
        mov     cx, 8
        mov     di, lbuf
        call    xms_read
        xor     si, si
.l:     mov     al, [lbuf+si]
        cmp     al, ' '
        je      .e
        movzx   di, bl
        add     di, di
        mov     [sline+di], al
        mov     [sline+di+1], bh
        inc     bl
        inc     si
        cmp     si, 8
        jb      .l
.e:     popad
        ret

build_status:
        pushad
        push    es
        push    cs
        pop     es
        mov     di, sline
        mov     cx, 80
        mov     ax, 0x7020
        rep     stosw
        pop     es

        mov     bx, 0x7000              ; BH=屬性 BL=欄
        mov     al, L_EN
        cmp     byte [cn], 0
        je      .ml
        mov     bh, 0x1F
        mov     al, [method]
        cmp     al, M_ZY
        jne     .ml
        cmp     byte [eten], 0
        je      .ml
        mov     al, L_ETEN
.ml:    call    put_label
        mov     bx, 0x7005
        mov     al, L_HALF
        add     al, [full]
        call    put_label

        mov     bx, 0x700A
        cmp     byte [lmode], 3
        jne     .nas
        mov     al, L_ASSOC
        call    put_label
        jmp     .cands
.nas:   cmp     byte [punct], 0
        je      .npu
        mov     al, '`'
        call    put_ch
        jmp     .cands
.npu:   cmp     byte [method], M_ZY
        jne     .nzy
        xor     si, si                  ; 聲母/介音/韻母/聲調
.zl:    movzx   eax, byte [zy+si]
        test    al, al
        jz      .zn
        movzx   dx, byte [cs:zy_base+si]
        add     ax, dx
        add     eax, eax
        add     eax, [hdr+H_BPMF]
        call    xms_word
        call    put_wide
.zn:    inc     si
        cmp     si, 4
        jb      .zl
        jmp     .cands
.nzy:   xor     si, si
.ll:    movzx   ax, byte [nlet]
        cmp     si, ax
        jae     .cands
        movzx   eax, byte [letr+si]
        cmp     byte [method], M_HEX
        jne     .root
        call    put_ch
        jmp     .ln
.root:  sub     eax, 'a'-1
        add     eax, eax
        add     eax, [hdr+H_ROOTS]
        call    xms_word
        call    put_wide
.ln:    inc     si
        jmp     .ll

.cands: cmp     byte [lmode], 0
        je      .page
        mov     bx, 0x7015
        xor     si, si
.cl:    cmp     si, [ncand]
        jae     .page
        mov     bh, 0x74                ; 數字: 紅
        mov     ax, si
        add     al, '1'
        call    put_ch
        mov     bh, 0x70
        mov     di, si
        add     di, di
        mov     ax, [cand+di]
        call    put_wide
        inc     bl
        inc     si
        jmp     .cl

.page:  cmp     byte [lmode], 0
        je      .title
        cmp     word [lcnt], 9
        jbe     .title
        mov     bx, 0x703B
        mov     ax, [lpage]
        inc     ax
        call    put_dec
        mov     al, '/'
        call    put_ch
        call    npages
        call    put_dec
.title: cmp     byte [raw], 0
        je      .t
        mov     bx, 0x7442
        mov     al, L_RAW
        call    put_label
.t:     mov     bx, 0x7147
        mov     al, L_TITLE
        call    put_label
        popad
        ret

zy_base db      0, 21, 24, 37           ; 各欄位在注音字形表的起點

put_dec:                                ; AX
        pushad
        mov     bp, bx
        xor     cx, cx
        mov     di, 10
.d:     xor     dx, dx
        div     di
        push    dx
        inc     cx
        test    ax, ax
        jnz     .d
        mov     bx, bp
.p:     pop     ax
        add     al, '0'
        call    put_ch
        loop    .p
        mov     [wbuf], bx
        popad
        mov     bx, [wbuf]
        ret
