# Hardware Map

This emulator models the subset of the Intel `iSBC 86/12` and `iSBC 204` hardware required by the supplied CP/M-86 ROM and BIOS sources.

## Memory

- Reset vector: `FFFF0h`
- Boot ROM image: `FF000h-FFFFFh`
- ROM entry: far jump at `FFFF0h` into `FF00:0000`
- Working RAM used by ROM bootstrap: low memory, especially `0000:0200` onward
- CP/M runtime RAM target used by the supplied BIOS: up to at least `08000:0000` segment space assumptions in the segment table

## CPU Board I/O

Derived from `system/cpm86/ROM.A86`, `system/cpm86/BIOS.A86`, and `manuals/iSBC-86_12_manual.pdf`.

- `0xC0`: `8259A` PIC port 0
- `0xC2`: `8259A` PIC port 1
- `0xD0`: `8253` PIT channel 0
- `0xD2`: `8253` PIT channel 1
- `0xD4`: `8253` PIT channel 2
- `0xD6`: `8253` PIT command
- `0xD8`: `8251A` console data
- `0xDA`: `8251A` console status/control

### 8251A USART Model

The console USART is fully modeled in `src/usart8251.c`. The emulator tracks the 8251A state machine:

- After reset, the first write to the control port is the mode word. In async mode (used by the iSBC 86/12), the chip immediately transitions to operational state. In sync mode, one or two sync character writes follow before the command word.
- Subsequent control writes are command words until an internal-reset bit (bit 6) is set.
- TxRDY (status bit 0) is gated by TxEN in the command register. Console output is suppressed until the ROM enables the transmitter.
- RxRDY (status bit 1) is gated by RxEN in the command register. Console input is not reported as available until the ROM enables the receiver.
- TxEmpty (status bit 2) is always asserted (instantaneous transmission model).
- DSR (status bit 7) is tied active.

The console maps to stdout/stdin.

### 8253 PIT Model

The timer is modeled in `src/pit8253.c`. The emulator tracks:

- Command register writes: channel select, read/write mode, operating mode, BCD/binary
- Per-channel count register loads with proper low/high byte phasing
- Counter latch commands for read-back
- Channel 2 is programmed by the ROM for baud rate generation (mode 3, square wave)

No real-time counting is performed since the emulator is polling-based.

### 8259A PIC Model

The interrupt controller is modeled in `src/pic8259.c`. The emulator tracks:

- Full initialization sequence: ICW1 (triggers init), ICW2 (vector base), ICW3 (cascade, skipped in single mode), ICW4 (mode control)
- Operational command words: OCW1 (interrupt mask), OCW2 (EOI), OCW3 (read mode)
- Port 0 reads return IRR or ISR based on last OCW3
- Port 1 reads return the interrupt mask register (IMR)

Actual interrupt delivery is not modeled since the CP/M-86 system masks all interrupt levels.

## BLC 8538 Printer Port

- `0x40`: printer data (Signetics 2651 USART channel 0 data)
- `0x41`: printer status (2651 status register)
- `0x42`: printer mode register (2651 mode 1/mode 2 sequence)
- `0x43`: printer command register (2651 command)
- `0x60`: BLC 8538 board-level USART reset

The printer port is modeled in `src/blc8538.c` as a Signetics 2651 PCI USART. The emulator tracks:

- Board-level reset (port 0x60) returns the USART to mode-expect state
- Two-step mode register programming: mode register 1 (character format), then mode register 2 (baud rate)
- Command register: TxEN, DTR, RxEN, RTS, etc.
- Status register: TxRDY (bit 0) gated by TxEN, DSR (bit 7) gated by DTR
- Printer output is suppressed until the BIOS init sequence enables the transmitter

## iSBC 204 Floppy Controller

Derived from `system/cpm86/ROM.A86`, `system/cpm86/BIOS.A86`, `system/cpm86/TBIOS.A86`, and `manuals/iSBC_204_manual.pdf`.

Base address: `0xA0`

- `0xA0`: FDC command write / status read
- `0xA1`: FDC parameter write / result read
- `0xA2`: FDC reset
- `0xA4`: DMAC starting memory address
- `0xA5`: DMAC control
- `0xA6`: DMAC scan control
- `0xA7`: DMAC scan address
- `0xA8`: DMAC mode / status
- `0xA9`: FDC select
- `0xAA`: segment register
- `0xAF`: interface reset

Implemented FDC commands:

- `0x0A` / `0x4A` / `0x8A`: write data, single 128-byte sector
- `0x0B` / `0x4B` / `0x8B`: write data, special format, 128-byte sectors only
- `0x0E` / `0x4E` / `0x8E`: write deleted data, treated the same as normal write in the current image model
- `0x0F` / `0x4F` / `0x8F`: write deleted data, special format, 128-byte sectors only
- `0x12` / `0x52` / `0x92`: read data, single 128-byte sector
- `0x13` / `0x53` / `0x93`: read data, special format, used for multi-sector reads by the ROM and BIOS
- `0x16` / `0x56` / `0x96`: read data and deleted data, treated the same as normal read in the current image model
- `0x17` / `0x57` / `0x97`: read data and deleted data, special format, 128-byte sectors only
- `0x1E` / `0x5E` / `0x9E`: verify data and deleted data without DMA transfer
- `0x1F` / `0x5F` / `0x9F`: verify data and deleted data, special format, 128-byte sectors only
- `0x29` / `0x69` / `0xA9`: seek/home drive and update current-track state
- `0x2C` / `0x6C` / `0xAC`: read drive status
- `0x35`: specify drive characteristics / bad tracks / current-track seed
- `0x3A` / `0x7A` / `0xBA`: write FDC special register
- `0x3D` / `0x7D` / `0xBD`: read FDC special register

Command support that is still intentionally incomplete:

- `0x23` / `0x63` / `0xA3`: format track is not implemented
- `0x00` / `0x40` / `0x80`: scan data is not implemented
- `0x04` / `0x44` / `0x84`: scan data and deleted data is not implemented

Special register support:

- implemented:
  - `0x06`: scan sector number latch
  - `0x10`, `0x11`, `0x18`, `0x19`: bad track registers
  - `0x12`, `0x1A`: current-track registers
  - `0x13`, `0x14`: scan byte/block count latches
  - `0x17`: mode register latch
  - `0x22`: input port view
  - `0x23`: output port latch
- not modeled beyond a simple latch:
  - deleted-data marks
  - real scan progress registers
  - output-port side effects such as motor/head-load timing

Drive select convention used by the CP/M sources:

- `0x40` in the command byte selects drive A
- `0x80` selects drive B
- command base is `command & 0x3F`

DMA / interface register support:

- `0xA4`: DMA address, readable and writable, low/high byte phased
- `0xA5`: DMA control register latch, readable and writable, low/high byte phased
- `0xA6`: DMA scan control latch, readable and writable, low/high byte phased
- `0xA7`: DMA scan address latch, readable and writable, low/high byte phased
- `0xA8`: DMA mode set latch on write, DMA status byte on read
- `0xA9`: FDC select latch
- `0xAA`: DMA segment, readable and writable, low/high byte phased
- `0xAF`: interface reset, clears interface/DMA state but preserves drive characteristics and FDC-side track state

Status behavior implemented for the ROM/BIOS polling loops:

- bit 7: command busy while a command is being assembled/executed
- bit 5: not modeled; the parameter register is treated as immediately ready
- bit 3: result ready for routine transfer-style commands

Image-model limitations:

- The disk image stores sector payloads only, not low-level ID/address marks or deleted-data markers.
- Deleted-data reads/writes therefore behave like normal reads/writes.
- Format and scan commands remain unimplemented because they depend on low-level media structure the current image format does not preserve.

## Floppy Geometry

From the BIOS parameter blocks and the supplied image:

- 77 tracks
- 26 sectors per track
- 128 bytes per sector
- image size: `77 * 26 * 128 = 256256` bytes

The sector skew used by CP/M comes from the BIOS translation table. The emulator exposes physical sector numbers to the BIOS as the controller would.

## Boot Flow

1. Reset enters the ROM at `FF00:0000`.
2. ROM initializes USART, PIT, PIC, and the `iSBC 204`.
3. ROM reads:
   - track 0 sector 1 into low RAM
   - track 0 sectors 2-26 into the loader target
   - track 1 sectors 1-26 continuing from the DMA-advanced address
4. ROM transfers control to the loader entry.
5. The on-disk loader opens `CPM.SYS`, reads its header and payload through the BIOS disk services, and jumps into the CP/M BIOS init entry.

## CP/M-86 Peripheral Coverage

The supplied BIOS family and the CP/M-86 system guide describe the usual CP/M logical devices plus the SBC-specific disk and console hardware.

Implemented well enough to boot and use the stock system:

- console (`CON:`) via the iSBC 86/12 `8251A` on `0xD8`/`0xDA`
- floppy disk subsystem (`A:` and optional `B:`) via the iSBC 204 on `0xA0-0xAF`
- list/printer status and output at the simple SBC ports used by the supplied BIOS

Modeled with full register-level state machines:

- `8259A` PIC: initialization sequence and operational registers are tracked; actual interrupt delivery is not modeled since all levels are masked
- `8253` PIT: command, mode, and counter state are tracked per channel; no real-time counting since the emulator is polling-based
- `8251A` USART: mode/command state machine is tracked; TxRDY and RxRDY are gated by the transmitter/receiver enable bits
- BLC 8538 serial printer: 2651 USART mode/command state tracked; printer status reflects TxEN/DTR state

Supported by CP/M-86 in the BIOS interface, but not implemented in this emulator:

- logical `READER:` device beyond an immediate EOF return
- logical `PUNCH:` device
- IOBYTE-based logical-to-physical device remapping
- low-level floppy operations that require format/scan/deleted-sector fidelity

## Manuals Correlated

- `manuals/iSBC-86_12_manual.pdf`
- `manuals/iSBC_204_manual.pdf`
- `manuals/CPM-86_System_Guide_Jun81.pdf`
- `system/cpm86/ROM.A86`
- `system/cpm86/BIOS.A86`
- `system/cpm86/TBIOS.A86`
- `system/cpm86/LDCPM.A86`
