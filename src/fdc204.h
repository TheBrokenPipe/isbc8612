#ifndef ISBC_FDC204_H
#define ISBC_FDC204_H

#include "common.h"
#include <stdio.h>

struct isbc_machine;

typedef struct {
    FILE *fp;
    int read_only;
    const char *path;
} isbc_floppy_drive_t;

typedef struct {
    uint8_t status;
    uint8_t result;
    uint8_t command;
    uint8_t params[4];
    uint8_t expected_params;
    uint8_t received_params;
    uint16_t dma_offset;
    uint16_t dma_segment;
    uint16_t dma_scan_offset;
    uint16_t dma_scan_segment;
    uint16_t dma_control;
    uint16_t dma_scan_control;
    uint8_t dma_mode;
    uint8_t dma_status;
    uint8_t selected_fdc;
    uint8_t drive_characteristics[3];
    uint8_t bad_track[2][2];
    uint8_t current_track[2];
    uint8_t ready_latch[2];
    uint8_t scan_sector_number;
    uint8_t scan_block_count;
    uint8_t scan_byte_count;
    uint8_t mode_register;
    uint8_t output_port;
    uint8_t dma_control_phase;
    uint8_t dma_addr_phase;
    uint8_t dma_segment_phase;
    uint8_t dma_scan_control_phase;
    uint8_t dma_scan_addr_phase;
} isbc_fdc204_t;

void isbc_fdc204_init(isbc_fdc204_t *fdc);
void isbc_fdc204_reset(isbc_fdc204_t *fdc);
uint8_t isbc_fdc204_read(struct isbc_machine *m, uint16_t port);
void isbc_fdc204_write(struct isbc_machine *m, uint16_t port, uint8_t value);

#endif
