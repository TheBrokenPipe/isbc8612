#include "pit8253.h"

void pit8253_init(pit8253_t *pit)
{
    int i;
    for (i = 0; i < 3; i++) {
        pit->ch[i].count = 0;
        pit->ch[i].latch = 0;
        pit->ch[i].mode = 0;
        pit->ch[i].bcd = 0;
        pit->ch[i].rw_mode = 0;
        pit->ch[i].write_phase = 0;
        pit->ch[i].read_phase = 0;
        pit->ch[i].latched = 0;
    }
}

void pit8253_write_command(pit8253_t *pit, uint8_t value)
{
    int sc = (value >> 6) & 0x03;
    int rw = (value >> 4) & 0x03;

    /* SC=3 is read-back on the 8254, illegal on 8253 — ignore. */
    if (sc > 2)
        return;

    if (rw == 0) {
        /* Counter latch command: snapshot the current count for reading. */
        if (!pit->ch[sc].latched) {
            pit->ch[sc].latch = pit->ch[sc].count;
            pit->ch[sc].latched = 1;
            pit->ch[sc].read_phase = 0;
        }
        return;
    }

    /* Program the channel's mode. */
    pit->ch[sc].rw_mode = (uint8_t) rw;
    pit->ch[sc].mode = (uint8_t) ((value >> 1) & 0x07);
    pit->ch[sc].bcd = value & 0x01;
    pit->ch[sc].write_phase = 0;
    pit->ch[sc].read_phase = 0;
    pit->ch[sc].latched = 0;
}

void pit8253_write_count(pit8253_t *pit, int channel, uint8_t value)
{
    pit8253_channel_t *ch;

    if (channel < 0 || channel > 2)
        return;
    ch = &pit->ch[channel];

    switch (ch->rw_mode) {
    case 1: /* low byte only */
        ch->count = value;
        break;
    case 2: /* high byte only */
        ch->count = (uint16_t)(value << 8);
        break;
    case 3: /* low then high */
        if (ch->write_phase == 0) {
            ch->count = (uint16_t)((ch->count & 0xFF00) | value);
            ch->write_phase = 1;
        } else {
            ch->count = (uint16_t)((ch->count & 0x00FF) | (value << 8));
            ch->write_phase = 0;
        }
        break;
    default:
        break;
    }
}

uint8_t pit8253_read_count(pit8253_t *pit, int channel)
{
    pit8253_channel_t *ch;
    uint16_t value;

    if (channel < 0 || channel > 2)
        return 0;
    ch = &pit->ch[channel];

    /* If the count has been latched, read from the latch. */
    value = ch->latched ? ch->latch : ch->count;

    switch (ch->rw_mode) {
    case 1: /* low byte only */
        if (ch->latched)
            ch->latched = 0;
        return (uint8_t)(value & 0xFF);
    case 2: /* high byte only */
        if (ch->latched)
            ch->latched = 0;
        return (uint8_t)(value >> 8);
    case 3: /* low then high */
        if (ch->read_phase == 0) {
            ch->read_phase = 1;
            return (uint8_t)(value & 0xFF);
        } else {
            ch->read_phase = 0;
            if (ch->latched)
                ch->latched = 0;
            return (uint8_t)(value >> 8);
        }
    default:
        return 0;
    }
}
