#include "fdc204.h"

#include "machine.h"

#include <stdio.h>
#include <string.h>

#define FDC_BASE 0xA0
#define FLOPPY_TRACKS 77
#define FLOPPY_SECTORS_PER_TRACK 26
#define FLOPPY_SECTOR_SIZE 128

enum {
    FDC_CMD_SCAN_DATA = 0x00,
    FDC_CMD_SCAN_DATA_DELETED = 0x04,
    FDC_CMD_WRITE_DATA = 0x0A,
    FDC_CMD_WRITE_DATA_SPECIAL = 0x0B,
    FDC_CMD_WRITE_DELETED = 0x0E,
    FDC_CMD_WRITE_DELETED_SPECIAL = 0x0F,
    FDC_CMD_READ_DATA = 0x12,
    FDC_CMD_READ_DATA_SPECIAL = 0x13,
    FDC_CMD_READ_DATA_DELETED = 0x16,
    FDC_CMD_READ_DATA_DELETED_SPECIAL = 0x17,
    FDC_CMD_VERIFY_DATA = 0x1E,
    FDC_CMD_VERIFY_DATA_SPECIAL = 0x1F,
    FDC_CMD_FORMAT_TRACK = 0x23,
    FDC_CMD_SEEK = 0x29,
    FDC_CMD_READ_DRIVE_STATUS = 0x2C,
    FDC_CMD_WRITE_SPECIAL_REGISTER = 0x3A,
    FDC_CMD_READ_SPECIAL_REGISTER = 0x3D,
    FDC_CMD_SPECIFY = 0x35
};

static int fdc_drive_for_command(uint8_t command)
{
    return (command & 0xC0) == 0x80 ? 1 : 0;
}

static uint8_t fdc_base_command(uint8_t command)
{
    return command & 0x3F;
}

static long floppy_offset_for(int track, int sector)
{
    return (long) (track * FLOPPY_SECTORS_PER_TRACK + (sector - 1)) * FLOPPY_SECTOR_SIZE;
}

static int drive_ready(const isbc_machine_t *m, int drive)
{
    return drive >= 0 && drive < 2 && m->floppy[drive].fp != NULL;
}

static uint8_t make_drive_input_bits(const isbc_machine_t *m, int drive)
{
    uint8_t value = 0x80;

    if (m->fdc.ready_latch[1])
        value |= 0x40;
    if (m->floppy[drive].read_only)
        value |= 0x08;
    if (m->fdc.ready_latch[0])
        value |= 0x04;
    if (m->fdc.current_track[drive] == 0)
        value |= 0x02;
    return value;
}

static uint8_t special_register_read(const isbc_machine_t *m, int drive, uint8_t reg)
{
    switch (reg) {
    case 0x06: return m->fdc.scan_sector_number;
    case 0x10: return m->fdc.bad_track[0][0];
    case 0x11: return m->fdc.bad_track[0][1];
    case 0x12: return m->fdc.current_track[0];
    case 0x13: return m->fdc.scan_byte_count;
    case 0x14: return m->fdc.scan_block_count;
    case 0x17: return m->fdc.mode_register;
    case 0x18: return m->fdc.bad_track[1][0];
    case 0x19: return m->fdc.bad_track[1][1];
    case 0x1A: return m->fdc.current_track[1];
    case 0x22: return make_drive_input_bits(m, drive);
    case 0x23: return m->fdc.output_port;
    default: return 0x00;
    }
}

static void special_register_write(isbc_fdc204_t *fdc, uint8_t reg, uint8_t value)
{
    switch (reg) {
    case 0x06:
        fdc->scan_sector_number = value;
        break;
    case 0x10:
        fdc->bad_track[0][0] = value;
        break;
    case 0x11:
        fdc->bad_track[0][1] = value;
        break;
    case 0x12:
        fdc->current_track[0] = value;
        break;
    case 0x13:
        fdc->scan_byte_count = value;
        break;
    case 0x14:
        fdc->scan_block_count = value;
        break;
    case 0x17:
        fdc->mode_register = value;
        break;
    case 0x18:
        fdc->bad_track[1][0] = value;
        break;
    case 0x19:
        fdc->bad_track[1][1] = value;
        break;
    case 0x1A:
        fdc->current_track[1] = value;
        break;
    case 0x22:
        break;
    case 0x23:
        fdc->output_port = value;
        break;
    default:
        break;
    }
}

static int decode_sector_count(uint8_t base, const uint8_t *params, int *count)
{
    switch (base) {
    case FDC_CMD_WRITE_DATA:
    case FDC_CMD_WRITE_DELETED:
    case FDC_CMD_READ_DATA:
    case FDC_CMD_READ_DATA_DELETED:
    case FDC_CMD_VERIFY_DATA:
        *count = 1;
        return 1;
    case FDC_CMD_WRITE_DATA_SPECIAL:
    case FDC_CMD_WRITE_DELETED_SPECIAL:
    case FDC_CMD_READ_DATA_SPECIAL:
    case FDC_CMD_READ_DATA_DELETED_SPECIAL:
    case FDC_CMD_VERIFY_DATA_SPECIAL:
        if ((params[2] & 0xE0) != 0x00)
            return 0;
        *count = params[2] & 0x1F;
        if (*count == 0)
            *count = 1;
        return 1;
    default:
        return 0;
    }
}

static uint8_t validate_transfer(isbc_machine_t *m, int drive, int track, int sector, int count, int is_write)
{
    uint32_t linear = ((uint32_t) m->fdc.dma_segment << 4) + m->fdc.dma_offset;
    size_t len = (size_t) count * FLOPPY_SECTOR_SIZE;

    if (!drive_ready(m, drive))
        return 0x10;
    if (track < 0 || track >= FLOPPY_TRACKS)
        return 0x18;
    if (sector < 1 || sector > FLOPPY_SECTORS_PER_TRACK)
        return 0x18;
    if (count < 1 || sector + count - 1 > FLOPPY_SECTORS_PER_TRACK)
        return 0x18;
    if (linear + len > m->memory.ram_size)
        return 0x18;
    if (is_write && m->floppy[drive].read_only)
        return 0x12;
    return 0x00;
}

static void advance_dma(isbc_fdc204_t *fdc, size_t len)
{
    uint32_t linear = ((uint32_t) fdc->dma_segment << 4) + fdc->dma_offset;
    linear += (uint32_t) len;
    fdc->dma_segment = (uint16_t) (linear >> 4);
    fdc->dma_offset = (uint16_t) (linear & 0x0F);
}

static uint8_t transfer_dma(isbc_machine_t *m, int drive, int track, int sector, int count, int is_write)
{
    isbc_fdc204_t *fdc = &m->fdc;
    uint32_t linear = ((uint32_t) fdc->dma_segment << 4) + fdc->dma_offset;
    size_t len = (size_t) count * FLOPPY_SECTOR_SIZE;
    size_t rc;
    uint8_t result = validate_transfer(m, drive, track, sector, count, is_write);

    if (result)
        return result;

    if (m->cfg.trace_fdc) {
        fprintf(stderr, "fdc %s drive=%d track=%d sector=%d count=%d dma=%04x:%04x\n",
            is_write ? "write" : "read", drive, track, sector, count,
            fdc->dma_segment, fdc->dma_offset);
    }

    if (fseek(m->floppy[drive].fp, floppy_offset_for(track, sector), SEEK_SET) != 0)
        return 0x18;

    if (is_write)
        rc = fwrite(m->memory.ram + linear, 1, len, m->floppy[drive].fp);
    else
        rc = fread(m->memory.ram + linear, 1, len, m->floppy[drive].fp);

    if (rc != len)
        return 0x18;

    if (is_write)
        fflush(m->floppy[drive].fp);

    if (m->cfg.trace_fdc && !is_write && count == 1) {
        size_t i;
        fprintf(stderr, "fdc dma data");
        for (i = 0; i < 16 && i < len; i++)
            fprintf(stderr, " %02x", m->memory.ram[linear + i]);
        fprintf(stderr, "\n");
    }

    advance_dma(fdc, len);
    return 0x00;
}

static uint8_t verify_transfer(isbc_machine_t *m, int drive, int track, int sector, int count)
{
    uint8_t result = validate_transfer(m, drive, track, sector, count, 0);

    if (result)
        return result;
    if (fseek(m->floppy[drive].fp, floppy_offset_for(track, sector), SEEK_SET) != 0)
        return 0x18;
    return 0x00;
}

void isbc_fdc204_init(isbc_fdc204_t *fdc)
{
    memset(fdc, 0, sizeof(*fdc));
    fdc->bad_track[0][0] = 0xFF;
    fdc->bad_track[0][1] = 0xFF;
    fdc->bad_track[1][0] = 0xFF;
    fdc->bad_track[1][1] = 0xFF;
    fdc->scan_byte_count = 0x80;
}

void isbc_fdc204_reset(isbc_fdc204_t *fdc)
{
    uint8_t current_track[2];
    uint8_t ready_latch[2];
    uint8_t drive_characteristics[3];
    uint8_t bad_track[2][2];
    uint8_t mode_register;
    uint8_t output_port;

    memcpy(current_track, fdc->current_track, sizeof(current_track));
    memcpy(ready_latch, fdc->ready_latch, sizeof(ready_latch));
    memcpy(drive_characteristics, fdc->drive_characteristics, sizeof(drive_characteristics));
    memcpy(bad_track, fdc->bad_track, sizeof(bad_track));
    mode_register = fdc->mode_register;
    output_port = fdc->output_port;

    memset(fdc, 0, sizeof(*fdc));

    memcpy(fdc->current_track, current_track, sizeof(fdc->current_track));
    memcpy(fdc->ready_latch, ready_latch, sizeof(fdc->ready_latch));
    memcpy(fdc->drive_characteristics, drive_characteristics, sizeof(fdc->drive_characteristics));
    memcpy(fdc->bad_track, bad_track, sizeof(fdc->bad_track));
    fdc->mode_register = mode_register;
    fdc->output_port = output_port;
    fdc->scan_byte_count = 0x80;
}

static uint8_t read_status_result(isbc_machine_t *m)
{
    int drive = fdc_drive_for_command(m->fdc.command);

    m->fdc.ready_latch[0] = drive_ready(m, 0) ? 1 : 0;
    m->fdc.ready_latch[1] = drive_ready(m, 1) ? 1 : 0;
    return make_drive_input_bits(m, drive);
}

static uint8_t expected_param_count(uint8_t command)
{
    switch (fdc_base_command(command)) {
    case FDC_CMD_SCAN_DATA: return 5;
    case FDC_CMD_SCAN_DATA_DELETED: return 5;
    case FDC_CMD_WRITE_DATA: return 2;
    case FDC_CMD_WRITE_DATA_SPECIAL: return 3;
    case FDC_CMD_WRITE_DELETED: return 2;
    case FDC_CMD_WRITE_DELETED_SPECIAL: return 3;
    case FDC_CMD_READ_DATA: return 2;
    case FDC_CMD_READ_DATA_SPECIAL: return 3;
    case FDC_CMD_READ_DATA_DELETED: return 2;
    case FDC_CMD_READ_DATA_DELETED_SPECIAL: return 3;
    case FDC_CMD_VERIFY_DATA: return 2;
    case FDC_CMD_VERIFY_DATA_SPECIAL: return 3;
    case FDC_CMD_FORMAT_TRACK: return 5;
    case FDC_CMD_SEEK: return 1;
    case FDC_CMD_SPECIFY: return 4;
    case FDC_CMD_READ_DRIVE_STATUS: return 0;
    case FDC_CMD_WRITE_SPECIAL_REGISTER: return 2;
    case FDC_CMD_READ_SPECIAL_REGISTER: return 1;
    default: return 0;
    }
}

static uint8_t command_result_ready_status(uint8_t base)
{
    switch (base) {
    case FDC_CMD_SCAN_DATA:
    case FDC_CMD_SCAN_DATA_DELETED:
    case FDC_CMD_WRITE_DATA:
    case FDC_CMD_WRITE_DATA_SPECIAL:
    case FDC_CMD_WRITE_DELETED:
    case FDC_CMD_WRITE_DELETED_SPECIAL:
    case FDC_CMD_READ_DATA:
    case FDC_CMD_READ_DATA_SPECIAL:
    case FDC_CMD_READ_DATA_DELETED:
    case FDC_CMD_READ_DATA_DELETED_SPECIAL:
    case FDC_CMD_VERIFY_DATA:
    case FDC_CMD_VERIFY_DATA_SPECIAL:
    case FDC_CMD_FORMAT_TRACK:
    case FDC_CMD_SEEK:
        return 0x08;
    default:
        return 0x00;
    }
}

static void complete(isbc_machine_t *m, uint8_t result)
{
    uint8_t base = fdc_base_command(m->fdc.command);

    m->fdc.result = result;
    m->fdc.status = command_result_ready_status(base);
    m->io_ports[FDC_BASE + 0] = m->fdc.status;
    m->io_ports[FDC_BASE + 1] = m->fdc.result;
}

static void execute_command(isbc_machine_t *m)
{
    uint8_t base = fdc_base_command(m->fdc.command);
    int drive = fdc_drive_for_command(m->fdc.command);
    uint8_t result = 0x18;
    int count = 1;

    m->fdc.ready_latch[0] = drive_ready(m, 0) ? 1 : 0;
    m->fdc.ready_latch[1] = drive_ready(m, 1) ? 1 : 0;

    switch (base) {
    case FDC_CMD_WRITE_DATA:
    case FDC_CMD_WRITE_DATA_SPECIAL:
    case FDC_CMD_WRITE_DELETED:
    case FDC_CMD_WRITE_DELETED_SPECIAL:
        if (decode_sector_count(base, m->fdc.params, &count)) {
            result = transfer_dma(m, drive, m->fdc.params[0], m->fdc.params[1], count, 1);
            if (!result)
                m->fdc.current_track[drive] = m->fdc.params[0];
        }
        break;
    case FDC_CMD_READ_DATA:
    case FDC_CMD_READ_DATA_SPECIAL:
    case FDC_CMD_READ_DATA_DELETED:
    case FDC_CMD_READ_DATA_DELETED_SPECIAL:
        if (decode_sector_count(base, m->fdc.params, &count)) {
            result = transfer_dma(m, drive, m->fdc.params[0], m->fdc.params[1], count, 0);
            if (!result)
                m->fdc.current_track[drive] = m->fdc.params[0];
        }
        break;
    case FDC_CMD_VERIFY_DATA:
    case FDC_CMD_VERIFY_DATA_SPECIAL:
        if (decode_sector_count(base, m->fdc.params, &count)) {
            result = verify_transfer(m, drive, m->fdc.params[0], m->fdc.params[1], count);
            if (!result)
                m->fdc.current_track[drive] = m->fdc.params[0];
        }
        break;
    case FDC_CMD_SEEK:
        if (!drive_ready(m, drive))
            result = 0x10;
        else if (m->fdc.params[0] >= FLOPPY_TRACKS)
            result = 0x14;
        else {
            m->fdc.current_track[drive] = m->fdc.params[0];
            result = 0x00;
        }
        break;
    case FDC_CMD_SPECIFY:
        switch (m->fdc.params[0]) {
        case 0x0D:
            memcpy(m->fdc.drive_characteristics, &m->fdc.params[1], 3);
            result = 0x00;
            break;
        case 0x10:
            m->fdc.bad_track[0][0] = m->fdc.params[1];
            m->fdc.bad_track[0][1] = m->fdc.params[2];
            if (m->fdc.params[3] != 0xFF)
                m->fdc.current_track[0] = m->fdc.params[3];
            result = 0x00;
            break;
        case 0x18:
            m->fdc.bad_track[1][0] = m->fdc.params[1];
            m->fdc.bad_track[1][1] = m->fdc.params[2];
            if (m->fdc.params[3] != 0xFF)
                m->fdc.current_track[1] = m->fdc.params[3];
            result = 0x00;
            break;
        default:
            result = 0x18;
            break;
        }
        break;
    case FDC_CMD_READ_DRIVE_STATUS:
        result = read_status_result(m);
        break;
    case FDC_CMD_WRITE_SPECIAL_REGISTER:
        special_register_write(&m->fdc, m->fdc.params[0], m->fdc.params[1]);
        result = 0x00;
        break;
    case FDC_CMD_READ_SPECIAL_REGISTER:
        result = special_register_read(m, drive, m->fdc.params[0]);
        break;
    case FDC_CMD_FORMAT_TRACK:
    case FDC_CMD_SCAN_DATA:
    case FDC_CMD_SCAN_DATA_DELETED:
        result = 0x18;
        break;
    default:
        result = 0x18;
        break;
    }

    if (m->cfg.trace_fdc) {
        fprintf(stderr, "fdc @ %04x:%04x ax=%04x bx=%04x cx=%04x dx=%04x si=%04x di=%04x cmd=%02x base=%02x p=[%02x %02x %02x %02x] -> %02x\n",
            m->cpu.regs.cs, m->cpu.regs.ip,
            m->cpu.regs.ax, m->cpu.regs.bx, m->cpu.regs.cx, m->cpu.regs.dx,
            m->cpu.regs.si, m->cpu.regs.di,
            m->fdc.command, base,
            m->fdc.params[0], m->fdc.params[1], m->fdc.params[2], m->fdc.params[3],
            result);
    }
    complete(m, result);
}

static uint8_t read_word_port(uint16_t value, uint8_t *phase)
{
    uint8_t out = (uint8_t) ((*phase & 1) ? (value >> 8) : (value & 0xFF));
    *phase ^= 1;
    return out;
}

uint8_t isbc_fdc204_read(struct isbc_machine *m, uint16_t port)
{
    switch (port - FDC_BASE) {
    case 0:
        return m->fdc.status;
    case 1: {
        uint8_t result = m->fdc.result;
        m->fdc.status &= (uint8_t) ~0x08;
        m->io_ports[FDC_BASE + 0] = m->fdc.status;
        return result;
    }
    case 4:
        return read_word_port(m->fdc.dma_offset, &m->fdc.dma_addr_phase);
    case 5:
        return read_word_port(m->fdc.dma_control, &m->fdc.dma_control_phase);
    case 6:
        return read_word_port(m->fdc.dma_scan_control, &m->fdc.dma_scan_control_phase);
    case 7:
        return read_word_port(m->fdc.dma_scan_offset, &m->fdc.dma_scan_addr_phase);
    case 8:
        return m->fdc.dma_status;
    case 9:
        return m->fdc.selected_fdc;
    case 0x0A:
        return read_word_port(m->fdc.dma_segment, &m->fdc.dma_segment_phase);
    default:
        return 0;
    }
}

void isbc_fdc204_write(struct isbc_machine *m, uint16_t port, uint8_t value)
{
    isbc_fdc204_t *fdc = &m->fdc;

    switch (port - FDC_BASE) {
    case 0:
        fdc->command = value;
        fdc->received_params = 0;
        fdc->expected_params = expected_param_count(value);
        fdc->status = 0x80;
        m->io_ports[FDC_BASE + 0] = fdc->status;
        if (!fdc->expected_params)
            execute_command(m);
        break;
    case 1:
        if (fdc->received_params < sizeof(fdc->params))
            fdc->params[fdc->received_params++] = value;
        if (fdc->received_params >= fdc->expected_params)
            execute_command(m);
        m->io_ports[FDC_BASE + 0] = fdc->status;
        break;
    case 2:
        isbc_fdc204_reset(fdc);
        m->io_ports[FDC_BASE + 0] = 0;
        m->io_ports[FDC_BASE + 1] = 0;
        break;
    case 4:
        if (!fdc->dma_addr_phase)
            fdc->dma_offset = value;
        else
            fdc->dma_offset = (uint16_t) (fdc->dma_offset | (value << 8));
        fdc->dma_addr_phase ^= 1;
        break;
    case 5:
        if (!fdc->dma_control_phase)
            fdc->dma_control = value;
        else
            fdc->dma_control = (uint16_t) (fdc->dma_control | (value << 8));
        fdc->dma_control_phase ^= 1;
        break;
    case 6:
        if (!fdc->dma_scan_control_phase)
            fdc->dma_scan_control = value;
        else
            fdc->dma_scan_control = (uint16_t) (fdc->dma_scan_control | (value << 8));
        fdc->dma_scan_control_phase ^= 1;
        break;
    case 7:
        if (!fdc->dma_scan_addr_phase)
            fdc->dma_scan_offset = value;
        else
            fdc->dma_scan_offset = (uint16_t) (fdc->dma_scan_offset | (value << 8));
        fdc->dma_scan_addr_phase ^= 1;
        break;
    case 8:
        fdc->dma_mode = value;
        fdc->dma_status = 0;
        break;
    case 9:
        fdc->selected_fdc = value & 0x01;
        break;
    case 0x0A:
        if (!fdc->dma_segment_phase)
            fdc->dma_segment = value;
        else
            fdc->dma_segment = (uint16_t) (fdc->dma_segment | (value << 8));
        fdc->dma_segment_phase ^= 1;
        break;
    case 0x0F:
        memset(&fdc->status, 0, offsetof(isbc_fdc204_t, drive_characteristics));
        fdc->dma_mode = 0;
        fdc->dma_status = 0;
        fdc->selected_fdc = 0;
        fdc->dma_offset = 0;
        fdc->dma_segment = 0;
        fdc->dma_scan_offset = 0;
        fdc->dma_scan_segment = 0;
        fdc->dma_control = 0;
        fdc->dma_scan_control = 0;
        fdc->scan_sector_number = 0;
        fdc->scan_block_count = 0;
        fdc->scan_byte_count = 0x80;
        m->io_ports[FDC_BASE + 0] = 0;
        m->io_ports[FDC_BASE + 1] = 0;
        break;
    default:
        break;
    }
}
