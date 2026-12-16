import sys
from pathlib import Path
import pandas as panda
import matplotlib.pyplot as plt

# check arguments
if len(sys.argv) != 2:
    print("Usage: python3 plot_bw_probe_stability.py <input_file_name>", file=sys.stderr)
    sys.exit(1)

input_file_path = Path(sys.argv[1])
if not input_file_path.is_file() or input_file_path.suffix.lower() != ".csv":
    print("Error: Input file does not exist or is not csv. Try again!", file=sys.stderr)
    sys.exit(1)

panda_dataframe = panda.read_csv(input_file_path)

# keep the order of the experiment, and the same color per gap in every subplot
settings = list(panda_dataframe["setting"].unique())
gap_colors = {"none": "tab:gray", "busy": "tab:blue", "sleep": "tab:orange"}

fig, axes = plt.subplots(1, len(settings), figsize=(5 * len(settings) + 1, 4.5),
                         sharey=True, squeeze=False)
summary_rows = []

for ax, setting in zip(axes[0], settings):
    setting_rows = panda_dataframe[panda_dataframe["setting"] == setting]
    for gap, color in gap_colors.items():
        rows = setting_rows[setting_rows["gap"] == gap]
        if rows.empty:
            continue
        gb_per_s = rows["gb_per_s"]
        # CV = std / mean: goal is a few percent on a quiet machine
        cv_percent = gb_per_s.std() / gb_per_s.mean() * 100
        summary_rows.append({
            "setting": setting,
            "gap": gap,
            "median": gb_per_s.median(),
            "mean": gb_per_s.mean(),
            "min": gb_per_s.min(),
            "max": gb_per_s.max(),
            "cv_percent": cv_percent,
        })
        ax.plot(rows["call"], gb_per_s, marker=".", linewidth=1, color=color,
                label=f"gap={gap} (CV {cv_percent:.1f}%)")
    ax.set_title(setting)
    ax.set_xlabel("call")
    ax.grid(alpha=0.3)
    ax.legend(loc="lower right", fontsize=8)

axes[0][0].set_ylabel("GB/s")
axes[0][0].set_ylim(bottom=0)
fig.suptitle("Bandwidth probe stability: 100 calls per gap")
fig.tight_layout()
output_path = input_file_path.with_suffix(".png")
fig.savefig(output_path, dpi=150)

# table for the notebook
summary = panda.DataFrame(summary_rows)
print(summary.to_string(index=False, float_format=lambda value: f"{value:.1f}"))
print(f"saved: {output_path}")
