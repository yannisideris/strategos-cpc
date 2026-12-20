; Strategos CPC - hardware layer (Gate Array, CRTC, PPI/PSG) and the 1-bit blitter
; Interrupt, keyboard and sound code as in Kastro CPC. All routines preserve IX and IY.

    MODULE hw
    SECTION code_user

    PUBLIC _hw_init, _crtc_base, _set_inks, _set_cfg, _get_r, _blit
    PUBLIC _vsync_count, _int_count, _keymap, _keylatch, _keyedge, _psg_shadow
    PUBLIC _bl_addr, _bl_src, _bl_w, _bl_h, _bl_pen
    EXTERN _sound_tick

; ---------------------------------------------------------------- init
_hw_init:
    di
    im 1
    ld l,2                  ; JP _isr at &0038 in the logic map (extra block 4)
    call _set_cfg
    call put_vec
    ld l,1                  ; and in the render map (base block 0)
    call _set_cfg
    call put_vec
    ld bc,0xF782            ; PPI: port A out, port C out, port B in
    out (c),c
    ld hl,_psg_shadow       ; silence: mixer all off, volumes 0
    ld (hl),0
    ld de,_psg_shadow+1
    ld bc,13
    ldir
    ld a,0x3F
    ld (_psg_shadow+7),a
    call psg_flush
    ei
    ret

; ---------------------------------------------------------------- interrupt (300 Hz)
_isr:
    push af
    push bc
    push de
    push hl
    push ix
    push iy
    ex af,af'
    push af
    exx
    push bc
    push de
    push hl
    ld hl,_int_count
    inc (hl)
    ld b,0xF5               ; vsync?
    in a,(c)
    rra
    jr nc,isr_done
    ld hl,_vsync_count
    inc (hl)
    call scan_keys
    call _sound_tick
    call psg_flush
isr_done:
    pop hl
    pop de
    pop bc
    exx
    pop af
    ex af,af'
    pop iy
    pop ix
    pop hl
    pop de
    pop bc
    pop af
    ei
    ret

scan_keys:
    ld bc,0xF40E            ; PSG register 14 (port A input)
    out (c),c
    ld bc,0xF6C0            ; latch register
    out (c),c
    ld bc,0xF600
    out (c),c
    ld bc,0xF792            ; PPI port A to input
    out (c),c
    ld hl,_keymap
    ld d,0x40               ; PSG read, keyboard line 0
    ld e,10
sk_loop:
    ld b,0xF6
    out (c),d
    ld b,0xF4
    in a,(c)
    ld c,a                  ; this scan (0 = pressed)
    cpl
    and (hl)                ; pressed now, released before: a new press
    ld (hl),c
    push hl
    push af
    ld a,c
    ld bc,10
    add hl,bc
    and (hl)                ; held at any time since the game last looked
    ld (hl),a
    add hl,bc
    pop af
    or (hl)                 ; new presses since the game last looked
    ld (hl),a
    pop hl
    inc hl
    inc d
    dec e
    jr nz,sk_loop
    ld bc,0xF782            ; port A back to output
    out (c),c
    ld bc,0xF600
    out (c),c
    ret

; write PSG registers 0..13 from the shadow copy
psg_flush:
    ld hl,_psg_shadow
    xor a
pf_loop:
    ld b,0xF4
    out (c),a               ; register number
    ld bc,0xF6C0
    out (c),c
    ld bc,0xF600
    out (c),c
    ld b,0xF4
    ld c,(hl)
    out (c),c               ; value
    ld bc,0xF680
    out (c),c
    ld bc,0xF600
    out (c),c
    inc hl
    inc a
    cp 14
    jr c,pf_loop
    ret

; ---------------------------------------------------------------- CRTC screen base (L = R12 value)
_crtc_base:
    ld bc,0xBC0C
    out (c),c
    ld b,0xBD
    out (c),l
    ld bc,0xBC0D
    out (c),c
    ld bc,0xBD00
    out (c),c
    ret

; ---------------------------------------------------------------- inks: HL -> 5 hardware colours (pens 0..3, border)
_set_inks:
    ld bc,0x7F00
si_loop:
    out (c),c               ; select pen
    ld a,(hl)
    or 0x40
    out (c),a
    inc hl
    inc c
    ld a,c
    cp 4
    jr c,si_loop
    ld c,0x10               ; border
    out (c),c
    ld a,(hl)
    or 0x40
    out (c),a
    ret

put_vec:
    ld a,0xC3
    ld (0x0038),a
    ld hl,_isr
    ld (0x0039),hl
    ret

; ---------------------------------------------------------------- RAM configuration (L = 0..7)
_set_cfg:
    ld a,l
    or 0xC0
    ld b,0x7F
    out (c),a
    ret

; ---------------------------------------------------------------- R register (refresh counter): entropy for the dice
_get_r:
    ld a,r
    ld l,a
    ret

; ================================================================ render bank
    SECTION code_render
    defc TEXT_LUT = 0x3A00     ; 6 pages (top of the render bank)
    PUBLIC TEXT_LUT

; ---------------------------------------------------------------- 1-bit bitmap -> screen, one pen on pen 0
; _bl_addr: screen address of the top-left byte (x a multiple of 4 pixels), _bl_src: bitmap,
; _bl_w: source bytes per row (8 pixels each = 2 screen bytes), _bl_h: rows, _bl_pen: 0..3
; Two pages per pen 1-3: bitmap byte -> its left 4 pixels, its right 4 pixels. Pen 0 clears.
_blit:
    ld a,(_bl_h)
    or a
    ret z
    push ix
    ld ixh,a                ; rows
    ld hl,(_bl_addr)
    ld a,(_bl_pen)
    or a
    jr z,bl_clear
    add a,a
    add a,TEXT_LUT / 256 - 2
    ld b,a                  ; this pen's table: left halves, then right halves on the next page
    ld de,(_bl_src)
bl_row:
    push hl
    ld a,(_bl_w)
    ld ixl,a
bl_col:
    ld a,(de)
    inc de
    ld c,a
    ld a,(bc)
    ld (hl),a               ; left 4 pixels
    inc hl
    inc b
    ld a,(bc)
    ld (hl),a               ; right 4 pixels
    inc hl
    dec b
    dec ixl
    jr nz,bl_col
    pop hl
    call bl_down
    dec ixh
    jr nz,bl_row
    pop ix
    ret
bl_clear:                   ; background: plain zeros, the source is not read
    push hl
    ld a,(_bl_w)
    ld b,a
    xor a
bl_zero:
    ld (hl),a
    inc hl
    ld (hl),a
    inc hl
    djnz bl_zero
    pop hl
    call bl_down
    dec ixh
    jr nz,bl_clear
    pop ix
    ret
bl_down:                    ; next scan line
    ld a,h
    add a,8
    ld h,a
    and 0x38
    ret nz
    ld a,l
    add a,0x50
    ld l,a
    ld a,h
    adc a,0xC0
    ld h,a
    ret


    SECTION bss_user
_vsync_count:   defs 1
_int_count:     defs 1
_keymap:        defs 10
_keylatch:      defs 10
_keyedge:       defs 10
_psg_shadow:    defs 14
_bl_addr:       defs 2
_bl_src:        defs 2
_bl_w:          defs 1
_bl_h:          defs 1
_bl_pen:        defs 1
