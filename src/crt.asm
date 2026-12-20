; Strategos CPC - startup and memory map (Amstrad CPC 6128, 128K)
;
; Gate Array RAM configurations used:
;   C1  &0000 base 0 (RENDER)  &4000 base 1 (screen B)  &8000 base 2  &C000 extra 7 (SHARED)
;   C3  &0000 base 0 (RENDER)  &4000 base 3 (screen A)  &8000 base 2  &C000 extra 7 (SHARED)
;   C2  &0000-&BFFF extra 4,5,6 (LOGIC)                                &C000 extra 7 (SHARED)
; The CRTC always shows base RAM: R12=&30 -> base 3 (screen A), R12=&10 -> base 1 (screen B).
; So the back buffer is always at &4000 while drawing.
;
; Loading (STRATEGO.BAS): the BASIC loader puts SHARED into block 7 and LOGIC into blocks 4-6
; through the &4000 window, loads RENDER at &4000 (base 1) and calls &4000: the boot stub in
; front of RENDER copies it down to &0000, selects C1 and jumps to __Start at &C000.

    MODULE crt
    PUBLIC __Start
    EXTERN _main

    SECTION CODE
    org 0xC000

__Start:
    di
    ld sp,0                 ; stack grows down from &FFFF (block 7)
    ld bc,0x7F8D            ; mode 1, upper and lower ROM off
    out (c),c
    call _main
    di
    halt

    section code_crt_init
    section code_crt_main
    section code_crt_exit
    section code_crt_common
    section code_driver
    section code_font
    section code_clib
    include "clib_code.inc"
    section code_lib
    section code_l_sdcc
    section code_math
    section code_compiler
    section code_home
    section code_user
    section rodata_align_256
    align 256
    section rodata_align_2
    align 2
    section rodata_driver
    section rodata_font
    section rodata_clib
    include "clib_rodata.inc"
    section rodata_lib
    section rodata_compiler
    section rodata_user
    section smc_clib
    section smc_lib
    section smc_compiler
    section smc_user
    section data_crt
    section data_driver
    section data_font
    section data_clib
    include "clib_data.inc"
    section data_lib
    section data_compiler
    section data_user
    section bss_crt
    section bss_driver
    section bss_font
    section bss_clib
    include "clib_bss.inc"
    section bss_lib
    section bss_compiler
    section bss_user
    SECTION CODE_END

; ---------------------------------------------------------------- RENDER (base block 0)
    SECTION RENDER
    org 0x0000
boot:                       ; runs at &4000 straight after loading, firmware still in place
    di
    ld hl,0x4000
    ld de,0x0000
    ld bc,0x4000
    ldir                    ; this bank to &0000 (the stub keeps running from &4000)
    ld bc,0x7F8D
    out (c),c               ; mode 1, both ROMs off: on a real machine BASIC's ROM still covers &C000
    ld c,0xC1
    out (c),c               ; extra block 7 at &C000
    jp __Start
    defs 0x40 - ASMPC       ; restart vectors
    section code_render
    section rodata_render
    section data_render
    section bss_render
    SECTION RENDER_END

; ---------------------------------------------------------------- LOGIC (extra blocks 4-6)
    SECTION LOGIC
    org 0x0000
    defs 0x40               ; restart vectors
    section code_logic
    section rodata_logic
    section data_logic
    section bss_logic
    SECTION LOGIC_END
