import sys
from pathlib import Path
import pandas as panda
import matplotlib.pyplot as plt

# check arguments
if len(sys.argv) != 2:
    print("Usage: python3 plot_numa.py <input_file_name>", file=sys.stderr)
    sys.exit(1)

input_file_path = Path(sys.argv[1])
if not input_file_path.is_file() or input_file_path.suffix.lower() != ".csv":
    print("Error: Input file does not exist or is not csv. Try again!", file=sys.stderr)
    sys.exit(1)

panda_dataframe = panda.read_csv(input_file_path)

# median over the repeated runs of each (cpu node, memory node, size)
median_df = (panda_dataframe
             .groupby(["cpu_node", "mem_node", "buffer_size"], as_index=False)["ns_per_load"]
             .median())
cpu_nodes = sorted(median_df["cpu_node"].unique())
mem_nodes = sorted(median_df["mem_node"].unique())
# the biggest size: data comes from RAM --> this is the local vs remote number
ram_size = median_df["buffer_size"].max()

KB = 1024
MB = 1024 * KB
# lines: one color per CPU node (solid = local, dashed = remote); bars: local vs remote
colors = plt.rcParams["axes.prop_cycle"].by_key()["color"]
cpu_colors = {cpu: colors[i % len(colors)] for i, cpu in enumerate(cpu_nodes)}
type_colors = {"local": "tab:green", "remote": "tab:red"}

fig, (ax_curve, ax_bar) = plt.subplots(1, 2, figsize=(14, 5))

# 1. latency vs size: solid = local memory, dashed = remote memory
for cpu in cpu_nodes:
    for mem in mem_nodes:
        rows = median_df[(median_df["cpu_node"] == cpu) & (median_df["mem_node"] == mem)]
        if rows.empty:
            continue
        local = (cpu == mem)
        ax_curve.plot(rows["buffer_size"], rows["ns_per_load"], "o-" if local else "o--",
                      markersize=3, color=cpu_colors[cpu],
                      label=f"CPU node {cpu} -> memory node {mem} ({'local' if local else 'remote'})")
ax_curve.set_xscale("log", base=2)
size_ticks = [size for size in (4 * KB, 64 * KB, 1 * MB, 16 * MB, 256 * MB)
              if median_df["buffer_size"].min() <= size <= ram_size]
ax_curve.set_xticks(size_ticks)
ax_curve.set_xticklabels([f"{size // MB} MB" if size >= MB else f"{size // KB} KB" for size in size_ticks])
ax_curve.set_title("random pointer chase: k = p[k]")
ax_curve.set_xlabel("array size = memory the chase runs through\n"
                    "(small: data in the caches, same for every node; big: data from RAM)")
ax_curve.set_ylabel("latency per step (ns)")
ax_curve.set_ylim(bottom=0)
ax_curve.grid(alpha=0.3)
ax_curve.legend(fontsize=8)

# 2. RAM latency per pair, and how much slower than local
ram_df = median_df[median_df["buffer_size"] == ram_size]
bar_labels, bar_values, bar_colors, summary_rows = [], [], [], []
for cpu in cpu_nodes:
    local_rows = ram_df[(ram_df["cpu_node"] == cpu) & (ram_df["mem_node"] == cpu)]
    local_ns = local_rows["ns_per_load"].iloc[0] if not local_rows.empty else float("nan")
    for mem in mem_nodes:
        rows = ram_df[(ram_df["cpu_node"] == cpu) & (ram_df["mem_node"] == mem)]
        if rows.empty:
            continue
        ns = rows["ns_per_load"].iloc[0]
        ratio = ns / local_ns
        bar_labels.append(f"CPU {cpu}\nmem {mem}")
        bar_values.append(ns)
        bar_colors.append(type_colors["local" if cpu == mem else "remote"])
        summary_rows.append({"cpu_node": cpu, "mem_node": mem,
                             "type": "local" if cpu == mem else "remote",
                             "ram_latency_ns": ns, "x_local": ratio})
bars = ax_bar.bar(bar_labels, bar_values, color=bar_colors)
for bar, row in zip(bars, summary_rows):
    ax_bar.text(bar.get_x() + bar.get_width() / 2, bar.get_height(),
                f"{row['ram_latency_ns']:.0f} ns\n{row['x_local']:.2f}x local",
                ha="center", va="bottom", fontsize=8)
ax_bar.set_title(f"RAM latency at {ram_size // MB} MB (median of runs)")
ax_bar.set_xlabel("CPU node the chase runs on, memory node its data is on")
ax_bar.set_ylabel("latency per step (ns)")
ax_bar.set_ylim(0, max(bar_values) * 1.25)
ax_bar.grid(alpha=0.3, axis="y")
ax_bar.legend(handles=[plt.Rectangle((0, 0), 1, 1, color=color) for color in type_colors.values()],
              labels=list(type_colors.keys()), loc="upper right")

num_runs = panda_dataframe["run"].nunique()
if len(mem_nodes) < 2:
    fig.suptitle(f"Local vs remote memory: only 1 memory node here, no remote memory ({num_runs} runs)")
else:
    fig.suptitle(f"Local vs remote memory ({num_runs} runs per pair)")

summary = panda.DataFrame(summary_rows)
print(summary.to_string(index=False, float_format=lambda x: f"{x:.2f}"))

output_path = input_file_path.with_suffix(".png")
fig.savefig(output_path, dpi=150, bbox_inches="tight")
print(f"saved {output_path}")
