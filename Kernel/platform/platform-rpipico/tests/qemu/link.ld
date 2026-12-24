MEMORY { CODE (rx): ORIGIN = 0x10000000, LENGTH = 4M  RAM (rwx): ORIGIN = 0x38000000, LENGTH = 2M }
SECTIONS {
  .vectors : { KEEP(*(.vectors)) } > CODE
  .text : { *(.text*) *(.rodata*) } > CODE
  .data : { *(.data*) *(.bss*) *(COMMON) } > RAM
  /DISCARD/ : { *(.ARM.*) }
  __StackTop = ORIGIN(RAM) + LENGTH(RAM);
}
