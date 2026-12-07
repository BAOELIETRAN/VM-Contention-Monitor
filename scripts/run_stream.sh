#!/usr/bin/env bash
# Phase 3 Step 1: memory bandwidth vs number of threads (STREAM-style).
# Threads are added one core at a time: P-cores first (CPUs 0-3), then LP E-cores (CPUs 4-7).
# Each thread is pinned to its own core, so "N threads" = "N cores competing for memory".
# Optional: if Intel MLC is available (MLC_BIN=/path/to/mlc or `mlc` in PATH),
# also run `mlc --max_bandwidth` as the reference ceiling.

set -euo pipefail

if (( "$#" != 0 )); then
    echo "Usage: bash run_stream.sh   (optional env: MLC_BIN=/path/to/mlc)" >&2
    exit 1
fi

root_dir="$(cd "$(dirname "$0")"/.. && pwd)"

# order in which cores are added: P-cores first, then LP E-cores
cpu_order=(0 1 2 3 4 5 6 7)
max_threads=${#cpu_order[@]}

turbo_file=/sys/devices/system/cpu/intel_pstate/no_turbo
# uncore = L3 + fabric + memory controller; its clock directly limits bandwidth -> pin it
uncore_dir=/sys/devices/system/cpu/intel_uncore_frequency/package_00_die_00
gov_files=()
for cpu in "${cpu_order[@]}"; do
    gov_files+=(/sys/devices/system/cpu/cpu${cpu}/cpufreq/scaling_governor)
done

# build
cmake -S "$root_dir" -B "$root_dir"/build > /dev/null
cmake --build "$root_dir"/build > /dev/null
stream_bin="$root_dir"/build/stream

mkdir -p "$root_dir"/results
output_file_name="$root_dir"/results/stream.csv
log_file_name="$root_dir"/results/stream.log
mlc_file_name="$root_dir"/results/mlc_max_bw.txt

# --- tuning (same pattern as run_interference.sh) --------------------------
tuned=no
if [[ -t 0 ]]; then
    sudo -v && tuned=yes
elif sudo -n true 2> /dev/null; then
    tuned=yes
fi

orig_govs=()
orig_turbo=""
orig_uncore_min=""
orig_power_profile=""
if [[ "$tuned" == "yes" ]]; then
    for gov_file in "${gov_files[@]}"; do
        orig_govs+=("$(cat "$gov_file")")
    done
    orig_turbo=$(cat "$turbo_file")
    orig_uncore_min=$(cat "$uncore_dir"/min_freq_khz)
    orig_uncore_max=$(cat "$uncore_dir"/max_freq_khz)
fi

restore() {
    if [[ -n "$orig_power_profile" ]]; then
        powerprofilesctl set "$orig_power_profile" 2> /dev/null || true
        echo "restored power profile: $orig_power_profile" >&2
    fi
    if [[ "$tuned" == "yes" ]]; then
        for i in "${!gov_files[@]}"; do
            echo "${orig_govs[$i]}" | sudo tee "${gov_files[$i]}" > /dev/null || true
        done
        echo "$orig_turbo" | sudo tee "$turbo_file" > /dev/null || true
        echo "$orig_uncore_min" | sudo tee "$uncore_dir"/min_freq_khz > /dev/null || true
        echo "restored: governors, no_turbo=$orig_turbo, uncore min=$orig_uncore_min" >&2
    fi
}
trap restore EXIT

if [[ "$tuned" == "yes" ]]; then
    for gov_file in "${gov_files[@]}"; do
        echo performance | sudo tee "$gov_file" > /dev/null
    done
    # turbo off: all-core turbo on a laptop depends on temperature -> drifting numbers
    echo 1 | sudo tee "$turbo_file" > /dev/null
    echo "$orig_uncore_max" | sudo tee "$uncore_dir"/min_freq_khz > /dev/null
    for gov_file in "${gov_files[@]}"; do
        if [[ "$(cat "$gov_file")" != "performance" ]]; then
            echo "Error: could not set $gov_file to performance" >&2
            exit 1
        fi
    done
    if command -v powerprofilesctl > /dev/null; then
        orig_power_profile=$(powerprofilesctl get)
        powerprofilesctl set performance
    fi
else
    echo "WARNING: no sudo without a password -> running WITHOUT tuning" >&2
fi

# --- experiment ------------------------------------------------------------
"$stream_bin" --header > "$output_file_name"
{
    echo "date: $(date -Is)"
    echo "tuned=$tuned no_turbo=$(cat "$turbo_file")"
    echo "uncore min/max (kHz): $(cat "$uncore_dir"/min_freq_khz)/$(cat "$uncore_dir"/max_freq_khz)"
    echo "power profile: $(powerprofilesctl get 2> /dev/null || echo unknown)"
    echo "cpu order: ${cpu_order[*]} (0-3 P-cores, 4-7 LP E-cores)"
} > "$log_file_name"

for (( num_threads = 1; num_threads <= max_threads; num_threads ++ )); do
    # OMP_PLACES="{0},{1},..." = one place per core, threads bound in that order
    places=""
    for (( i = 0; i < num_threads; i ++ )); do
        places+="{${cpu_order[$i]}},"
    done
    places="${places%,}"

    echo "== threads=$num_threads places=$places ==" | tee -a "$log_file_name" >&2
    OMP_NUM_THREADS=$num_threads OMP_PLACES="$places" OMP_PROC_BIND=close \
        "$stream_bin" \
        2> >(tee -a "$log_file_name" >&2) \
        >> "$output_file_name"
    # short pause so one run's heat/power state doesn't spill into the next
    sleep 2
done
echo "done: $output_file_name" >&2

# --- MLC reference (optional) ---------------------------------------------
mlc_bin="${MLC_BIN:-$(command -v mlc || true)}"
if [[ -n "$mlc_bin" && -x "$mlc_bin" ]]; then
    echo "== running MLC --max_bandwidth (takes a few minutes) ==" >&2
    sudo "$mlc_bin" --max_bandwidth | tee "$mlc_file_name"
else
    echo "MLC not found (set MLC_BIN=/path/to/mlc) -> skipping; plot will have no MLC line" >&2
fi
