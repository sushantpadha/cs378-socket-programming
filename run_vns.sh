#!/bin/bash
# usage: ./run_vns.sh K IP START_PORT ON_IP [ON_PORT]
# this will spawn K VNs on ports P..P+K-1, logs to results/<ts>_K_IP_P_ONIP/<port>.txt

[ $# -lt 4 ] && { echo "usage: $0 K IP START_PORT ON_IP [ON_PORT]"; exit 1; }
K=$1; I=$2; P=$3; ON_IP=$4; ON_PORT=$5

# make vn
cd "$(dirname "$0")"
make vn > /dev/null || { echo "make failed"; exit 1; }
echo "make ok"

dir=results/$(date +%Y%m%d_%H%M%S)_${K}_${I}_${P}_${ON_IP}
mkdir -p "$dir"

# on sigint, sigterm or exit, kill all child processes (jobs)
trap 'kill $(jobs -p) 2>/dev/null' EXIT INT TERM

for ((i = 0; i < K; i++)); do
    port=$((P + i))
    ./bin/vn "$I" "$port" "$ON_IP" $ON_PORT > "$dir/${port}.txt" 2>&1 &
    echo "started VN $((i + 1))/$K on $I:$port -> $dir/${port}.txt"
    sleep 0.2  # keep connect order => A, B, C... at ON
done

echo "logs in $dir (Ctrl-C to stop all)"
echo "manual kill: pkill -f 'bin/vn $I'"
wait
