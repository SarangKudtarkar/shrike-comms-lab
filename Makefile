# Host-side targets. The firmware is built with scripts/build.sh.
.RECIPEPREFIX := >
CC      ?= gcc
CFLAGS  ?= -std=c11 -Wall -Wextra -Wpedantic -O2 -Ifirmware
CORE    := firmware/proto.c firmware/crc16.c firmware/ringbuf.c firmware/can_sim.c firmware/cmd.c
BIN     := build/host

.PHONY: host test sim clean fw
host: $(BIN)/shrike_cli $(BIN)/device_sim $(BIN)/test_core

$(BIN):
> mkdir -p $(BIN)

$(BIN)/shrike_cli: host/shrike_cli.c $(CORE) | $(BIN)
> $(CC) $(CFLAGS) -o $@ $^

$(BIN)/device_sim: host/device_sim.c $(CORE) | $(BIN)
> $(CC) $(CFLAGS) -o $@ $^ -lutil

$(BIN)/test_core: tests/unit/test_core.c $(CORE) | $(BIN)
> $(CC) $(CFLAGS) -o $@ $^

test: host
> $(BIN)/test_core
> python3 -m py_compile host/shrike_proto.py host/shrike_gw.py host/shrike_tcp_client.py host/monitor_qt.py
> tests/run_sim.sh

sim: host
> tests/run_sim.sh

fw:
> scripts/build.sh

clean:
> rm -rf build tests/reports host/__pycache__
