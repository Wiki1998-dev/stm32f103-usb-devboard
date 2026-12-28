/* STM32F103CB: 128 KB flash, 20 KB RAM */
ENTRY(Reset_Handler)

_stack_size = 3K;

MEMORY
{
  FLASH (rx)  : ORIGIN = 0x08000000, LENGTH = 128K
  RAM   (rwx) : ORIGIN = 0x20000000, LENGTH = 20K
}

SECTIONS
{
  .isr_vector :
  {
    KEEP(*(.isr_vector))
    . = ALIGN(0x100);
  } > FLASH

  /* Fixed address 0x08000100, filled in by tools/finalize_image.py */
  .image_header :
  {
    KEEP(*(.image_header))
  } > FLASH

  .text : ALIGN(4)
  {
    *(.text .text.*)
    *(.glue_7 .glue_7t .v4_bx)
    KEEP(*(.init)) KEEP(*(.fini))
  } > FLASH

  .rodata : ALIGN(4) { *(.rodata .rodata.*) } > FLASH
  .ARM.exidx : { *(.ARM.exidx* .ARM.extab*) } > FLASH

  /* The stack sits at the very bottom of RAM: an overflow runs into unmapped
     memory and faults instead of silently corrupting variables. */
  .stack (NOLOAD) : ALIGN(8)
  {
    _sstack = .;
    . = . + _stack_size;
    . = ALIGN(8);
    _estack = .;
  } > RAM

  /* Survives a reset, lost at power-off. Fixed address so that a newer
     firmware can still read the record of an older one. */
  .noinit (NOLOAD) : ALIGN(8)
  {
    KEEP(*(.noinit .noinit.*))
    . = ALIGN(4);
  } > RAM

  .data : ALIGN(4)
  {
    _sdata = .;
    *(.data .data.*)
    . = ALIGN(4);
    _edata = .;
  } > RAM AT > FLASH
  _sidata = LOADADDR(.data);

  .bss (NOLOAD) : ALIGN(4)
  {
    _sbss = .;
    *(.bss .bss.*) *(COMMON)
    . = ALIGN(4);
    _ebss = .;
  } > RAM

  _image_end = LOADADDR(.data) + SIZEOF(.data);
  _ram_end = ORIGIN(RAM) + LENGTH(RAM);

  .ARM.attributes 0 : { *(.ARM.attributes) }
}

ASSERT(ADDR(.image_header) == ORIGIN(FLASH) + 0x100, "image header moved")
ASSERT(_estack % 8 == 0, "initial stack pointer must be 8-byte aligned")
