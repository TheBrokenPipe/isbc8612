#ifndef ISBC_USART8251_H
#define ISBC_USART8251_H

#include "common.h"

/*
 * Intel 8251A USART model.
 *
 * After a reset (hardware or internal-reset bit in the command word),
 * the first write to the control port is interpreted as the mode word.
 * The second and subsequent writes are command words until an internal
 * reset is issued.
 *
 * Status register bits:
 *   0  TxRDY   Transmitter ready (gated by TxEN in command)
 *   1  RxRDY   Receiver data available (gated by RxEN in command)
 *   2  TxEmpty Transmitter empty
 *   3  PE      Parity error
 *   4  OE      Overrun error
 *   5  FE      Framing error
 *   6  SYNDET  Sync detect / break detect
 *   7  DSR     Data set ready (active low input; we tie it active)
 */

typedef enum {
    USART8251_EXPECT_MODE,
    USART8251_EXPECT_SYNC1,
    USART8251_EXPECT_SYNC2,
    USART8251_OPERATIONAL
} usart8251_state_t;

typedef struct {
    usart8251_state_t state;
    uint8_t mode;       /* mode word latched on first control write */
    uint8_t command;    /* most recent command word */
    uint8_t rx_data;    /* received byte waiting to be read */
    uint8_t rx_ready;   /* 1 if rx_data holds a valid byte */
} usart8251_t;

void usart8251_init(usart8251_t *u);

/* Write to the data port (offset 0). */
void usart8251_write_data(usart8251_t *u, uint8_t value);

/* Read from the data port (offset 0). */
uint8_t usart8251_read_data(usart8251_t *u);

/* Write to the control/status port (offset 2 on the SBC 86/12). */
void usart8251_write_control(usart8251_t *u, uint8_t value);

/* Read the status register. */
uint8_t usart8251_read_status(const usart8251_t *u, int rx_available);

/* Queue a received byte from the outside world. */
void usart8251_rx_put(usart8251_t *u, uint8_t value);

/* Returns nonzero if the transmitter is enabled. */
int usart8251_tx_enabled(const usart8251_t *u);

/* Returns nonzero if the receiver is enabled. */
int usart8251_rx_enabled(const usart8251_t *u);

#endif
