#!/usr/bin/env bash
# Phase 3 Step 2: is bw_probe stable on a quiet machine?
# 3 power settings x 3 gaps, 100 calls each:
#   default: machine as it is (power saving on)
#   uncore : ONLY the uncore clock is pinned --> tests if the memory path slowing down is the cause
#   tuned  : uncore + governor + turbo off + performance profile + no deep idle
# Without sudo, only "default" runs.

set -euo pipefail

if (( "$#" != 0 )); then
    echo "Usage: bash run_bw_probe_stability.sh" >&2
    exit 1
fi

root_dir="$(cd "$(dirname "$0")"/.. && pwd)"

# P-core that runs the probe
probe_cpu=2
gap_list=(none busy sleep)

gov_file=/sys/devices/system/cpu/cpu${probe_cpu}/cpufreq/scaling_governor
turbo_file=/sys/devices/system/cpu/intel_pstate/no_turbo
uncore_dir=/sys/devices/system/cpu/intel_uncore_frequency/package_00_die_00

# build
cmake -S "$root_dir" -B "$root_dir"/build > /dev/null
cmake --build "$root_dir"/build > /dev/null
bench_bin="$root_dir"/build/bw_probe_stability

mkdir -p "$root_dir"/results
output_file_name="$root_dir"/results/bw_probe_stability.csv
log_file_name="$root_dir"/results/bw_probe_stability.log

# interactive: ask for the password; otherwise only tune if sudo needs no password
can_tune=no
if [[ -t 0 ]]; then
    sudo -v && can_tune=yes
elif sudo -n true 2> /dev/null; then
    can_tune=yes
fi

orig_gov=""
orig_turbo=""
orig_uncore_min=""
orig_power_profile=""
latency_hold_pid=""

if [[ "$can_tune" == "yes" ]]; then
    orig_gov=$(cat "$gov_file")
    orig_turbo=$(cat "$turbo_file")
    orig_uncore_min=$(cat "$uncore_dir"/min_freq_khz)
fi

restore() {
    if [[ -n "$latency_hold_pid" ]]; then
        sudo kill "$latency_hold_pid" 2> /dev/null || true
    fi
    if [[ -n "$orig_power_profile" ]]; then
        powerprofilesctl set "$orig_power_profile" 2> /dev/null || true
    fi
    if [[ "$can_tune" == "yes" ]]; then
        # || true: if one restore fails, still try the others
        echo "$orig_gov" | sudo tee "$gov_file" > /dev/null || true
        echo "$orig_turbo" | sudo tee "$turbo_file" > /dev/null || true
        echo "$orig_uncore_min" | sudo tee "$uncore_dir"/min_freq_khz > /dev/null || true
        echo "restored: governor=$orig_gov, no_turbo=$orig_turbo, uncore min=$orig_uncore_min" >&2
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

pin_uncore() {
    set_and_check "$(cat "$uncore_dir"/max_freq_khz)" "$uncore_dir"/min_freq_khz
}

tune_the_rest() {
    # power profile first: changing it can overwrite the governor and turbo settings
    if command -v powerprofilesctl > /dev/null; then
        orig_power_profile=$(powerprofilesctl get)
        powerprofilesctl set performance
    fi
    set_and_check performance "$gov_file"
    set_and_check 1 "$turbo_file"
    # cores avoid deep idle while this file is held open with value 0
    sudo bash -c 'exec 3> /dev/cpu_dma_latency; printf "\x00\x00\x00\x00" >&3; exec sleep infinity' &
    latency_hold_pid=$!
    sleep 0.5
}

# 100 calls per gap; stdout -> csv rows tagged with the setting, stderr -> screen + log
run_setting() {
    local setting="$1"
    {
        echo "== setting=$setting =="
        echo "governor=$(cat "$gov_file") no_turbo=$(cat "$turbo_file")"
        echo "uncore min/max (kHz): $(cat "$uncore_dir"/min_freq_khz)/$(cat "$uncore_dir"/max_freq_khz)"
        echo "power profile: $(powerprofilesctl get 2> /dev/null || echo unknown)"
    } | tee -a "$log_file_name" >&2
    for gap in "${gap_list[@]}"; do
        echo "-- gap=$gap" | tee -a "$log_file_name" >&2
        taskset -c "$probe_cpu" "$bench_bin" "$gap" \
            2> >(tee -a "$log_file_name" >&2) \
            | sed "s/^/$setting,/" >> "$output_file_name"
    done
}

echo "setting,$("$bench_bin" --header)" > "$output_file_name"
echo "date: $(date -Is) probe_cpu=$probe_cpu" > "$log_file_name"

run_setting default
if [[ "$can_tune" == "yes" ]]; then
    pin_uncore
    run_setting uncore
    tune_the_rest
    run_setting tuned
else
    echo "WARNING: no sudo --> only the default setting was measured" | tee -a "$log_file_name" >&2
fi

echo "done: $output_file_name" >&2
