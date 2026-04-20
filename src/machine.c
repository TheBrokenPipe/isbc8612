#include "machine.h"

#include "io.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

#ifndef _WIN32
#include <unistd.h>
#endif

static int read_exact_file(const char *path, uint8_t *dest, size_t limit)
{
    FILE *fp = fopen(path, "rb");
    size_t total;
    if (!fp) {
        fprintf(stderr, "failed to open %s\n", path);
        return 0;
    }
    total = fread(dest, 1, limit, fp);
    if (ferror(fp)) {
        fprintf(stderr, "failed to read %s\n", path);
        fclose(fp);
        return 0;
    }
    if (total != limit || fgetc(fp) != EOF) {
        fprintf(stderr, "failed to read %s: expected %zu bytes\n", path, limit);
        fclose(fp);
        return 0;
    }
    fclose(fp);
    return 1;
}

static int open_floppy(isbc_machine_t *m, int drive, const char *path, int force_readonly)
{
    FILE *fp = NULL;

    if (!force_readonly)
        fp = fopen(path, "r+b");
    if (!fp) {
        fp = fopen(path, "rb");
        if (fp) {
            m->floppy[drive].read_only = 1;
        }
    }
    if (!fp) {
        fprintf(stderr, "failed to open %s\n", path);
        return 0;
    }
    m->floppy[drive].fp = fp;
    m->floppy[drive].path = path;
    return 1;
}

static void enable_raw_console(isbc_machine_t *m)
{
    if (m->raw_console_enabled)
        return;
    if (m->cfg.console_input_path)
        return;

#ifdef _WIN32
    {
        HANDLE h = GetStdHandle(STD_INPUT_HANDLE);
        DWORD mode;
        if (h == INVALID_HANDLE_VALUE)
            return;
        if (GetConsoleMode(h, &mode) == 0)
            return;
        m->console_handle = h;
        m->saved_console_mode = mode;
        SetConsoleMode(h, mode & ~(ENABLE_LINE_INPUT | ENABLE_ECHO_INPUT));
        m->raw_console_enabled = 1;
    }
#else
    {
        struct termios raw;
        if (!isatty(STDIN_FILENO))
            return;
        if (tcgetattr(STDIN_FILENO, &m->saved_termios) != 0)
            return;
        raw = m->saved_termios;
        cfmakeraw(&raw);
        tcsetattr(STDIN_FILENO, TCSANOW, &raw);
        m->raw_console_enabled = 1;
    }
#endif
}

static void restore_console(isbc_machine_t *m)
{
    if (!m->raw_console_enabled)
        return;
#ifdef _WIN32
    SetConsoleMode(m->console_handle, m->saved_console_mode);
#else
    tcsetattr(STDIN_FILENO, TCSANOW, &m->saved_termios);
#endif
    m->raw_console_enabled = 0;
}

static void queue_guest_char(isbc_machine_t *m, int ch)
{
    if (m->console_pending_char < 0)
        m->console_pending_char = ch;
    else if (m->console_queued_char < 0)
        m->console_queued_char = ch;
}

/* ------------------------------------------------------------------ */
/*  Breakpoint-checking memory/IO wrappers                            */
/* ------------------------------------------------------------------ */

static void check_breakpoints(isbc_machine_t *m, breakpoint_type_t type, uint32_t addr)
{
    int i;
    for (i = 0; i < m->num_breakpoints; i++) {
        if (m->breakpoints[i].active &&
            m->breakpoints[i].type == type &&
            m->breakpoints[i].addr == addr) {
            m->debugger_break_requested = 1;
            switch (type) {
            case BP_MEM_READ:  m->break_reason = "memory read breakpoint"; break;
            case BP_MEM_WRITE: m->break_reason = "memory write breakpoint"; break;
            case BP_IO_IN:     m->break_reason = "I/O input breakpoint"; break;
            case BP_IO_OUT:    m->break_reason = "I/O output breakpoint"; break;
            default:           m->break_reason = "breakpoint"; break;
            }
            return;
        }
    }
}

static uint8_t bp_mem_read8(void *ctx, uint32_t addr)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    addr &= 0xFFFFFu;
    check_breakpoints(m, BP_MEM_READ, addr);
    return isbc_memory_read8(&m->memory, addr);
}

static uint16_t bp_mem_read16(void *ctx, uint32_t addr)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    addr &= 0xFFFFFu;
    check_breakpoints(m, BP_MEM_READ, addr);
    check_breakpoints(m, BP_MEM_READ, (addr + 1) & 0xFFFFFu);
    return isbc_memory_read16(&m->memory, addr);
}

static void bp_mem_write8(void *ctx, uint32_t addr, uint8_t value)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    addr &= 0xFFFFFu;
    check_breakpoints(m, BP_MEM_WRITE, addr);
    isbc_memory_write8(&m->memory, addr, value);
}

static void bp_mem_write16(void *ctx, uint32_t addr, uint16_t value)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    addr &= 0xFFFFFu;
    check_breakpoints(m, BP_MEM_WRITE, addr);
    check_breakpoints(m, BP_MEM_WRITE, (addr + 1) & 0xFFFFFu);
    isbc_memory_write16(&m->memory, addr, value);
}

static uint8_t bp_io_read8(void *ctx, uint16_t port)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    check_breakpoints(m, BP_IO_IN, port);
    return isbc_io_read8(ctx, port);
}

static void bp_io_write8(void *ctx, uint16_t port, uint8_t value)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    check_breakpoints(m, BP_IO_OUT, port);
    isbc_io_write8(ctx, port, value);
}

static void install_bp_hooks(isbc_machine_t *m)
{
    m->cpu.mem_ctx = m;
    m->cpu.mem_read8 = bp_mem_read8;
    m->cpu.mem_read16 = bp_mem_read16;
    m->cpu.mem_write8 = bp_mem_write8;
    m->cpu.mem_write16 = bp_mem_write16;
    m->cpu.io_read8 = bp_io_read8;
    m->cpu.io_write8 = bp_io_write8;
}

static void remove_bp_hooks(isbc_machine_t *m)
{
    m->cpu.mem_ctx = &m->memory;
    m->cpu.io_ctx = m;
    m->cpu.mem_read8 = isbc_memory_read8;
    m->cpu.mem_read16 = isbc_memory_read16;
    m->cpu.mem_write8 = isbc_memory_write8;
    m->cpu.mem_write16 = isbc_memory_write16;
    m->cpu.io_read8 = isbc_io_read8;
    m->cpu.io_write8 = isbc_io_write8;
}

static int has_any_breakpoint_of_type(const isbc_machine_t *m, breakpoint_type_t t)
{
    int i;
    for (i = 0; i < m->num_breakpoints; i++)
        if (m->breakpoints[i].active && m->breakpoints[i].type == t)
            return 1;
    return 0;
}

static void update_hooks(isbc_machine_t *m)
{
    if (has_any_breakpoint_of_type(m, BP_MEM_READ) ||
        has_any_breakpoint_of_type(m, BP_MEM_WRITE) ||
        has_any_breakpoint_of_type(m, BP_IO_IN) ||
        has_any_breakpoint_of_type(m, BP_IO_OUT))
        install_bp_hooks(m);
    else
        remove_bp_hooks(m);
}

/* ------------------------------------------------------------------ */
/*  Debugger: address parsing                                         */
/* ------------------------------------------------------------------ */

/* Parse hex address: either "seg:off" or plain linear hex. Returns 20-bit linear. */
static int parse_addr(const char *s, uint32_t *out)
{
    const char *colon;
    char *end;
    unsigned long seg, off;

    while (*s == ' ') s++;

    colon = strchr(s, ':');
    if (colon) {
        seg = strtoul(s, &end, 16);
        if (end != colon) return 0;
        off = strtoul(colon + 1, &end, 16);
        if (*end && *end != ' ') return 0;
        *out = (uint32_t)(((seg << 4) + off) & 0xFFFFFu);
        return 1;
    }

    {
        unsigned long val = strtoul(s, &end, 16);
        if (end == s) return 0;
        if (*end && *end != ' ') return 0;
        *out = (uint32_t)(val & 0xFFFFFu);
        return 1;
    }
}

static int parse_hex16(const char *s, uint16_t *out)
{
    char *end;
    unsigned long val;
    while (*s == ' ') s++;
    val = strtoul(s, &end, 16);
    if (end == s) return 0;
    *out = (uint16_t) val;
    return 1;
}

static int parse_hex32(const char *s, uint32_t *out)
{
    char *end;
    unsigned long val;
    while (*s == ' ') s++;
    val = strtoul(s, &end, 16);
    if (end == s) return 0;
    *out = (uint32_t) val;
    return 1;
}

/* ------------------------------------------------------------------ */
/*  Debugger: register commands                                       */
/* ------------------------------------------------------------------ */

static uint16_t *find_register(isbc_machine_t *m, const char *name)
{
    if (!strcasecmp(name, "ax")) return &m->cpu.regs.ax;
    if (!strcasecmp(name, "bx")) return &m->cpu.regs.bx;
    if (!strcasecmp(name, "cx")) return &m->cpu.regs.cx;
    if (!strcasecmp(name, "dx")) return &m->cpu.regs.dx;
    if (!strcasecmp(name, "sp")) return &m->cpu.regs.sp;
    if (!strcasecmp(name, "bp")) return &m->cpu.regs.bp;
    if (!strcasecmp(name, "si")) return &m->cpu.regs.si;
    if (!strcasecmp(name, "di")) return &m->cpu.regs.di;
    if (!strcasecmp(name, "cs")) return &m->cpu.regs.cs;
    if (!strcasecmp(name, "ds")) return &m->cpu.regs.ds;
    if (!strcasecmp(name, "es")) return &m->cpu.regs.es;
    if (!strcasecmp(name, "ss")) return &m->cpu.regs.ss;
    if (!strcasecmp(name, "ip")) return &m->cpu.regs.ip;
    if (!strcasecmp(name, "flags")) return &m->cpu.regs.flags;
    return NULL;
}

static void cmd_set_register(isbc_machine_t *m, const char *args)
{
    char regname[16];
    uint16_t value;
    uint16_t *reg;
    int n = 0;

    if (sscanf(args, "%15s%n", regname, &n) < 1) {
        fprintf(stderr, "usage: r <reg> <hex value>\n");
        return;
    }
    reg = find_register(m, regname);
    if (!reg) {
        fprintf(stderr, "unknown register: %s\n", regname);
        return;
    }
    if (!parse_hex16(args + n, &value)) {
        fprintf(stderr, "usage: r <reg> <hex value>\n");
        return;
    }
    *reg = value;
    fprintf(stderr, "%s = %04x\n", regname, value);
}

/* ------------------------------------------------------------------ */
/*  Debugger: memory dump                                             */
/* ------------------------------------------------------------------ */

static void cmd_dump_memory(isbc_machine_t *m, const char *args)
{
    uint32_t addr, len = 128;
    uint32_t i, row;
    char addr_buf[32];
    int n = 0;

    /* Find end of first token (the address) */
    while (*args == ' ') args++;
    {
        const char *p = args;
        while (*p && *p != ' ') p++;
        if (p == args) {
            fprintf(stderr, "usage: d <addr> [len]\n");
            return;
        }
        memset(addr_buf, 0, sizeof(addr_buf));
        if ((size_t)(p - args) >= sizeof(addr_buf)) {
            fprintf(stderr, "address too long\n");
            return;
        }
        memcpy(addr_buf, args, p - args);
        if (!parse_addr(addr_buf, &addr)) {
            fprintf(stderr, "bad address: %s\n", addr_buf);
            return;
        }
        args = p;
    }
    while (*args == ' ') args++;
    if (*args) {
        if (!parse_hex32(args, &len)) {
            fprintf(stderr, "bad length\n");
            return;
        }
    }
    if (len > 0x10000) len = 0x10000;

    for (row = 0; row < len; row += 16) {
        uint32_t cols = len - row;
        if (cols > 16) cols = 16;

        fprintf(stderr, "%05x: ", (addr + row) & 0xFFFFFu);
        for (i = 0; i < 16; i++) {
            if (i < cols)
                fprintf(stderr, "%02x ", isbc_memory_read8(&m->memory, (addr + row + i) & 0xFFFFFu));
            else
                fprintf(stderr, "   ");
            if (i == 7) fprintf(stderr, " ");
        }
        fprintf(stderr, " |");
        for (i = 0; i < cols; i++) {
            uint8_t ch = isbc_memory_read8(&m->memory, (addr + row + i) & 0xFFFFFu);
            fprintf(stderr, "%c", (ch >= 0x20 && ch < 0x7f) ? ch : '.');
        }
        fprintf(stderr, "|\n");
    }
}

/* ------------------------------------------------------------------ */
/*  Debugger: memory modify                                           */
/* ------------------------------------------------------------------ */

static void cmd_modify_memory(isbc_machine_t *m, const char *args)
{
    uint32_t addr;
    uint16_t byte_val;
    char addr_buf[32];

    while (*args == ' ') args++;
    {
        const char *p = args;
        while (*p && *p != ' ') p++;
        if (p == args) {
            fprintf(stderr, "usage: m <addr> <hex byte>\n");
            return;
        }
        memset(addr_buf, 0, sizeof(addr_buf));
        if ((size_t)(p - args) >= sizeof(addr_buf)) {
            fprintf(stderr, "address too long\n");
            return;
        }
        memcpy(addr_buf, args, p - args);
        if (!parse_addr(addr_buf, &addr)) {
            fprintf(stderr, "bad address: %s\n", addr_buf);
            return;
        }
        args = p;
    }
    if (!parse_hex16(args, &byte_val)) {
        fprintf(stderr, "usage: m <addr> <hex byte>\n");
        return;
    }
    isbc_memory_write8(&m->memory, addr, (uint8_t) byte_val);
    fprintf(stderr, "[%05x] = %02x\n", addr, (uint8_t) byte_val);
}

/* ------------------------------------------------------------------ */
/*  Debugger: breakpoint commands                                     */
/* ------------------------------------------------------------------ */

static const char *bp_type_name(breakpoint_type_t t)
{
    switch (t) {
    case BP_EXECUTE:   return "exec";
    case BP_MEM_READ:  return "read";
    case BP_MEM_WRITE: return "write";
    case BP_IO_IN:     return "in";
    case BP_IO_OUT:    return "out";
    }
    return "?";
}

static void cmd_add_breakpoint(isbc_machine_t *m, breakpoint_type_t type, const char *args)
{
    uint32_t addr;
    int i;

    while (*args == ' ') args++;
    if (type == BP_IO_IN || type == BP_IO_OUT) {
        uint16_t port;
        if (!parse_hex16(args, &port)) {
            fprintf(stderr, "usage: b%c <port>\n", type == BP_IO_IN ? 'i' : 'o');
            return;
        }
        addr = port;
    } else {
        if (!parse_addr(args, &addr)) {
            fprintf(stderr, "usage: b%c <seg:off | linear>\n",
                type == BP_EXECUTE ? 'p' : (type == BP_MEM_READ ? 'r' : 'w'));
            return;
        }
    }

    if (m->num_breakpoints >= MAX_BREAKPOINTS) {
        fprintf(stderr, "too many breakpoints (max %d)\n", MAX_BREAKPOINTS);
        return;
    }

    /* Check for duplicate */
    for (i = 0; i < m->num_breakpoints; i++) {
        if (m->breakpoints[i].active &&
            m->breakpoints[i].type == type &&
            m->breakpoints[i].addr == addr) {
            fprintf(stderr, "breakpoint already exists: #%d\n", i);
            return;
        }
    }

    /* Find a free slot (reuse inactive entries) */
    for (i = 0; i < m->num_breakpoints; i++) {
        if (!m->breakpoints[i].active)
            break;
    }
    if (i == m->num_breakpoints)
        m->num_breakpoints++;

    m->breakpoints[i].type = type;
    m->breakpoints[i].addr = addr;
    m->breakpoints[i].active = 1;

    if (type == BP_IO_IN || type == BP_IO_OUT)
        fprintf(stderr, "breakpoint #%d: %s port %04x\n", i, bp_type_name(type), addr);
    else
        fprintf(stderr, "breakpoint #%d: %s %05x\n", i, bp_type_name(type), addr);

    update_hooks(m);
}

static void cmd_list_breakpoints(const isbc_machine_t *m)
{
    int i, count = 0;
    for (i = 0; i < m->num_breakpoints; i++) {
        if (!m->breakpoints[i].active) continue;
        count++;
        if (m->breakpoints[i].type == BP_IO_IN || m->breakpoints[i].type == BP_IO_OUT)
            fprintf(stderr, "  #%d  %-5s  port %04x\n", i,
                bp_type_name(m->breakpoints[i].type), m->breakpoints[i].addr);
        else
            fprintf(stderr, "  #%d  %-5s  %05x\n", i,
                bp_type_name(m->breakpoints[i].type), m->breakpoints[i].addr);
    }
    if (!count)
        fprintf(stderr, "  (no breakpoints)\n");
}

static void cmd_delete_breakpoint(isbc_machine_t *m, const char *args)
{
    char *end;
    unsigned long idx;

    while (*args == ' ') args++;

    if (*args == '*') {
        int i;
        for (i = 0; i < m->num_breakpoints; i++)
            m->breakpoints[i].active = 0;
        m->num_breakpoints = 0;
        fprintf(stderr, "all breakpoints deleted\n");
        update_hooks(m);
        return;
    }

    idx = strtoul(args, &end, 10);
    if (end == args || idx >= (unsigned long) m->num_breakpoints ||
        !m->breakpoints[idx].active) {
        fprintf(stderr, "usage: bd <number> | bd *\n");
        return;
    }
    m->breakpoints[idx].active = 0;
    fprintf(stderr, "breakpoint #%lu deleted\n", idx);
    update_hooks(m);
}

/* ------------------------------------------------------------------ */
/*  Debugger: main loop                                               */
/* ------------------------------------------------------------------ */

static void print_debugger_registers(const isbc_machine_t *m)
{
    fprintf(stderr,
        "\n[debug] AX=%04x BX=%04x CX=%04x DX=%04x SI=%04x DI=%04x BP=%04x SP=%04x\n",
        m->cpu.regs.ax, m->cpu.regs.bx, m->cpu.regs.cx, m->cpu.regs.dx,
        m->cpu.regs.si, m->cpu.regs.di, m->cpu.regs.bp, m->cpu.regs.sp);
    fprintf(stderr,
        "[debug] CS=%04x DS=%04x ES=%04x SS=%04x IP=%04x FLAGS=%04x\n",
        m->cpu.regs.cs, m->cpu.regs.ds, m->cpu.regs.es, m->cpu.regs.ss,
        m->cpu.regs.ip, m->cpu.regs.flags);
}

static int read_debugger_line(char *line, size_t size)
{
    size_t len = 0;

    if (!size)
        return 0;

    for (;;) {
        int ch;

#ifdef _WIN32
        ch = getchar();
        if (ch == EOF)
            return len > 0;
#else
        {
            unsigned char byte;
            ssize_t rc = read(STDIN_FILENO, &byte, 1);
            if (rc <= 0)
                return len > 0;
            ch = byte;
        }
#endif

        if (ch == '\r' || ch == '\n') {
            line[len] = '\0';
            return 1;
        }
        if (len + 1 < size)
            line[len++] = (char) ch;
    }
}

enum {
    DEBUG_ACTION_GO = 0,
    DEBUG_ACTION_STEP = 1,
    DEBUG_ACTION_EXIT = 2
};

static void print_help(void)
{
    fprintf(stderr,
        "[debug] Commands:\n"
        "  e, x        exit emulator\n"
        "  s           single step\n"
        "  g           go (resume execution)\n"
        "  c           continue and send Ctrl+E to guest\n"
        "  r <reg> <v> set register (hex value)\n"
        "  d <a> [len] hex dump memory (addr = seg:off or linear hex)\n"
        "  m <a> <v>   modify byte at address\n"
        "  bp <a>      breakpoint on execute at seg:off or linear\n"
        "  br <a>      breakpoint on memory read\n"
        "  bw <a>      breakpoint on memory write\n"
        "  bi <port>   breakpoint on I/O input\n"
        "  bo <port>   breakpoint on I/O output\n"
        "  bl          list breakpoints\n"
        "  bd <n|*>    delete breakpoint by number, or * for all\n"
        "  ?           show this help\n");
}

static int run_debugger(isbc_machine_t *m)
{
    char line[256];
    int reenable_raw = 0;

    if (m->raw_console_enabled && !m->cfg.console_input_path) {
        restore_console(m);
        reenable_raw = 1;
    }

    if (m->break_reason) {
        fprintf(stderr, "\n[debug] Break: %s at %04x:%04x\n",
            m->break_reason, m->cpu.regs.cs, m->cpu.regs.ip);
        m->break_reason = NULL;
    }
    print_debugger_registers(m);

    for (;;) {
        fprintf(stderr, "debug> ");
        fflush(stderr);
        if (!read_debugger_line(line, sizeof(line)))
            return DEBUG_ACTION_EXIT;

        /* Skip leading whitespace */
        {
            char *cmd = line;
            while (*cmd == ' ') cmd++;
            if (!*cmd) continue;

            switch (tolower((unsigned char) cmd[0])) {
            case 'e':
            case 'x':
                return DEBUG_ACTION_EXIT;
            case 's':
                if (reenable_raw)
                    enable_raw_console(m);
                return DEBUG_ACTION_STEP;
            case 'g':
                if (reenable_raw)
                    enable_raw_console(m);
                return DEBUG_ACTION_GO;
            case 'c':
                queue_guest_char(m, 0x05);
                if (reenable_raw)
                    enable_raw_console(m);
                return DEBUG_ACTION_GO;
            case 'r':
                if (cmd[1] && cmd[1] != ' ') goto unknown;
                cmd_set_register(m, cmd + 1);
                /* Re-display registers after modification */
                print_debugger_registers(m);
                break;
            case 'd':
                if (cmd[1] && cmd[1] != ' ') goto unknown;
                cmd_dump_memory(m, cmd + 1);
                break;
            case 'm':
                if (cmd[1] && cmd[1] != ' ') goto unknown;
                cmd_modify_memory(m, cmd + 1);
                break;
            case 'b':
                switch (tolower((unsigned char) cmd[1])) {
                case 'p':
                    cmd_add_breakpoint(m, BP_EXECUTE, cmd + 2);
                    break;
                case 'r':
                    cmd_add_breakpoint(m, BP_MEM_READ, cmd + 2);
                    break;
                case 'w':
                    cmd_add_breakpoint(m, BP_MEM_WRITE, cmd + 2);
                    break;
                case 'i':
                    cmd_add_breakpoint(m, BP_IO_IN, cmd + 2);
                    break;
                case 'o':
                    cmd_add_breakpoint(m, BP_IO_OUT, cmd + 2);
                    break;
                case 'l':
                    cmd_list_breakpoints(m);
                    break;
                case 'd':
                    cmd_delete_breakpoint(m, cmd + 2);
                    break;
                default:
                    fprintf(stderr, "unknown breakpoint command: %s\n", cmd);
                    break;
                }
                break;
            case '?':
                print_help();
                break;
            default:
            unknown:
                fprintf(stderr, "unknown command (? for help)\n");
                break;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/*  Machine init / load / run / destroy                               */
/* ------------------------------------------------------------------ */

void isbc_machine_init(isbc_machine_t *m, const isbc_config_t *cfg)
{
    memset(m, 0, sizeof(*m));
    m->cfg = *cfg;
    m->console_pending_char = -1;
    m->console_queued_char = -1;

    isbc_memory_init(&m->memory, cfg->ram_size, cfg->rom_size);
    isbc_fdc204_init(&m->fdc);
    usart8251_init(&m->usart);
    pit8253_init(&m->pit);
    pic8259_init(&m->pic);
    blc8538_init(&m->blc);
    cpu8086_init(&m->cpu);

    m->cpu.mem_ctx = &m->memory;
    m->cpu.io_ctx = m;
    m->cpu.mem_read8 = isbc_memory_read8;
    m->cpu.mem_read16 = isbc_memory_read16;
    m->cpu.mem_write8 = isbc_memory_write8;
    m->cpu.mem_write16 = isbc_memory_write16;
    m->cpu.io_read8 = isbc_io_read8;
    m->cpu.io_write8 = isbc_io_write8;
}

int isbc_machine_load(isbc_machine_t *m)
{
    if (!read_exact_file(m->cfg.rom_path, m->memory.rom, m->cfg.rom_size))
        return 0;
    if (m->cfg.drive_a_path && !open_floppy(m, 0, m->cfg.drive_a_path, m->cfg.drive_a_wp))
        return 0;
    if (m->cfg.drive_b_path && !open_floppy(m, 1, m->cfg.drive_b_path, m->cfg.drive_b_wp))
        return 0;
    if (m->cfg.console_input_path) {
        m->console_input_fp = fopen(m->cfg.console_input_path, "rb");
        if (!m->console_input_fp) {
            fprintf(stderr, "failed to open %s\n", m->cfg.console_input_path);
            return 0;
        }
    }

    enable_raw_console(m);
    cpu8086_reset(&m->cpu);

    if (m->cfg.debug) {
        m->debugger_break_requested = 1;
        m->break_reason = "initial break (--debug)";
    }

    return 1;
}

int isbc_machine_run(isbc_machine_t *m)
{
    uint64_t instructions = 0;
    int single_step = 0;

    while (!m->cpu.halted) {
        isbc_io_poll_console(m);
        if (m->debugger_break_requested) {
            int action;

            m->debugger_break_requested = 0;
            action = run_debugger(m);
            if (action == DEBUG_ACTION_EXIT)
                return 1;
            single_step = (action == DEBUG_ACTION_STEP);
        }

        /* Check execute breakpoints before stepping */
        {
            uint32_t exec_addr = (((uint32_t) m->cpu.regs.cs << 4) + m->cpu.regs.ip) & 0xFFFFFu;
            int i;
            for (i = 0; i < m->num_breakpoints; i++) {
                if (m->breakpoints[i].active &&
                    m->breakpoints[i].type == BP_EXECUTE &&
                    m->breakpoints[i].addr == exec_addr) {
                    int action;
                    m->break_reason = "execute breakpoint";
                    action = run_debugger(m);
                    if (action == DEBUG_ACTION_EXIT)
                        return 1;
                    single_step = (action == DEBUG_ACTION_STEP);
                    break;
                }
            }
        }

        if (m->cfg.trace_fdc && instructions < 32) {
            uint8_t op = isbc_memory_read8(&m->memory,
                (((uint32_t) m->cpu.regs.cs << 4) + m->cpu.regs.ip) & 0xFFFFFu);
            fprintf(stderr, "cpu step %llu %04x:%04x op=%02x\n",
                (unsigned long long) instructions, m->cpu.regs.cs, m->cpu.regs.ip, op);
        }
        if (m->cfg.trace_exec) {
            uint8_t op = isbc_memory_read8(&m->memory,
                (((uint32_t) m->cpu.regs.cs << 4) + m->cpu.regs.ip) & 0xFFFFFu);
            fprintf(stderr, "%04x:%04x %02x\n", m->cpu.regs.cs, m->cpu.regs.ip, op);
        }
        if (!cpu8086_step(&m->cpu))
            return 0;
        instructions++;

        /* Check if a memory/IO breakpoint fired during the step */
        if (m->debugger_break_requested && !single_step) {
            int action;
            m->debugger_break_requested = 0;
            action = run_debugger(m);
            if (action == DEBUG_ACTION_EXIT)
                return 1;
            single_step = (action == DEBUG_ACTION_STEP);
        }

        if (single_step) {
            single_step = 0;
            m->debugger_break_requested = 1;
        }
        if (m->cfg.max_instructions && instructions >= m->cfg.max_instructions)
            break;
    }
    if (m->cfg.trace_fdc) {
        fprintf(stderr, "cpu exit cs:ip=%04x:%04x ax=%04x bx=%04x cx=%04x dx=%04x\n",
            m->cpu.regs.cs, m->cpu.regs.ip, m->cpu.regs.ax, m->cpu.regs.bx, m->cpu.regs.cx, m->cpu.regs.dx);
    }
    return 1;
}

void isbc_machine_destroy(isbc_machine_t *m)
{
    restore_console(m);
    if (m->console_input_fp)
        fclose(m->console_input_fp);
    if (m->floppy[0].fp)
        fclose(m->floppy[0].fp);
    if (m->floppy[1].fp)
        fclose(m->floppy[1].fp);
    isbc_memory_destroy(&m->memory);
}
