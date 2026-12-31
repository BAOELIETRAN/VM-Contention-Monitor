#!/usr/bin/env bash
# Phase 3 Step 3: 4 KB vs 2 MB pages
#   1. tlb_stride: increments per second vs step   (throughput)
#   2. tlb_chase : ns per step vs array size        (latency)
#   3. perf stat : page walks for a few chosen points, counted ONLY during the timed part
# Needs sudo: 2 MB pages (MAP_HUGETLB) must be reserved first. Without sudo, only 4 KB pages run.

set -euo pipefail

if (( "$#" != 0 )); then
    echo "Usage: bash run_tlb.sh" >&2
    exit 1
fi

root_dir="$(cd "$(dirname "$0")"/.. && pwd)"
mkdir -p "$root_dir"/results

# P-core that runs the tests
probe_cpu=2
# 2 MB pages to reserve: biggest buffer is 1 GB = 512 pages, + some spare
num_huge_pages=600
min_huge_pages=520
# perf points (values from the sweeps, so the perf numbers match a point on the graph)
#   stride: a small step, and the biggest step of the sweep
#   chase : inside the 4 KB TLB reach, 2x past it, and far past it
stride_points=(1 1017)
chase_points=(2097152 16777216 268435456)
# P-core events (hybrid CPU --> cpu_core/ prefix)
#   TLB  : page walks, cycles spent walking, STLB hits
#   cache: loads that missed L1 / L2 / L3 (did 4 KB pages also cause MORE cache misses?)
#   all_loads: to turn every count into "per load"
perf_events=cpu_core/cycles/,cpu_core/dtlb_load_misses.walk_completed/,cpu_core/dtlb_load_misses.walk_active/,cpu_core/dtlb_load_misses.stlb_hit/
perf_events+=,cpu_core/mem_inst_retired.all_loads/,cpu_core/mem_load_retired.l1_miss/,cpu_core/mem_load_retired.l2_miss/,cpu_core/mem_load_retired.l3_miss/
# 2nd perf run per point: cycles spent WAITING for data (they can not share counters with the events above)
#   l1d_pending.load_cycles          : waiting for data from beyond L1 (L2, L3 or RAM)
#   ..cycles_with_demand_data_rd     : waiting for data from beyond L2 (L3 or RAM)
#   ..cycles_with_l3_miss_demand_..  : waiting for data from RAM
wait_events=cpu_core/cycles/,cpu_core/l1d_pending.load_cycles/
wait_events+=,cpu_core/offcore_requests_outstanding.cycles_with_demand_data_rd/,cpu_core/offcore_requests_outstanding.cycles_with_l3_miss_demand_data_rd/

gov_file=/sys/devices/system/cpu/cpu${probe_cpu}/cpufreq/scaling_governor
turbo_file=/sys/devices/system/cpu/intel_pstate/no_turbo
huge_file=/proc/sys/vm/nr_hugepages

# build (compiler messages -> build log)
cmake -S "$root_dir" -B "$root_dir"/build > /dev/null
cmake --build "$root_dir"/build > "$root_dir"/results/tlb_build.log 2>&1 || {
    echo "Error: build failed, see results/tlb_build.log" >&2
    exit 1
}
stride_bin="$root_dir"/build/tlb_stride
chase_bin="$root_dir"/build/tlb_chase

stride_csv="$root_dir"/results/tlb_stride.csv
chase_csv="$root_dir"/results/tlb_chase.csv
perf_csv="$root_dir"/results/tlb_perf.csv
log_file_name="$root_dir"/results/tlb.log

# interactive: ask for the password; otherwise only tune if sudo needs no password
can_tune=no
if [[ -t 0 ]]; then
    sudo -v && can_tune=yes
elif sudo -n true 2> /dev/null; then
    can_tune=yes
fi

orig_gov=""
orig_turbo=""
orig_huge=""
orig_power_profile=""
fifo_dir=""

if [[ "$can_tune" == "yes" ]]; then
    orig_gov=$(cat "$gov_file")
    orig_turbo=$(cat "$turbo_file")
    orig_huge=$(cat "$huge_file")
fi

restore() {
    if [[ -n "$fifo_dir" ]]; then
        rm -rf "$fifo_dir"
    fi
    if [[ -n "$orig_power_profile" ]]; then
        powerprofilesctl set "$orig_power_profile" 2> /dev/null || true
    fi
    if [[ "$can_tune" == "yes" ]]; then
        # || true: if one restore fails, still try the others
        echo "$orig_gov" | sudo tee "$gov_file" > /dev/null || true
        echo "$orig_turbo" | sudo tee "$turbo_file" > /dev/null || true
        echo "$orig_huge" | sudo tee "$huge_file" > /dev/null || true
        echo "restored: governor=$orig_gov, no_turbo=$orig_turbo, nr_hugepages=$orig_huge" >&2
    fi
}
trap restore EXIT

# write a value, then read it back: a failed write would silently spoil the result
set_and_check() {
    local value="$1"
    local file="$2"
    echo "$value" | sudo tee "$file" > /dev/null
    if [[ "$(cat "$file")" != "$value" ]]; then
        echo "Error: could not set $file to $value" >&2
        exit 1
    fi
}

tune() {
    # power profile first: changing it can overwrite the governor and turbo settings
    if command -v powerprofilesctl > /dev/null; then
        orig_power_profile=$(powerprofilesctl get)
        powerprofilesctl set performance
    fi
    set_and_check performance "$gov_file"
    set_and_check 1 "$turbo_file"
}

reserve_huge_pages() {
    echo "$num_huge_pages" | sudo tee "$huge_file" > /dev/null
    # Linux may give fewer if free memory is split up: compact memory once and try again
    if (( $(cat "$huge_file") < min_huge_pages )); then
        echo 1 | sudo tee /proc/sys/vm/compact_memory > /dev/null
        echo "$num_huge_pages" | sudo tee "$huge_file" > /dev/null
    fi
    local got
    got=$(cat "$huge_file")
    if (( got < min_huge_pages )); then
        echo "Error: only $got huge pages reserved, need $min_huge_pages. Close programs and try again." >&2
        exit 1
    fi
    echo "reserved huge pages: $got" | tee -a "$log_file_name" >&2
}

# perf stat for one point: the program turns counting on/off itself (perf_counting in utils),
# so only the timed part is counted, not filling the buffer or building the chain.
# Output rows: test,page_mode,point,event,value
# prefix: added to every event name, so the "cycles" of the 2 runs stay apart
perf_point() {
    local test_name="$1"
    local bin="$2"
    local mode="$3"
    local point="$4"
    local events="$5"
    local prefix="$6"
    local perf_out="$fifo_dir"/perf_out.csv
    PERF_CTL_FD=$ctl_fd PERF_ACK_FD=$ack_fd \
        perf stat -x, -o "$perf_out" -D -1 --control fd:"$ctl_fd","$ack_fd" -e "$events" \
        -- taskset -c "$probe_cpu" "$bin" "$mode" "$point" \
        > /dev/null 2>> "$log_file_name"
    # perf -x, line: value,unit,event,... ; skip comments and empty lines
    awk -F, -v t="$test_name" -v m="$mode" -v p="$point" -v pre="$prefix" \
        '$0 !~ /^#/ && NF > 2 { sub(/^cpu_core\//, "", $3); sub(/\/$/, "", $3); print t "," m "," p "," pre $3 "," $1 }' \
        "$perf_out" >> "$perf_csv"
}

{
    echo "date: $(date -Is) probe_cpu=$probe_cpu"
    echo "THP setting: $(cat /sys/kernel/mm/transparent_hugepage/enabled)"
} > "$log_file_name"

mode_list=(small)
if [[ "$can_tune" == "yes" ]]; then
    tune
    reserve_huge_pages
    mode_list=(small huge)
else
    echo "WARNING: no sudo --> no huge pages reserved, only 4 KB pages measured" | tee -a "$log_file_name" >&2
fi
{
    echo "governor=$(cat "$gov_file") no_turbo=$(cat "$turbo_file")"
    echo "power profile: $(powerprofilesctl get 2> /dev/null || echo unknown)"
} | tee -a "$log_file_name" >&2

# 1 + 2: sweeps; stdout -> csv, stderr (page checks) -> log
"$stride_bin" --header > "$stride_csv"
"$chase_bin" --header > "$chase_csv"
for mode in "${mode_list[@]}"; do
    echo "-- tlb_stride $mode" | tee -a "$log_file_name" >&2
    taskset -c "$probe_cpu" "$stride_bin" "$mode" >> "$stride_csv" 2>> "$log_file_name"
    echo "-- tlb_chase $mode" | tee -a "$log_file_name" >&2
    taskset -c "$probe_cpu" "$chase_bin" "$mode" >> "$chase_csv" 2>> "$log_file_name"
done

# 3: perf points, talking to perf through 2 named pipes
fifo_dir=$(mktemp -d)
mkfifo "$fifo_dir"/ctl "$fifo_dir"/ack
exec {ctl_fd}<> "$fifo_dir"/ctl
exec {ack_fd}<> "$fifo_dir"/ack
echo "test,page_mode,point,event,value" > "$perf_csv"
for mode in "${mode_list[@]}"; do
    for point in "${stride_points[@]}"; do
        echo "-- perf tlb_stride $mode step=$point" | tee -a "$log_file_name" >&2
        perf_point stride "$stride_bin" "$mode" "$point" "$perf_events" ""
        perf_point stride "$stride_bin" "$mode" "$point" "$wait_events" "wait:"
    done
    for point in "${chase_points[@]}"; do
        echo "-- perf tlb_chase $mode size=$point" | tee -a "$log_file_name" >&2
        perf_point chase "$chase_bin" "$mode" "$point" "$perf_events" ""
        perf_point chase "$chase_bin" "$mode" "$point" "$wait_events" "wait:"
    done
done

echo "done: $stride_csv $chase_csv $perf_csv" >&2
