#!/usr/bin/env bash
# Runs the regression against the Linux simulator (no board needed).
#   tests/run_sim.sh               all test cases against a healthy simulator
#   tests/run_sim.sh --bug-spi     inject an SPI fault to see a defect report
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
make -C "$ROOT" -s host
LINK=${SHRIKE_SIM_LINK:-/tmp/shrike_sim_tty}
mkdir -p "$ROOT/build"
"$ROOT/build/host/device_sim" --link "$LINK" "$@" > "$ROOT/build/sim.log" 2>&1 &
SIM=$!
trap 'kill $SIM 2>/dev/null || true; wait $SIM 2>/dev/null || true' EXIT
for _ in $(seq 1 50); do [ -e "$LINK" ] && break; sleep 0.1; done
"$ROOT/tests/regression.sh" -p "$LINK" --gateway
