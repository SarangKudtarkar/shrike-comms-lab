# shrike-comms-lab

One small embedded project for the **Shrike Lite** (RP2040 Cortex-M0+ 133 MHz + FPGA, USB-C)
that exercises every item in the Solar Group *Embedded Software Developer* job description:
Embedded C firmware, serial interfaces, a Linux host application, scripting, cross-compilation,
testing and defect reporting.

The board runs a framed command protocol over USB. A Linux C client, a Python TCP gateway and
an optional Qt GUI talk to it. A Linux simulator runs the *same* command code, so everything
except the board-specific drivers is testable without hardware.

## Quick start

```bash
make test                      # unit tests + simulator regression (no board needed)
scripts/build.sh --fetch-sdk   # cross-compile (arm-none-eabi-gcc + Pico SDK) -> build/fw/*.uf2
scripts/flash.sh               # copy the UF2 while the board is in USB boot mode
tests/regression.sh -p /dev/ttyACM0     # run on hardware; report in tests/reports/
```

Skip loopback tests you have not wired: `--skip-uart --skip-spi --skip-i2c`.
Try one-off commands: `build/host/shrike_cli -p /dev/ttyACM0 temp`.
See a defect report: `tests/run_sim.sh --bug-spi` (injects an SPI fault; TC05 fails).

## Before you wire anything: check the pins

`firmware/config.h` uses generic RP2040 pins. The Shrike Lite connects some GPIOs to its FPGA,
so confirm against the board pinout which pins are free and edit only that file.

| Self test | Jumper wires |
| --- | --- |
| UART0 loopback | UART TX pin to UART RX pin |
| SPI loopback | SPI MOSI pin to SPI MISO pin |
| I2C master (I2C0) to slave (I2C1) | SDA to SDA, SCL to SCL (internal pull-ups are enabled; add 4.7 kOhm external pull-ups if the bus is flaky) |

The USB link (frames, temperature, CAN model, ping) needs no wiring.

## JD coverage

| JD item | Where it is covered |
| --- | --- |
| C, C++, Embedded C | `firmware/*.c`: registers via the SDK, ISRs, ring buffer, volatile state, fixed-width types |
| I2C | `hal_rp2040.c`: master on I2C0, register-file slave on I2C1 with an interrupt handler, repeated START read |
| SPI | `hal_rp2040.c`: mode 0 master, chip select, full-duplex transfer |
| UART | `hal_rp2040.c`: 8N1, interrupt-driven receive into `ringbuf.c` |
| RS232 / RS422 | UART is the base of both. Needs a MAX3232 (RS232) or differential transceiver (RS422/485) on the pins; `RS485_DE_PIN` in `config.h` drives the transmit-enable. Not tested without that hardware |
| CAN | `can_sim.c`: software model of a classic CAN frame (CRC-15, bit stuffing, arbitration). The RP2040 has no CAN controller; real CAN needs an external controller such as an MCP2515 over SPI |
| Ethernet | `host/shrike_gw.py`: TCP gateway, same protocol over sockets. The board itself has no Ethernet |
| Linux application development | `host/shrike_cli.c`: `termios`, `poll()`, monotonic timing, exit codes; `device_sim.c`: pty |
| Shell / Python scripting | `tests/*.sh`, `host/shrike_proto.py`, `shrike_gw.py`, `shrike_tcp_client.py` |
| Cross-compilation and firmware execution | `scripts/build.sh`: `arm-none-eabi-gcc` through CMake and the Pico SDK; UF2, ELF and map file |
| Debugging software flow and performance | `shrike_cli bench` (round-trip timing), map file sizes, UART/SPI/I2C loopback isolation |
| Test scenarios, test cases, defect reports | `tests/regression.sh` writes a Markdown report with defect entries; `tests/unit/test_core.c` |
| Functional specification | Protocol below; the firmware commands are the spec's requirements |
| Qt (plus) | `host/monitor_qt.py`: PySide6 GUI with signals/slots, `QSerialPort`, `QTimer` (not tested on hardware) |
| Keil / IAR / Eclipse | Build is CMake. Any Eclipse-based IDE or VS Code can open a CMake project. A Keil or IAR project would use the same sources; the Pico SDK itself targets GCC |

## Protocol

`0xA5 | LEN | CMD | PAYLOAD[LEN] | CRC16_HI | CRC16_LO`, CRC-16/CCITT-FALSE over LEN, CMD and
PAYLOAD, `LEN` 0..64. A response uses `CMD | 0x80`; its first payload byte is a status
(0 ok, 1 bad argument, 2 hardware failure, 3 unknown command, 4 timeout).
The parser drops a half frame after 50 ms of silence (in firmware) so a lost byte cannot
desynchronise the stream for long.

| CMD | Name | Request payload | Response data |
| --- | --- | --- | --- |
| 0x01 | PING | up to 63 bytes | same bytes |
| 0x02 | VERSION | none | text |
| 0x03 | TEMP | none | int16 centi-degC, big endian |
| 0x10 | UART_LOOP | 1..32 bytes | bytes received back |
| 0x11 | SPI_LOOP | 1..63 bytes | bytes clocked in |
| 0x12 | I2C_SELFTEST | reg, data (1..32) | data read back |
| 0x20 | CAN_CRC | id(2) dlc data | crc15(2), stuffed bit count |
| 0x21 | CAN_ARB | idA(2) idB(2) | winner (0=A, 1=B), bit where the loser dropped out |

## Layout

```
firmware/   portable core (proto, crc16, ringbuf, can_sim, cmd) + RP2040 drivers (hal_rp2040, main)
host/       shrike_cli.c, device_sim.c, shrike_proto.py, shrike_gw.py, shrike_tcp_client.py, monitor_qt.py
tests/      unit/test_core.c, regression.sh, run_sim.sh
scripts/    build.sh, flash.sh
```

## Interview talking points

- Why a HAL struct: the same command code runs on the board and on Linux, so protocol bugs are found without hardware.
- Why `volatile` plus a ring buffer: the UART ISR is the only producer and `main` the only consumer; indices are free-running.
- Why a CRC and a resync timeout: a serial stream has no packet boundaries.
- What the simulator does not prove: timing, electrical levels, pull-up strength and USB behaviour need the board.
- Known limit: a start byte inside corrupted data can swallow part of the next frame until the idle timeout.
