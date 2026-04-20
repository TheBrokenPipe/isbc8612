#include "config.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEFAULT_CONFIG_PATH "isbc86_12.conf"

static char *trim(char *text)
{
    char *end;
    while (*text == ' ' || *text == '\t' || *text == '\r' || *text == '\n')
        text++;
    if (!*text)
        return text;
    end = text + strlen(text) - 1;
    while (end >= text && (*end == ' ' || *end == '\t' || *end == '\r' || *end == '\n'))
        *end-- = '\0';
    return text;
}

static int parse_u64(const char *text, uint64_t *value)
{
    char *end = NULL;
    unsigned long long parsed = strtoull(text, &end, 0);
    if (!text[0] || (end && *end))
        return 0;
    *value = parsed;
    return 1;
}

static int parse_bool(const char *value)
{
    return !strcmp(value, "1") || !strcmp(value, "true") || !strcmp(value, "yes");
}

static int cli_option_takes_value(const char *arg)
{
    return !strcmp(arg, "--rom") ||
           !strcmp(arg, "--drive-a") ||
           !strcmp(arg, "--boot") ||
           !strcmp(arg, "--drive-b") ||
           !strcmp(arg, "--console-input") ||
           !strcmp(arg, "--max-instructions");
}

static int probe_rom_size(const char *path, uint32_t *rom_size)
{
    FILE *fp;
    long size;

    fp = fopen(path, "rb");
    if (!fp) {
        fprintf(stderr, "failed to open %s\n", path);
        return 0;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fprintf(stderr, "failed to seek %s\n", path);
        fclose(fp);
        return 0;
    }
    size = ftell(fp);
    fclose(fp);
    if (size < 0) {
        fprintf(stderr, "failed to size %s\n", path);
        return 0;
    }

    switch ((uint32_t) size) {
    case 2u * 1024u:
    case 4u * 1024u:
    case 8u * 1024u:
    case 16u * 1024u:
        *rom_size = (uint32_t) size;
        return 1;
    default:
        fprintf(stderr,
            "error: ROM image %s has unsupported size %ld bytes (expected 2048, 4096, 8192, or 16384)\n",
            path, size);
        return 0;
    }
}

static int finalize_sizes(isbc_config_t *cfg)
{
    uint32_t ram_max;

    if (!cfg->rom_path) {
        fprintf(stderr, "error: rom path is required (set 'rom' in config or use --rom)\n");
        return 0;
    }
    if (!cfg->ram_size) {
        fprintf(stderr, "error: ram size is required (set 'ram' in config, in K)\n");
        return 0;
    }
    if (!probe_rom_size(cfg->rom_path, &cfg->rom_size))
        return 0;
    if (cfg->ram_size % ISBC_RAM_GRANULARITY != 0) {
        fprintf(stderr, "error: RAM size must be a multiple of 2 KiB\n");
        return 0;
    }

    if (cfg->ram_size < ISBC_RAM_MIN)
        cfg->ram_size = ISBC_RAM_MIN;

    ram_max = ISBC_ADDR_SPACE - cfg->rom_size;
    if (cfg->ram_size > ram_max)
        cfg->ram_size = ram_max;

    return 1;
}

static void apply_kv(isbc_config_t *cfg, const char *key, const char *value)
{
    if (!strcmp(key, "rom"))
        cfg->rom_path = value[0] ? strdup(value) : NULL;
    else if (!strcmp(key, "drive_a"))
        cfg->drive_a_path = value[0] ? strdup(value) : NULL;
    else if (!strcmp(key, "drive_a_wp"))
        cfg->drive_a_wp = parse_bool(value);
    else if (!strcmp(key, "drive_b"))
        cfg->drive_b_path = value[0] ? strdup(value) : NULL;
    else if (!strcmp(key, "drive_b_wp"))
        cfg->drive_b_wp = parse_bool(value);
    else if (!strcmp(key, "ram")) {
        uint64_t k = 0;
        if (parse_u64(value, &k))
            cfg->ram_size = (uint32_t) (k * 1024u);
    }
    else if (!strcmp(key, "console_input"))
        cfg->console_input_path = value[0] ? strdup(value) : NULL;
    else if (!strcmp(key, "trace_fdc"))
        cfg->trace_fdc = parse_bool(value);
    else if (!strcmp(key, "debug"))
        cfg->debug = parse_bool(value);
    else if (!strcmp(key, "max_instructions"))
        parse_u64(value, &cfg->max_instructions);
}

void isbc_config_init(isbc_config_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->config_path = DEFAULT_CONFIG_PATH;
}

int isbc_config_load_file(isbc_config_t *cfg, const char *path)
{
    FILE *fp;
    char line[1024];

    fp = fopen(path, "r");
    if (!fp)
        return 1;

    while (fgets(line, sizeof(line), fp)) {
        char *work = trim(line);
        char *eq;
        if (!work[0] || work[0] == '#')
            continue;
        eq = strchr(work, '=');
        if (!eq)
            continue;
        *eq = '\0';
        apply_kv(cfg, trim(work), trim(eq + 1));
    }

    fclose(fp);
    return 1;
}

void isbc_config_print_usage(const char *argv0)
{
    fprintf(stderr,
        "usage: %s [config-file] [--rom file] [--drive-a file] [--drive-b file]\n"
        "          [--console-input file] [--max-instructions n] [--trace-fdc]\n"
        "          [--trace-exec] [--debug]\n",
        argv0);
}

int isbc_config_apply_cli(isbc_config_t *cfg, int argc, char **argv)
{
    int i;
    const char *positional_config = NULL;

    for (i = 1; i < argc; i++) {
        if (cli_option_takes_value(argv[i]) && i + 1 < argc) {
            i++;
        }
        else if (argv[i][0] != '-') {
            if (positional_config) {
                fprintf(stderr, "error: multiple config files specified\n");
                return 0;
            }
            positional_config = argv[i];
        }
    }

    if (positional_config)
        cfg->config_path = positional_config;

    if (!isbc_config_load_file(cfg, cfg->config_path))
        return 0;

    for (i = 1; i < argc; i++) {
        if (argv[i][0] != '-')
            continue;
        else if (!strcmp(argv[i], "--rom") && i + 1 < argc)
            cfg->rom_path = argv[++i];
        else if ((!strcmp(argv[i], "--drive-a") || !strcmp(argv[i], "--boot")) && i + 1 < argc)
            cfg->drive_a_path = argv[++i];
        else if (!strcmp(argv[i], "--drive-b") && i + 1 < argc)
            cfg->drive_b_path = argv[++i];
        else if (!strcmp(argv[i], "--console-input") && i + 1 < argc)
            cfg->console_input_path = argv[++i];
        else if (!strcmp(argv[i], "--max-instructions") && i + 1 < argc) {
            if (!parse_u64(argv[++i], &cfg->max_instructions)) {
                fprintf(stderr, "invalid instruction limit: %s\n", argv[i]);
                return 0;
            }
        }
        else if (!strcmp(argv[i], "--trace-fdc"))
            cfg->trace_fdc = 1;
        else if (!strcmp(argv[i], "--trace-exec"))
            cfg->trace_exec = 1;
        else if (!strcmp(argv[i], "--debug"))
            cfg->debug = 1;
        else {
            isbc_config_print_usage(argv[0]);
            return 0;
        }
    }

    return finalize_sizes(cfg);
}
