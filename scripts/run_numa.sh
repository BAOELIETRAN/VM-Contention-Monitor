#!/usr/bin/env bash
# Phase 3 Step 4: local vs remote memory latency (NUMA)
# For every pair (CPU node C, memory node M):
#   run numa_chase pinned to one CPU of node C, with all its memory forced onto node M
#   C == M --> local memory, C != M --> remote memory
# Meant for a machine with 2+ NUMA nodes (e.g. 2 sockets). With 1 node, only local runs.
# No sudo needed.
#
# Optional settings (environment variables):
#   REPEATS=3         runs per pair (the plot uses the median)
#   CPU_NODES="0 1"   which CPU nodes to run on (default: all nodes with CPUs)

set -euo pipefail

if (( "$#" != 0 )); then
    echo "Usage: bash run_numa.sh   (optional: REPEATS=5 CPU_NODES=\"0\" bash run_numa.sh)" >&2
    exit 1
fi

root_dir="$(cd "$(dirname "$0")"/.. && pwd)"
mkdir -p "$root_dir"/results

repeats="${REPEATS:-3}"
node_dir=/sys/devices/system/node

if ! command -v numactl > /dev/null; then
    echo "Error: numactl not found. Install it: sudo apt install numactl" >&2
    exit 1
fi

# build (compiler messages -> build log)
cmake -S "$root_dir" -B "$root_dir"/build > /dev/null
cmake --build "$root_dir"/build --target numa_chase > "$root_dir"/results/numa_build.log 2>&1 || {
    echo "Error: build failed, see results/numa_build.log" >&2
    exit 1
}
chase_bin="$root_dir"/build/numa_chase

output_file_name="$root_dir"/results/numa.csv
log_file_name="$root_dir"/results/numa.log

# first CPU of a node: cpulist looks like "0-15,32-47" --> 0
first_cpu_of_node() {
    local cpulist
    cpulist=$(cat "$node_dir"/node"$1"/cpulist)
    echo "${cpulist%%[-,]*}"
}

# nodes that have CPUs / that have memory (some nodes have only one of the two)
cpu_node_list=()
mem_node_list=()
for dir in "$node_dir"/node[0-9]*; do
    node="${dir##*node}"
    if [[ -n "$(cat "$dir"/cpulist)" ]]; then
        cpu_node_list+=("$node")
    fi
    mem_kb=$(awk '/MemTotal/ {print $4}' "$dir"/meminfo)
    if (( mem_kb > 0 )); then
        mem_node_list+=("$node")
    fi
done
if [[ -n "${CPU_NODES:-}" ]]; then
    read -r -a cpu_node_list <<< "$CPU_NODES"
fi

{
    echo "date: $(date -Is) repeats=$repeats"
    echo "cpu: $(lscpu | awk -F: '/Model name/ {gsub(/^ +/, "", $2); print $2; exit}')"
    echo "cpu nodes: ${cpu_node_list[*]}   memory nodes: ${mem_node_list[*]}"
    echo "governor (cpu0): $(cat /sys/devices/system/cpu/cpu0/cpufreq/scaling_governor 2> /dev/null || echo unknown)"
    echo "--- numactl --hardware (node distances: 10 = local, bigger = farther)"
    numactl --hardware
    echo "---"
} | tee "$log_file_name" >&2

if (( ${#mem_node_list[@]} < 2 )); then
    echo "WARNING: only ${#mem_node_list[@]} memory node --> no remote memory here, only local is measured" \
        | tee -a "$log_file_name" >&2
fi

# csv: header of the program, with the pair and run in front
echo "cpu_node,mem_node,run,$("$chase_bin" --header)" > "$output_file_name"

for cpu_node in "${cpu_node_list[@]}"; do
    cpu=$(first_cpu_of_node "$cpu_node")
    for mem_node in "${mem_node_list[@]}"; do
        for run in $(seq 1 "$repeats"); do
            echo "-- cpu node $cpu_node (cpu $cpu), memory node $mem_node, run $run" | tee -a "$log_file_name" >&2
            # --physcpubind: stay on 1 CPU; --membind: every allocation must come from mem_node (fails otherwise)
            numactl --physcpubind="$cpu" --membind="$mem_node" "$chase_bin" \
                2>> "$log_file_name" \
                | sed "s/^/$cpu_node,$mem_node,$run,/" >> "$output_file_name"
        done
    done
done

echo "done: $output_file_name" >&2
