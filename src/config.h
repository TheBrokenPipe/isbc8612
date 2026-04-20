#ifndef ISBC_CONFIG_H
#define ISBC_CONFIG_H

#include "common.h"

typedef struct {
    const char *config_path;
    const char *rom_path;
    const char *drive_a_path;
    int drive_a_wp;
    const char *drive_b_path;
    int drive_b_wp;
    uint32_t ram_size;
    uint32_t rom_size;
    const char *console_input_path;
    uint64_t max_instructions;
    int trace_fdc;
    int trace_exec;
    int debug;
} isbc_config_t;

void isbc_config_init(isbc_config_t *cfg);
int isbc_config_load_file(isbc_config_t *cfg, const char *path);
int isbc_config_apply_cli(isbc_config_t *cfg, int argc, char **argv);
void isbc_config_print_usage(const char *argv0);

#endif
