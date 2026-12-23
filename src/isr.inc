; ---- isr.inc: 中斷處理 -----------------------------------------------------

; INT 08h: 約每 110ms 重畫一次變動的部分。重畫花掉 n 個 tick 就休息 4n 個，
; 慢速機器上畫面大量變動時，重畫最多佔用約三分之一的 CPU。
int08:
        pushf
        call    far [cs:old08]          ; 原處理常式 (含 EOI)
        inc     byte [cs:tick]
        test    byte [cs:tick], 1
        jnz     .out
        cmp     byte [cs:active], 0
        je      .out
        cmp     byte [cs:busy], 0
        jne     .out
        cmp     byte [cs:in08], 0
        jne     .out
        cmp     byte [cs:cool], 0
        je      .go
        dec     byte [cs:cool]          ; 單位: 兩個 tick
        jmp     .out
.go:    mov     byte [cs:in08], 1
        mov     [cs:i_ax], ax
        mov     [cs:i_ss], ss
        mov     [cs:i_sp], sp
        mov     ax, ss
        push    bx
        mov     bx, cs
        cmp     ax, bx
        pop     bx
        je      .same                   ; 已在常駐堆疊上 (INT 16h 等待中)
        mov     ax, cs
        mov     ss, ax
        mov     sp, stack_top
.same:  sti
        mov     al, [cs:tick]
        mov     [cs:t0], al
        call    refresh
        mov     al, [cs:tick]           ; 重畫期間經過的 tick 數
        sub     al, [cs:t0]
        cmp     al, 8
        jbe     .c
        mov     al, 8
.c:     add     al, al
        mov     [cs:cool], al
        cli
        mov     ss, [cs:i_ss]
        mov     sp, [cs:i_sp]
        mov     ax, [cs:i_ax]
        mov     byte [cs:in08], 0
.out:   iret

; INT 09h: Ctrl+Alt+0..5 熱鍵
int09:
        push    ax
        in      al, 0x60
        cmp     al, 2                   ; '1'
        jb      .chain
        cmp     al, 6                   ; '5'
        jbe     .num
        cmp     al, 0x0B                ; '0'
        jne     .chain
.num:   push    ds
        push    0x40
        pop     ds
        mov     ah, [0x17]
        pop     ds
        and     ah, 0x0C
        cmp     ah, 0x0C
        jne     .chain
        cmp     byte [cs:active], 0
        je      .chain
        mov     [cs:pending_hk], al
        in      al, 0x61                ; 回應鍵盤控制器
        mov     ah, al
        or      al, 0x80
        out     0x61, al
        mov     al, ah
        out     0x61, al
        mov     al, 0x20
        out     0x20, al
        pop     ax
        iret
.chain: pop     ax
        jmp     far [cs:old09]

; INT 10h: 只攔模式設定、字型載入、換頁；其餘由 BIOS 依 mode 3 處理
int10:
        test    ah, ah
        jz      .mode
        cmp     ax, 0x4F02
        je      .vesa
        cmp     byte [cs:active], 0
        je      .chain
        cmp     ah, 0x11
        je      .font
        cmp     ah, 0x05
        je      .page
.chain: jmp     far [cs:old10]
.font:  cmp     al, 0x30                ; 查詢字型資訊放行
        je      .chain
        iret                            ; 載入字型會破壞顯示記憶體
.page:  pushf
        call    far [cs:old10]
        call    set_start
        iret
.vesa:  mov     byte [cs:active], 0
        jmp     .chain
.mode:  push    ax
        and     al, 0x7F
        cmp     al, 2
        je      .ours
        cmp     al, 3
        je      .ours
        pop     ax
        mov     byte [cs:active], 0     ; 圖形模式: 讓出畫面
        jmp     .chain
.ours:  pop     ax
        call    set_mode
        mov     al, 0x30
        iret

; INT 16h: 鍵盤。按鍵先經過輸入法，再放進自己的佇列
int16:
        test    ah, 0xEE                ; 只處理 00/01/10/11
        jnz     .chain
        cmp     byte [cs:in16], 0
        jne     .chain
        cmp     byte [cs:active], 0
        jne     .go
        push    ax
        mov     al, [cs:qh]
        cmp     al, [cs:qt]
        pop     ax
        je      .chain
.go:    mov     byte [cs:in16], 1
        mov     [cs:k_func], ah
        mov     [cs:k_ss], ss
        mov     [cs:k_sp], sp
        cli
        push    cs
        pop     ss
        mov     sp, stack_top
        sti
        pushad
        push    ds
        push    es
        push    fs
        push    gs
        push    cs
        pop     ds
        cld
        call    k_service
        pop     gs
        pop     fs
        pop     es
        pop     ds
        popad
        cli
        mov     ss, [cs:k_ss]
        mov     sp, [cs:k_sp]
        mov     byte [cs:in16], 0
        sti
        test    byte [cs:k_func], 1
        jz      .read
        cmp     byte [cs:res_empty], 1  ; ZF=1: 沒有按鍵
        mov     ax, [cs:res_ax]
        retf    2
.read:  mov     ax, [cs:res_ax]
        iret
.chain: jmp     far [cs:old16]

k_service:
.loop:  mov     al, [qh]
        cmp     al, [qt]
        je      .empty
        movzx   bx, al
        add     bx, bx
        mov     ax, [queue+bx]
        test    byte [k_func], 0x10     ; 舊式呼叫不回傳 E0 前置碼
        jnz     .ext
        cmp     al, 0xE0
        jne     .ext
        test    ah, ah
        jz      .ext
        xor     al, al
.ext:   mov     [res_ax], ax
        mov     byte [res_empty], 0
        test    byte [k_func], 1
        jnz     .ret
        mov     al, [qh]
        inc     al
        and     al, 31
        mov     [qh], al
.ret:   ret
.empty: call    pump
        jc      .loop
        test    byte [k_func], 1
        jz      .wait
        mov     byte [res_empty], 1
        ret
.wait:  call    refresh                 ; 等鍵時立即更新畫面
        sti
        hlt
        jmp     .loop

; 若 BIOS 有按鍵就取一個交給輸入法。CF=1 表示有處理
pump:
        mov     byte [busy], 1          ; 切換輸入法時不可被重畫打斷
        call    apply_hotkey
        mov     byte [busy], 0
        mov     ah, [k_func]
        or      ah, 1
        pushf
        call    far [old16]
        jz      .none
        mov     ah, [k_func]
        and     ah, 0xFE
        pushf
        call    far [old16]
        mov     byte [busy], 1
        call    process
        mov     byte [busy], 0
        stc
        ret
.none:  clc
        ret

; INT 2Fh AH=D7h: AL=0 安裝檢查 (AL=FF, BX='MW', ES=常駐段)
;                 AL=1 立即重畫，回傳 BX=畫面起點 (plane 位移)
int2f:
        cmp     ah, 0xD7
        jne     .chain
        cmp     al, 0
        jne     .nq
        mov     al, 0xFF
        mov     bx, 'MW'
        push    cs
        pop     es
        iret
.nq:    cmp     al, 1
        jne     .done
        mov     byte [cs:force], 1
        call    refresh
        mov     bx, [cs:fb]
.done:  iret
.chain: jmp     far [cs:old2f]
