#include "pic8259.h"

/*
 * Intel 8259A PIC — initialization and operational state machine.
 *
 * This is a register-accurate model sufficient for the ROM/BIOS
 * initialization sequence and any software that polls or manipulates
 * the interrupt mask.  Actual interrupt delivery is not modeled since
 * the CP/M-86 system on the iSBC 86/12 masks all interrupt levels.
 */

void pic8259_init(pic8259_t *pic)
{
    pic->init_state = PIC_READY;
    pic->icw1 = 0;
    pic->icw2 = 0;
    pic->icw3 = 0;
    pic->icw4 = 0;
    pic->imr = 0xFF;   /* all masked on power-up */
    pic->irr = 0;
    pic->isr = 0;
    pic->ocw3 = 0x0A;  /* default: read IRR */
}

void pic8259_write_port0(pic8259_t *pic, uint8_t value)
{
    /*
     * A write to port 0 with bit 4 set is ICW1, which restarts the
     * initialization sequence.
     */
    if (value & 0x10) {
        /* ICW1 */
        pic->icw1 = value;
        pic->imr = 0;
        pic->isr = 0;
        pic->irr = 0;
        pic->init_state = PIC_EXPECT_ICW2;
        return;
    }

    /* Operational command words on port 0. */
    if (value & 0x08) {
        /* OCW3: bit 3 = 1, bit 4 = 0 */
        pic->ocw3 = value;
    } else {
        /* OCW2: bit 3 = 0, bit 4 = 0 — EOI commands */
        /* We don't model interrupt delivery, so these are no-ops. */
    }
}

void pic8259_write_port1(pic8259_t *pic, uint8_t value)
{
    switch (pic->init_state) {
    case PIC_EXPECT_ICW2:
        pic->icw2 = value;
        /*
         * ICW3 is needed only if bit 1 of ICW1 is 0 (cascade mode).
         * The iSBC 86/12 sets ICW1 = 0x13 (bit 1 = 1 → single mode),
         * so ICW3 is skipped.
         */
        if (pic->icw1 & 0x02) {
            /* Single mode — skip ICW3. */
            if (pic->icw1 & 0x01)
                pic->init_state = PIC_EXPECT_ICW4;
            else
                pic->init_state = PIC_READY;
        } else {
            pic->init_state = PIC_EXPECT_ICW3;
        }
        break;

    case PIC_EXPECT_ICW3:
        pic->icw3 = value;
        if (pic->icw1 & 0x01)
            pic->init_state = PIC_EXPECT_ICW4;
        else
            pic->init_state = PIC_READY;
        break;

    case PIC_EXPECT_ICW4:
        pic->icw4 = value;
        pic->init_state = PIC_READY;
        break;

    case PIC_READY:
        /* OCW1: set the interrupt mask register. */
        pic->imr = value;
        break;
    }
}

uint8_t pic8259_read_port0(const pic8259_t *pic)
{
    /* OCW3 bit 1:0 selects what to read.
     * x0 = no change, 10 = read IRR, 11 = read ISR */
    if ((pic->ocw3 & 0x03) == 0x03)
        return pic->isr;
    return pic->irr;
}

uint8_t pic8259_read_port1(const pic8259_t *pic)
{
    return pic->imr;
}
