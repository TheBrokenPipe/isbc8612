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
        "usage: %s [--config file] [--rom file] [--drive-a file] [--drive-b file]\n"
        "          [--console-input file] [--max-instructions n] [--trace-fdc]\n"
        "          [--debug]\n",
        argv0);
}

int isbc_config_apply_cli(isbc_config_t *cfg, int argc, char **argv)
{
    int i;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--config") && i + 1 < argc)
            cfg->config_path = argv[++i];
    }

    if (!isbc_config_load_file(cfg, cfg->config_path))
        return 0;

    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--config") && i + 1 < argc)
            i++;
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

    if (!cfg->rom_path) {
        fprintf(stderr, "error: rom path is required (set 'rom' in config or use --rom)\n");
        return 0;
    }
    if (!cfg->ram_size) {
        fprintf(stderr, "error: ram size is required (set 'ram' in config, in K)\n");
        return 0;
    }

    return 1;
}
