/* See COPYING.txt for license details. */

ENTRY(app_main)
SECTIONS
{
    .text : { . = ALIGN(4); *(.text) *(.text.*) *(.glue_7) *(.glue_7t) . = ALIGN(4); }
    .rodata : { . = ALIGN(4); *(.rodata) *(.rodata.*) . = ALIGN(4); }
    .m1meta : { . = ALIGN(4); KEEP(*(.m1meta)) . = ALIGN(4); }
    .data : { . = ALIGN(4); *(.data) *(.data.*) . = ALIGN(4); }
    .bss : { . = ALIGN(4); *(.bss) *(.bss.*) *(COMMON) . = ALIGN(4); }
    .ARM.exidx : { *(.ARM.exidx*) }
    .ARM.extab : { *(.ARM.extab*) }
    /DISCARD/ : { *(.comment) *(.note*) *(.debug*) *(.ARM.attributes) }
}
