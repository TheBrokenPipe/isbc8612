#include "io.h"

#include "blc8538.h"
#include "fdc204.h"
#include "machine.h"
#include "pic8259.h"
#include "pit8253.h"
#include "usart8251.h"

#include <stdio.h>

#ifdef _WIN32
#include <conio.h>
#else
#include <sys/select.h>
#include <unistd.h>
#endif

#define USART_DATA 0xD8
#define USART_CONTROL 0xDA
#define PIT_CH0 0xD0
#define PIT_CH1 0xD2
#define PIT_CH2 0xD4
#define PIT_CMD 0xD6
#define PIC_PORT0 0xC0
#define PIC_PORT1 0xC2
#define BLC_DATA 0x40
#define BLC_STATUS 0x41
#define BLC_MODE 0x42
#define BLC_COMMAND 0x43
#define BLC_RESET 0x60
#define FDC_BASE 0xA0
#define DEBUG_BREAK_CHAR 0x05

static int console_has_char(const isbc_machine_t *m)
{
    return m->console_pending_char >= 0 || m->console_queued_char >= 0;
}

static void queue_console_char(isbc_machine_t *m, int ch)
{
    if (m->console_pending_char < 0)
        m->console_pending_char = ch;
    else if (m->console_queued_char < 0)
        m->console_queued_char = ch;
}

static int dequeue_console_char(isbc_machine_t *m)
{
    int ch;

    if (m->console_pending_char < 0 && m->console_queued_char >= 0) {
        m->console_pending_char = m->console_queued_char;
        m->console_queued_char = -1;
    }
    if (m->console_pending_char < 0)
        return -1;

    ch = m->console_pending_char;
    if (m->console_queued_char >= 0) {
        m->console_pending_char = m->console_queued_char;
        m->console_queued_char = -1;
    } else {
        m->console_pending_char = -1;
    }
    return ch;
}

void isbc_io_poll_console(struct isbc_machine *m)
{
    if (m->debugger_break_requested)
        return;

    if (m->console_input_fp) {
        int ch;

        if (console_has_char(m))
            return;
        ch = fgetc(m->console_input_fp);
        if (ch == EOF)
            return;
        if (ch == '\n')
            ch = '\r';
        queue_console_char(m, ch);
        return;
    }

#ifdef _WIN32
    if (!_kbhit())
        return;
    {
        int ch = _getch();
        if (ch == '\n')
            ch = '\r';
        if (ch == DEBUG_BREAK_CHAR) {
            m->debugger_break_requested = 1;
            return;
        }
        queue_console_char(m, ch);
    }
#else
    {
        fd_set rfds;
        struct timeval tv = {0, 0};
        unsigned char ch;

        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        if (select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv) <= 0)
            return;
        if (read(STDIN_FILENO, &ch, 1) != 1)
            return;
        if (ch == '\n')
            ch = '\r';
        if (ch == DEBUG_BREAK_CHAR) {
            m->debugger_break_requested = 1;
            return;
        }
        queue_console_char(m, ch);
    }
#endif
}

uint8_t isbc_io_read8(void *ctx, uint16_t port)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    isbc_io_poll_console(m);

    /* 8251A USART — console */
    if (port == USART_CONTROL)
        return usart8251_read_status(&m->usart, console_has_char(m));
    if (port == USART_DATA) {
        int ch = dequeue_console_char(m);
        if (ch < 0)
            return 0;
        return (uint8_t) ch & 0x7F;
    }

    /* 8253 PIT — timer */
    if (port == PIT_CH0) return pit8253_read_count(&m->pit, 0);
    if (port == PIT_CH1) return pit8253_read_count(&m->pit, 1);
    if (port == PIT_CH2) return pit8253_read_count(&m->pit, 2);

    /* 8259A PIC — interrupt controller */
    if (port == PIC_PORT0) return pic8259_read_port0(&m->pic);
    if (port == PIC_PORT1) return pic8259_read_port1(&m->pic);

    /* BLC 8538 — printer */
    if (port == BLC_STATUS) return blc8538_read_status(&m->blc);

    /* iSBC 204 FDC */
    if (port >= FDC_BASE && port <= 0xAF)
        return isbc_fdc204_read(m, port);

    return m->io_ports[port];
}

void isbc_io_write8(void *ctx, uint16_t port, uint8_t value)
{
    isbc_machine_t *m = (isbc_machine_t *) ctx;
    m->io_ports[port] = value;

    /* 8251A USART — console */
    if (port == USART_DATA) {
        usart8251_write_data(&m->usart, value);
        if (usart8251_tx_enabled(&m->usart)) {
            putchar(value);
            fflush(stdout);
        }
        return;
    }
    if (port == USART_CONTROL) {
        usart8251_write_control(&m->usart, value);
        return;
    }

    /* 8253 PIT — timer */
    if (port == PIT_CMD) { pit8253_write_command(&m->pit, value); return; }
    if (port == PIT_CH0) { pit8253_write_count(&m->pit, 0, value); return; }
    if (port == PIT_CH1) { pit8253_write_count(&m->pit, 1, value); return; }
    if (port == PIT_CH2) { pit8253_write_count(&m->pit, 2, value); return; }

    /* 8259A PIC — interrupt controller */
    if (port == PIC_PORT0) { pic8259_write_port0(&m->pic, value); return; }
    if (port == PIC_PORT1) { pic8259_write_port1(&m->pic, value); return; }

    /* BLC 8538 — printer */
    if (port == BLC_DATA) {
        if (blc8538_tx_enabled(&m->blc)) {
            putchar(value);
            fflush(stdout);
        }
        return;
    }
    if (port == BLC_MODE)    { blc8538_write_mode(&m->blc, value); return; }
    if (port == BLC_COMMAND) { blc8538_write_command(&m->blc, value); return; }
    if (port == BLC_RESET)   { blc8538_reset(&m->blc); return; }

    /* iSBC 204 FDC */
    if (port >= FDC_BASE && port <= 0xAF) {
        isbc_fdc204_write(m, port, value);
        return;
    }
}
