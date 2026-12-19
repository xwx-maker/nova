/* NOVAX9-Port v6.0 Linker Script (Tier 1 + Tier 2)
 * Compatible with hoangphi01/novax9 flashed SD loader at 0x047e0000:
 *   - Loader reads A:\GX9LDR.BIN into RAM at 0x04758000
 *   - Validates 12-byte GXLD header: { "GXLD", file_size, entry_offset }
 *   - Jumps to 0x04758000 + entry_offset (0x0475800c | 1 = 0x0475800d Thumb)
 *
 * Hard memory ceiling: __bss_end MUST stay below 0x047df000 so the flashed
 * loader at 0x047e0000 and postboot1 at 0x047f0000 are NEVER touched.
 */
ENTRY(gx9_novax9_entry)

SECTIONS
{
    . = 0x04758000;
    __image_start = .;

    .gxld_hdr : {
        KEEP(*(.gxld_hdr))
    }

    .text.sd_entry : {
        KEEP(*(.text.sd_entry))
    }

    .text : {
        KEEP(*(.text.entry))
        *(.text*)
        *(.rodata*)
    }

    . = ALIGN(4);
    .data : {
        *(.data*)
    }

    . = ALIGN(4);
    __image_end = .;
    __image_size = __image_end - __image_start;

    .bss (NOLOAD) : {
        __bss_start = .;
        *(.bss*)
        *(COMMON)
        . = ALIGN(8);
        *(.stacks)
        . = ALIGN(4);
        __bss_end = .;
    }

    /DISCARD/ : {
        *(.ARM.exidx*)
        *(.ARM.extab*)
        *(.comment*)
        *(.note*)
    }
}

ASSERT(ADDR(.gxld_hdr) == 0x04758000, "GXLD header must be at 0x04758000");
ASSERT(ADDR(.text.sd_entry) == 0x0475800c, "Entry stub must be at +0x0C (0x0475800c)");
ASSERT((__image_end - __image_start) <= 0x38000, "GX9LDR.BIN exceeds 224 KiB safe loader cap");
ASSERT(__bss_end < 0x047df000, "Payload + BSS collides with 0x047e0000 flash loader!");
