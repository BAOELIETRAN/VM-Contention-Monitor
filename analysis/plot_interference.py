import sys
from pathlib import Path
import pandas as panda
import matplotlib.pyplot as plt

# Phase 2 Step 5: probe latency over time with the thrasher off -> on -> off.

if len(sys.argv) < 2:
    print("Usage: python3 plot_interference.py <input_file_name>", file=sys.stderr)
    sys.exit(1)

input_file_path = Path(sys.argv[1])
if not input_file_path.is_file():
    print("Error: Input file does not exist. Try again!", file=sys.stderr)
    sys.exit(1)
if input_file_path.suffix.lower() != ".csv":
    print("Error: Input file is not csv format. Try again!", file=sys.stderr)
    sys.exit(1)

panda_dataframe = panda.read_csv(input_file_path)

# one continuous timeline per size: phase 1 = calls 1..100, phase 2 = 101..200, phase 3 = 201..300
calls_per_phase = panda_dataframe["call"].max()
panda_dataframe["timeline_call"] = (panda_dataframe["phase"] - 1) * calls_per_phase + panda_dataframe["call"]

sizes = sorted(panda_dataframe["buffer_size_bytes"].unique())
fig, axes = plt.subplots(len(sizes), 1, figsize=(10, 3.2 * len(sizes)), sharex=True)
if len(sizes) == 1:
    axes = [axes]

summary_rows = []
for ax, buffer_size in zip(axes, sizes):
    size_rows = panda_dataframe[panda_dataframe["buffer_size_bytes"] == buffer_size]
    size_mb = buffer_size / 1024**2

    for (phase, thrasher), phase_rows in size_rows.groupby(["phase", "thrasher"]):
        ns_per_load = phase_rows["ns_per_load"]
        median = ns_per_load.median()
        # MAD = median absolute deviation: the "typical wobble", not pulled by spikes
        mad = (ns_per_load - median).abs().median()
        summary_rows.append({
            "size_mb": size_mb,
            "phase": phase,
            "thrasher": thrasher,
            "median_ns": median,
            "mad_ns": mad,
            "min_ns": ns_per_load.min(),
            "max_ns": ns_per_load.max(),
            "cv_percent": ns_per_load.std() / ns_per_load.mean() * 100,
        })

    # raw calls: faint dots, so the noise stays visible but doesn't hide the trend
    ax.plot(size_rows["timeline_call"], size_rows["ns_per_load"], marker=".", markersize=3,
            linewidth=0.5, color="tab:blue", alpha=0.35, label="each call")
    # one median per phase, drawn as a flat line across that phase, with its value written above
    for index, ((phase, thrasher), phase_rows) in enumerate(size_rows.groupby(["phase", "thrasher"])):
        phase_median = phase_rows["ns_per_load"].median()
        x_start = phase_rows["timeline_call"].min() - 0.5
        x_end = phase_rows["timeline_call"].max() + 0.5
        ax.hlines(phase_median, x_start, x_end, colors="black", linewidth=2.2,
                  label="phase median" if index == 0 else None)
        ax.annotate(f"{phase_median:.1f}", xy=((x_start + x_end) / 2, phase_median),
                    xytext=(0, 4), textcoords="offset points",
                    ha="center", va="bottom", fontsize=8)
    # shade every thrasher-on phase (label only the first, so the legend has one entry)
    on_rows = size_rows[size_rows["thrasher"] == "on"]
    for index, (_, phase_rows) in enumerate(on_rows.groupby("phase")):
        ax.axvspan(phase_rows["timeline_call"].min() - 0.5, phase_rows["timeline_call"].max() + 0.5,
                   color="tab:red", alpha=0.12, label="thrasher on" if index == 0 else None)
    ax.set_title(f"probe buffer {size_mb:g} MB")
    ax.set_ylabel("ns per load")
    ax.set_ylim(bottom=0)
    # legend outside the plot area (right side) so it never covers a phase
    ax.legend(loc="upper left", bbox_to_anchor=(1.01, 1.0), fontsize=8)

axes[-1].set_xlabel(f"probe call ({calls_per_phase} per phase, alternating off / on)")
fig.suptitle("Shared-L3 interference: probe on CPU 2, thrasher on CPU 3")
fig.tight_layout()
fig.savefig(input_file_path.with_suffix(".png"))

summary = panda.DataFrame(summary_rows)
print(summary.to_string(index=False, float_format=lambda value: f"{value:.2f}"))

# effect size per size: average of the on-phase medians vs average of the off-phase medians
print()
for size_mb, size_summary in summary.groupby("size_mb"):
    off = size_summary[size_summary["thrasher"] == "off"]
    on = size_summary[size_summary["thrasher"] == "on"]
    off_median = off["median_ns"].mean()
    off_mad = off["mad_ns"].mean()
    on_median = on["median_ns"].mean()
    ratio = on_median / off_median
    jump_in_noise_units = (on_median - off_median) / off_mad if off_mad > 0 else float("inf")
    print(f"{size_mb:g} MB: on/off median = {ratio:.2f}x, "
          f"jump = {jump_in_noise_units:.1f} x baseline MAD")
