"""Phase 3 Step 1: plot STREAM bandwidth vs number of threads.

Reads  results/stream.csv          (num_threads,kernel,rep,gb_per_s)
       results/mlc_max_bw.txt      (optional, output of `mlc --max_bandwidth`)
Writes results/stream.png and prints a summary table.
"""

import re
from pathlib import Path

import matplotlib.pyplot as plt
import pandas as pd

root_dir = Path(__file__).resolve().parent.parent
csv_path = root_dir / "results" / "stream.csv"
mlc_path = root_dir / "results" / "mlc_max_bw.txt"
png_path = root_dir / "results" / "stream.png"

# LPDDR5X-8533 on a 128-bit bus: 8533e6 transfers/s * 16 bytes
theoretical_gb_per_s = 8533e6 * 16 / 1e9
num_p_cores = 4
kernel_order = ["copy", "scale", "add", "triad"]


def read_mlc(path):
    """Return {label: GB/s} from `mlc --max_bandwidth` output (MLC reports MB/s)."""
    if not path.exists():
        return {}
    results = {}
    for line in path.read_text().splitlines():
        match = re.match(r"^\s*(ALL Reads|\d:\d Reads-Writes|Stream-triad like)\s*:\s*([\d.]+)", line)
        if match:
            results[match.group(1)] = float(match.group(2)) / 1000
    return results


data = pd.read_csv(csv_path)
summary = (
    data.groupby(["num_threads", "kernel"])["gb_per_s"]
    .agg(best="max", median="median", min="min")
    .reset_index()
)
summary["median_per_thread"] = summary["median"] / summary["num_threads"]
mlc = read_mlc(mlc_path)

fig, (ax_total, ax_per_thread) = plt.subplots(1, 2, figsize=(13, 5))

for kernel in kernel_order:
    rows = summary[summary["kernel"] == kernel].sort_values("num_threads")
    if rows.empty:
        continue
    # line = median, band = min..best over the reps
    (line,) = ax_total.plot(rows["num_threads"], rows["median"], marker="o", label=kernel)
    ax_total.fill_between(rows["num_threads"], rows["min"], rows["best"], color=line.get_color(), alpha=0.15)
    ax_per_thread.plot(rows["num_threads"], rows["median_per_thread"], marker="o", label=kernel)

# reference ceilings
ax_total.axhline(theoretical_gb_per_s, linestyle="--", color="black", linewidth=1)
ax_total.text(1, theoretical_gb_per_s, f"theoretical {theoretical_gb_per_s:.0f} GB/s",
              va="bottom", fontsize=8)
for label, style in [("ALL Reads", ":"), ("Stream-triad like", "-.")]:
    if label in mlc:
        ax_total.axhline(mlc[label], linestyle=style, color="gray", linewidth=1)
        ax_total.text(1, mlc[label], f"MLC {label} {mlc[label]:.0f} GB/s",
                      va="bottom", fontsize=8, color="gray")

max_threads = int(summary["num_threads"].max())
for ax in (ax_total, ax_per_thread):
    # P-cores | LP E-cores boundary
    if max_threads > num_p_cores:
        ax.axvline(num_p_cores + 0.5, linestyle="--", color="gray", linewidth=1)
        ax.text(num_p_cores + 0.55, 0.02, "E-cores →", transform=ax.get_xaxis_transform(),
                fontsize=8, color="gray")
    ax.set_xticks(range(1, max_threads + 1))
    ax.set_xlabel("threads (1 per core)")
    ax.set_ylim(bottom=0)
    ax.grid(alpha=0.3)
    ax.legend()

ax_total.set_ylabel("total bandwidth (GB/s)")
ax_total.set_title("Total bandwidth (median, band = min..best)")
ax_per_thread.set_ylabel("bandwidth per thread (GB/s)")
ax_per_thread.set_title("Bandwidth per thread (median / threads)")

fig.tight_layout()
fig.savefig(png_path, dpi=150)

# --- summary table -----------------------------------------------------------
pd.set_option("display.width", 120)
table = summary.pivot(index="num_threads", columns="kernel", values="median")[
    [k for k in kernel_order if k in summary["kernel"].unique()]
]
print("median GB/s:")
print(table.round(1))
print("\nbest GB/s:")
print(summary.pivot(index="num_threads", columns="kernel", values="best")[table.columns].round(1))
print("\nmedian speedup vs 1 thread:")
print((table / table.iloc[0]).round(2))
if mlc:
    print("\nMLC max bandwidth (GB/s):")
    for label, value in mlc.items():
        print(f"  {label:20s} {value:.1f}")
print(f"\ntheoretical: {theoretical_gb_per_s:.1f} GB/s")
print(f"saved: {png_path}")
