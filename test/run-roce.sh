#!/usr/bin/env bash
#
# Generate a PackSim-format config (utils/roce/make-config.py) and run the
# contrib/roce simulator on it: roce-run for one process, roce-run-mpi under
# mpirun for more.
#
# Usage:
#   test/run-roce.sh --pods P --workload a2a|ar [options]
#   test/run-roce.sh --config FILE [options]
#
# Options:
#   --pods P          number of pods to generate (8, 16, 32, ...)
#   --workload W      a2a (all-to-all) or ar (ring all-reduce)
#   --config FILE     run an existing config instead of generating one
#   --procs N         processes (default 1). N must be <= pods or a multiple
#                     of the pod count.
#   --config-seed S   seed of the job placement draw in make-config.py (default 1)
#   --sim-seed S      simulator seed (default: the config's random.seed)
#   --out DIR         directory for configs, results and logs (default ./roce-out)
#   --mem SIZE        memory cap for the run, e.g. 64G (systemd-run --user scope)
#   -h, --help        show this help
#
# Build first (lean build with the roce module), for example:
#   cmake -S . -B build-dir/roce-release -G Ninja -DCMAKE_BUILD_TYPE=release \
#     -DNS3_ENABLED_MODULES=roce -DNS3_EXAMPLES=ON -DNS3_TESTS=ON
#   ninja -C build-dir/roce-release roce-run roce-run-mpi
#
# Generated configs take about 3 MB per pod; keep --out outside the repo for
# large runs. A config is generated once and reused while it exists.

set -euo pipefail

usage() { sed -n '3,/^$/p' "$0" | sed 's/^# \{0,1\}//'; exit "${1:-0}"; }
die() { echo "run-roce: $*" >&2; exit 1; }

REPO=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
PODS="" WORKLOAD="" CONFIG="" PROCS=1 CONFIG_SEED=1 SIM_SEED="" OUT="./roce-out" MEM=""

while [ $# -gt 0 ]; do
    case "$1" in
        --pods) PODS=$2; shift 2 ;;
        --workload) WORKLOAD=$2; shift 2 ;;
        --config) CONFIG=$2; shift 2 ;;
        --procs) PROCS=$2; shift 2 ;;
        --config-seed) CONFIG_SEED=$2; shift 2 ;;
        --sim-seed) SIM_SEED=$2; shift 2 ;;
        --out) OUT=$2; shift 2 ;;
        --mem) MEM=$2; shift 2 ;;
        -h|--help) usage 0 ;;
        *) echo "run-roce: unknown option $1" >&2; usage 1 ;;
    esac
done

[[ "$PROCS" =~ ^[1-9][0-9]*$ ]] || die "--procs must be a positive integer"
mkdir -p "$OUT"
OUT=$(cd "$OUT" && pwd)

# Config: generate unless one was given
if [ -n "$CONFIG" ]; then
    [ -f "$CONFIG" ] || die "config $CONFIG not found"
    NAME=$(basename "$CONFIG" .json)
else
    [[ "$PODS" =~ ^[1-9][0-9]*$ ]] || die "--pods P is required (or --config FILE)"
    case "$WORKLOAD" in a2a|ar) ;; *) die "--workload must be a2a or ar" ;; esac
    NAME="$WORKLOAD-${PODS}pod-seed$CONFIG_SEED"
    CONFIG="$OUT/$NAME.json"
    if [ -f "$CONFIG" ]; then
        echo "config: reusing $CONFIG"
    else
        echo "config: generating $CONFIG"
        python3 "$REPO/utils/roce/make-config.py" --pods "$PODS" --workload "$WORKLOAD" \
            --seed "$CONFIG_SEED" --out "$CONFIG.tmp"
        mv "$CONFIG.tmp" "$CONFIG"
    fi
fi

# Partition rule of RocePartition (checked here only when the pod count is known)
if [ -n "$PODS" ] && [ "$PROCS" -gt "$PODS" ] && [ $((PROCS % PODS)) -ne 0 ]; then
    die "--procs $PROCS must be <= $PODS or a multiple of it"
fi

# Binaries from this repo's build (optimized preferred)
find_bin() {
    local f
    for profile in optimized default release debug; do
        f=$(ls "$REPO"/build/contrib/roce/examples/ns3.*-"$1"-"$profile" 2>/dev/null | head -1)
        [ -n "$f" ] && { echo "$f"; return; }
    done
}
if [ "$PROCS" -eq 1 ]; then
    BIN=$(find_bin roce-run)
    [ -n "$BIN" ] || die "roce-run not built (see --help)"
    CMD=("$BIN")
else
    BIN=$(find_bin roce-run-mpi)
    [ -n "$BIN" ] || die "roce-run-mpi not built (needs MPI; see --help)"
    command -v mpirun >/dev/null || die "mpirun not found"
    CMD=(mpirun -np "$PROCS" --bind-to core "$BIN")
fi

RUN="$NAME-np$PROCS"
RESULT="$OUT/$RUN.result.json"
LOG="$OUT/$RUN.log"
CMD+=(--config="$CONFIG" --output="$RESULT")
[ -n "$SIM_SEED" ] && CMD+=(--seed="$SIM_SEED")

WRAP=()
if [ -x /usr/bin/time ]; then
    WRAP=(/usr/bin/time -v)
fi
if [ -n "$MEM" ]; then
    command -v systemd-run >/dev/null || die "--mem needs systemd-run"
    WRAP=(systemd-run --user --scope -q -p MemoryMax="$MEM" -p MemorySwapMax=0 "${WRAP[@]}")
fi

echo "run: ${CMD[*]}"
echo "log: $LOG"
set +e
"${WRAP[@]}" "${CMD[@]}" > "$LOG" 2>&1
RC=$?
set -e

# Summary: the simulator's own line, wall clock and peak RSS of the launcher
grep -m1 -E 'events \(' "$LOG" || true
grep -E 'Elapsed \(wall clock\)|Maximum resident set size' "$LOG" | sed 's/^[[:space:]]*//' || true
if [ $RC -ne 0 ]; then
    echo "run-roce: failed with exit code $RC; last lines of $LOG:" >&2
    tail -5 "$LOG" >&2
    exit $RC
fi
echo "result: $RESULT"
