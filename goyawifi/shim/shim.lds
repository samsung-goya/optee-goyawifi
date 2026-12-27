ENTRY(_start)
SECTIONS
{
	. = 0;
	.text : { *(.head) *(.text*) }
	/DISCARD/ : { *(.ARM.exidx*) *(.ARM.extab*) *(.comment) *(.note*) *(.ARM.attributes) }
	/* Anything here would need relocation. */
	.data : { *(.data*) *(.rodata*) *(.bss*) *(.got*) }
	ASSERT(SIZEOF(.data) == 0, "shim must not have data or constant tables")
}
