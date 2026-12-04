#!/usr/bin/env bash
# Phase 2 Step 5: shared-L3 interference.
# Cache probe on one P-core, cache thrasher on another P-core that shares the same L3.
# For each probe size: thrasher off -> on -> off (A-B-A), 100 probe calls per phase.

set -euo pipefail

if (( "$#" != 0 )); then
    echo "Usage: bash run_interference.sh" >&2
    exit 1
fi

root_dir="$(cd "$(dirname "$0")"/.. && pwd)"

# CPUs 2 and 3 are P-cores that share the 12 MB L3 (see .../cache/index3/shared_cpu_list)
probe_cpu=2
thrasher_cpu=3

turbo_file=/sys/devices/system/cpu/intel_pstate/no_turbo
# uncore = L3 + ring + memory controller; its clock changes with memory traffic,
# which changes probe latency on its own -> pin it (min = max) for a fair comparison
uncore_dir=/sys/devices/system/cpu/intel_uncore_frequency/package_00_die_00
gov_files=(
    /sys/devices/system/cpu/cpu${probe_cpu}/cpufreq/scaling_governor
    /sys/devices/system/cpu/cpu${thrasher_cpu}/cpufreq/scaling_governor
)

# build
cmake -S "$root_dir" -B "$root_dir"/build > /dev/null
cmake --build "$root_dir"/build > /dev/null
probe_bin="$root_dir"/build/probe_stability
thrasher_bin="$root_dir"/build/thrasher

# output: csv = data, log = calibration lines + phase markers
mkdir -p "$root_dir"/results
output_file_name="$root_dir"/results/interference.csv
log_file_name="$root_dir"/results/interference.log

# --- CPU tuning (governor + turbo) ---------------------------------------
# interactive: ask for the password; non-interactive: only tune if sudo needs no password
tuned=no
if [[ -t 0 ]]; then
    sudo -v && tuned=yes
elif sudo -n true 2> /dev/null; then
    tuned=yes
fi

orig_govs=()
orig_turbo=""
if [[ "$tuned" == "yes" ]]; then
    for gov_file in "${gov_files[@]}"; do
        orig_govs+=("$(cat "$gov_file")")
    done
    orig_turbo=$(cat "$turbo_file")
    orig_uncore_min=$(cat "$uncore_dir"/min_freq_khz)
    orig_uncore_max=$(cat "$uncore_dir"/max_freq_khz)
fi

thrasher_pid=""
# pid of the background process that holds /dev/cpu_dma_latency at 0
latency_hold_pid=""
orig_power_profile=""

stop_thrasher() {
    if [[ -n "$thrasher_pid" ]] && kill -0 "$thrasher_pid" 2> /dev/null; then
        kill "$thrasher_pid" 2> /dev/null || true
        wait "$thrasher_pid" 2> /dev/null || true
    fi
    thrasher_pid=""
}

restore() {
    # the thrasher must never outlive the script
    stop_thrasher
    # release the "no deep idle states" request (closing the file ends it)
    if [[ -n "$latency_hold_pid" ]]; then
        sudo kill "$latency_hold_pid" 2> /dev/null || true
        echo "released /dev/cpu_dma_latency" >&2
    fi
    # power profile back to what it was
    if [[ -n "$orig_power_profile" ]]; then
        powerprofilesctl set "$orig_power_profile" 2> /dev/null || true
        echo "restored power profile: $orig_power_profile" >&2
    fi
    if [[ "$tuned" == "yes" ]]; then
        # || true: if one restore fails, still try the others
        for i in "${!gov_files[@]}"; do
            echo "${orig_govs[$i]}" | sudo tee "${gov_files[$i]}" > /dev/null || true
        done
        echo "$orig_turbo" | sudo tee "$turbo_file" > /dev/null || true
        echo "$orig_uncore_min" | sudo tee "$uncore_dir"/min_freq_khz > /dev/null || true
        echo "restored: governors=${orig_govs[*]}, no_turbo=$orig_turbo, uncore min=$orig_uncore_min" >&2
    fi
}
trap restore EXIT

if [[ "$tuned" == "yes" ]]; then
    for gov_file in "${gov_files[@]}"; do
        echo performance | sudo tee "$gov_file" > /dev/null
    done
    echo 1 | sudo tee "$turbo_file" > /dev/null
    # pin the uncore clock: raise min up to max (max is left unchanged)
    echo "$orig_uncore_max" | sudo tee "$uncore_dir"/min_freq_khz > /dev/null
    for gov_file in "${gov_files[@]}"; do
        if [[ "$(cat "$gov_file")" != "performance" ]]; then
            echo "Error: could not set $gov_file to performance" >&2
            exit 1
        fi
    done
    if [[ "$(cat "$turbo_file")" != "1" ]]; then
        echo "Error: could not turn turbo off" >&2
        exit 1
    fi

    # --- memory-system power saving (Step 5 finding) ---
    # 1) platform power profile -> performance (limits how aggressively the SoC/memory save power)
    if command -v powerprofilesctl > /dev/null; then
        orig_power_profile=$(powerprofilesctl get)
        powerprofilesctl set performance
    fi
    # 2) PM QoS: while a process holds /dev/cpu_dma_latency open with value 0,
    #    cores avoid deep idle states -> the package can't go into deep sleep.
    #    The value is a binary 32-bit integer; the request ends when the file is closed.
    sudo bash -c 'exec 3> /dev/cpu_dma_latency; printf "\x00\x00\x00\x00" >&3; exec sleep infinity' &
    latency_hold_pid=$!
    sleep 0.5
else
    echo "WARNING: no sudo without a password -> running WITHOUT governor/turbo tuning" >&2
fi

# --- experiment ----------------------------------------------------------
echo "phase,thrasher,$("$probe_bin" --header)" > "$output_file_name"
{
    echo "date: $(date -Is)"
    echo "probe_cpu=$probe_cpu thrasher_cpu=$thrasher_cpu tuned=$tuned"
    echo "uncore min/max (kHz): $(cat "$uncore_dir"/min_freq_khz)/$(cat "$uncore_dir"/max_freq_khz)"
    echo "power profile: $(powerprofilesctl get 2> /dev/null || echo unknown)"
    echo "cpu_dma_latency held at 0: $([[ -n "$latency_hold_pid" ]] && echo yes || echo no)"
} > "$log_file_name"

# one probe run (100 calls); stdout -> csv rows tagged with phase, stderr -> screen + log
run_probe() {
    local phase="$1"
    local thrasher_state="$2"
    local size_bytes="$3"
    echo "== size=$size_bytes phase=$phase thrasher=$thrasher_state ==" | tee -a "$log_file_name" >&2
    taskset -c "$probe_cpu" "$probe_bin" "$size_bytes" \
        2> >(tee -a "$log_file_name" >&2) \
        | sed "s/^/$phase,$thrasher_state,/" >> "$output_file_name"
}

# 1 MB = L2 control (private: should NOT react); 4 MB and 6 MB live in the shared L3
size_bytes_list=(
    $(( 1 * 1024 * 1024 ))
    $(( 4 * 1024 * 1024 ))
    $(( 6 * 1024 * 1024 ))
)

# number of thrasher-on phases per size: off -> (on -> off) x on_cycles
# e.g. 3 cycles = off, on, off, on, off, on, off (7 phases, 100 probe calls each)
on_cycles=3

for size_bytes in "${size_bytes_list[@]}"; do
    phase=1
    # A: baseline
    run_probe "$phase" off "$size_bytes"

    for (( cycle = 1; cycle <= on_cycles; cycle ++ )); do
        # B: thrasher on (give it a moment to allocate its buffer and fill L3)
        phase=$(( phase + 1 ))
        taskset -c "$thrasher_cpu" "$thrasher_bin" > /dev/null 2>> "$log_file_name" &
        thrasher_pid=$!
        sleep 2
        run_probe "$phase" on "$size_bytes"
        stop_thrasher

        # A again: recovery
        phase=$(( phase + 1 ))
        sleep 1
        run_probe "$phase" off "$size_bytes"
    done
done

echo "done: $output_file_name" >&2
