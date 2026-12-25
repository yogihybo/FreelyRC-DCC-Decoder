/* AT32F421 behind the AM32 bootloader (first 4K).
 * 0x08007C00 is AM32's settings page: the bootloader will not start the
 * application unless its first byte is 0x01, so it is never touched here. */
ENTRY(Reset_Handler)
_estack = 0x20003C00; /* old AM32 bootloaders fault with the stack at 16K */

MEMORY
{
    FLASH (rx) : ORIGIN = 0x08001000, LENGTH = 24K
    /* CV pages: 0x08007000 and 0x08007400 */
    NAME (r)   : ORIGIN = 0x08007BE0, LENGTH = 32
    RAM (rwx)  : ORIGIN = 0x20000000, LENGTH = 15K
}

SECTIONS
{
    .isr_vector : { KEEP(*(.isr_vector)) } >FLASH
    .text : { *(.text*) *(.rodata*) . = ALIGN(4); } >FLASH
    .ARM.exidx : { *(.ARM.exidx*) } >FLASH
    .init_array : {
        PROVIDE_HIDDEN(__preinit_array_start = .);
        PROVIDE_HIDDEN(__preinit_array_end = .);
        PROVIDE_HIDDEN(__init_array_start = .);
        KEEP(*(.init_array*))
        PROVIDE_HIDDEN(__init_array_end = .);
    } >FLASH
    .file_name : { KEEP(*(.file_name)) } >NAME
    _sidata = LOADADDR(.data);
    .data : { . = ALIGN(4); _sdata = .; *(.data*) . = ALIGN(4); _edata = .; } >RAM AT>FLASH
    .bss (NOLOAD) : { . = ALIGN(4); _sbss = .; *(.bss*) *(COMMON) . = ALIGN(4); _ebss = .; } >RAM
    ASSERT(_ebss + 2K <= _estack, "Not enough RAM left for the stack")
}
