ENTRY(mulai)
SECTIONS { . = 0x20000000; .text : { *(.text*) *(.rodata*) *(.data*) } .bss : { *(.bss*) *(COMMON) } }
