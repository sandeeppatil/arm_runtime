#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ELF="${ROOT_DIR}/build/arm_m7/src/firmware/benchmark_m7.elf"

# Virtual CPU speed:  -icount shift=N  →  1 instruction = 2^N nanoseconds
#   shift=0 → 1 GHz    (40 instructions per 25-MHz timer tick)
#   shift=1 → 500 MHz  (20 instructions per tick)
#   shift=2 → 250 MHz  (10 instructions per tick)
#   shift=3 → 125 MHz  ( 5 instructions per tick)
ICOUNT_SHIFT="${ICOUNT_SHIFT:-0}"
QEMU_TIMEOUT="${QEMU_TIMEOUT:-30}"

if [[ ! -f "${ELF}" ]]; then
  echo "ELF not found: ${ELF}"
  echo "Run ./scripts/build.sh first."
  exit 1
fi

echo "QEMU: icount shift=${ICOUNT_SHIFT}  (1 instr = $((1 << ICOUNT_SHIFT)) ns, vCPU ≈ $((1000 / (1 << ICOUNT_SHIFT))) MHz)"

set +e
timeout "${QEMU_TIMEOUT}s" qemu-system-arm \
  -M mps2-an500 \
  -cpu cortex-m7 \
  -nographic \
  -icount "shift=${ICOUNT_SHIFT},align=off,sleep=on" \
  -semihosting-config enable=on,target=native \
  -kernel "${ELF}"
status=$?
set -e

if [[ ${status} -ne 0 && ${status} -ne 124 ]]; then
  exit ${status}
fi
