#!/usr/bin/env bash
# Hardware (or simulator) regression: runs numbered test cases through the
# Linux client and writes a Markdown test report with defect entries.
#
#   tests/regression.sh [-p /dev/ttyACM0] [--skip-uart] [--skip-spi] [--skip-i2c] [--gateway]
set -u
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(dirname "$HERE")
CLI="$ROOT/build/host/shrike_cli"
PORT=/dev/ttyACM0
SKIP_UART=0; SKIP_SPI=0; SKIP_I2C=0; GW=0

while [ $# -gt 0 ]; do
  case "$1" in
    -p) PORT=$2; shift 2 ;;
    --skip-uart) SKIP_UART=1; shift ;;
    --skip-spi) SKIP_SPI=1; shift ;;
    --skip-i2c) SKIP_I2C=1; shift ;;
    --gateway) GW=1; shift ;;
    -h|--help) sed -n '2,6p' "$0"; exit 0 ;;
    *) echo "unknown option $1" >&2; exit 4 ;;
  esac
done
[ -x "$CLI" ] || { echo "build the host tools first: make host" >&2; exit 4; }
[ -e "$PORT" ] || { echo "port $PORT not found: board not attached to WSL (see usbipd steps)" >&2; exit 4; }

mkdir -p "$HERE/reports"
STAMP=$(date +%Y%m%d_%H%M%S)
REPORT="$HERE/reports/report_$STAMP.md"
ROWS=$(mktemp); DEFS=$(mktemp)
trap 'rm -f "$ROWS" "$DEFS"' EXIT
PASS=0; FAIL=0; SKIP=0; NDEF=0

clean() { local s=${1//$'\n'/ }; echo "${s//|//}"; }

record() { # id title expected actual verdict
  printf '| %s | %s | %s | %s | %s |\n' "$1" "$2" "$(clean "$3")" "$(clean "$4")" "$5" >> "$ROWS"
  case "$5" in
    PASS) PASS=$((PASS+1)) ;;
    SKIP) SKIP=$((SKIP+1)) ;;
    FAIL) FAIL=$((FAIL+1)); NDEF=$((NDEF+1))
      { echo "### DEF-$NDEF: $1 $2"
        echo "- Steps: \`$6\`"
        echo "- Expected: $(clean "$3")"
        echo "- Actual: $(clean "$4")"
        echo "- Severity: to be assigned by the reviewer"
        echo "- Environment: port $PORT, firmware $FWVER"
        echo; } >> "$DEFS" ;;
  esac
  printf '%-5s %-5s %s\n' "$5" "$1" "$2"
}

cli() { "$CLI" -p "$PORT" -t 500 "$@" 2>&1; }

expect() { # id title want_rc want_substring args...
  local id=$1 title=$2 wrc=$3 want=$4; shift 4
  local out rc v=FAIL
  out=$(cli "$@"); rc=$?
  if [ "$rc" -eq "$wrc" ] && [[ "$out" == *"$want"* ]]; then v=PASS; fi
  record "$id" "$title" "rc=$wrc and '$want'" "rc=$rc $out" "$v" "shrike_cli $*"
}

skip() { record "$1" "$2" "-" "skipped by option" SKIP ""; }

FWVER=$("$CLI" -p "$PORT" -t 500 version 2>&1 | sed 's/.*text=//')

expect TC01 "PING echoes payload"             0 "data=68656c6c6f" ping hello
expect TC02 "VERSION reports firmware"        0 "text=shrike-comms-lab" version

out=$(cli temp); rc=$?
centi=$(grep -o 'centi=-\?[0-9]*' <<<"$out" | cut -d= -f2)
v=FAIL
if [ $rc -eq 0 ] && [ -n "$centi" ] && [ "$centi" -ge -2000 ] && [ "$centi" -le 8500 ]; then v=PASS; fi
record TC03 "TEMP within -20..85 C"  "rc=0, -2000 <= centi <= 8500" "rc=$rc $out" "$v" "shrike_cli temp"

if [ $SKIP_UART -eq 1 ]; then skip TC04 "UART0 loopback"; else
  expect TC04 "UART0 loopback (TX wired to RX)" 0 "match=1" uart UART-OK; fi
if [ $SKIP_SPI -eq 1 ]; then skip TC05 "SPI loopback"; else
  expect TC05 "SPI loopback (MOSI wired to MISO)" 0 "match=1" spi a55a0ff0; fi
if [ $SKIP_I2C -eq 1 ]; then skip TC06 "I2C write/read-back"; else
  expect TC06 "I2C write then read back" 0 "match=1" i2c 10 deadbeef01; fi

expect TC07 "CAN CRC-15 and stuffing match host model" 0 "local_match=1" can-crc 123 0102030405
expect TC08 "CAN arbitration: lower ID wins"  0 "winner=A lost_bit=9" can-arb 100 200
expect TC09 "Negative: empty SPI payload rejected"  2 "status=1" spi ""
expect TC10 "Negative: unknown command rejected"    2 "status=3" raw 7f
expect TC11 "Negative: oversize PING rejected" 2 "status=1" ping "$(printf 'A%.0s' $(seq 1 64))"
expect TC12 "Round-trip timing, 100 pings"   0 "ok=100" bench 100

if [ $GW -eq 1 ]; then
  GWPORT=5055
  python3 "$ROOT/host/shrike_gw.py" --serial "$PORT" --listen-port $GWPORT >/dev/null 2>&1 &
  GWPID=$!
  sleep 0.7
  out=$(cd "$ROOT/host" && python3 shrike_tcp_client.py --port $GWPORT ping hello 2>&1); rc=$?
  kill $GWPID 2>/dev/null; wait $GWPID 2>/dev/null
  v=FAIL; [ $rc -eq 0 ] && [[ "$out" == *"data=68656c6c6f"* ]] && v=PASS
  record TC13 "PING over TCP gateway (Ethernet path)" "rc=0 and 'data=68656c6c6f'" "rc=$rc $out" "$v" "shrike_gw.py + shrike_tcp_client.py ping hello"
else
  skip TC13 "PING over TCP gateway"
fi

{
  echo "# shrike-comms-lab test report"
  echo
  echo "- Date: $(date '+%Y-%m-%d %H:%M:%S')"
  echo "- Port: $PORT"
  echo "- Firmware: $FWVER"
  echo "- Result: $PASS passed, $FAIL failed, $SKIP skipped"
  echo
  echo "| ID | Test case | Expected | Actual | Result |"
  echo "| --- | --- | --- | --- | --- |"
  cat "$ROWS"
  echo
  echo "## Defects"
  echo
  if [ $NDEF -eq 0 ]; then echo "None."; else cat "$DEFS"; fi
} > "$REPORT"

echo "---"
echo "$PASS passed, $FAIL failed, $SKIP skipped   report: $REPORT"
[ $FAIL -eq 0 ]
