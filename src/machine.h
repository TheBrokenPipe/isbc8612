#ifndef ISBC_MACHINE_H
#define ISBC_MACHINE_H

#include "blc8538.h"
#include "common.h"
#include "config.h"
#include "cpu8086.h"
#include "fdc204.h"
#include "memory.h"
#include "pic8259.h"
#include "pit8253.h"
#include "usart8251.h"

#ifdef _WIN32
#include <windows.h>
#else
#include <termios.h>
#endif

#define MAX_BREAKPOINTS 16

typedef enum {
    BP_EXECUTE,
    BP_MEM_READ,
    BP_MEM_WRITE,
    BP_IO_IN,
    BP_IO_OUT
} breakpoint_type_t;

typedef struct {
    breakpoint_type_t type;
    uint32_t addr;      /* linear address for mem/exec, port for IO */
    int active;
} breakpoint_t;

typedef struct isbc_machine {
    isbc_config_t cfg;
    isbc_memory_t memory;
    cpu8086_t cpu;
    isbc_fdc204_t fdc;
    usart8251_t usart;
    pit8253_t pit;
    pic8259_t pic;
    blc8538_t blc;
    isbc_floppy_drive_t floppy[2];
    uint8_t io_ports[0x10000];
#ifdef _WIN32
    HANDLE console_handle;
    DWORD saved_console_mode;
#else
    struct termios saved_termios;
#endif
    int raw_console_enabled;
    FILE *console_input_fp;
    int console_pending_char;
    int console_queued_char;
    int debugger_break_requested;
    const char *break_reason;
    breakpoint_t breakpoints[MAX_BREAKPOINTS];
    int num_breakpoints;
} isbc_machine_t;

void isbc_machine_init(isbc_machine_t *m, const isbc_config_t *cfg);
int isbc_machine_load(isbc_machine_t *m);
int isbc_machine_run(isbc_machine_t *m);
void isbc_machine_destroy(isbc_machine_t *m);

#endif
