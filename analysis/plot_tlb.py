import sys
from pathlib import Path
import pandas as panda
import matplotlib.pyplot as plt

# check arguments
if len(sys.argv) != 2:
    print("Usage: python3 plot_tlb.py <results_dir>", file=sys.stderr)
    sys.exit(1)

results_dir = Path(sys.argv[1])
stride_path = results_dir / "tlb_stride.csv"
chase_path = results_dir / "tlb_chase.csv"
perf_path = results_dir / "tlb_perf.csv"
for path in (stride_path, chase_path):
    if not path.is_file():
        print(f"Error: {path} does not exist. Run scripts/run_tlb.sh first!", file=sys.stderr)
        sys.exit(1)

stride_df = panda.read_csv(stride_path)
chase_df = panda.read_csv(chase_path)

# same color per page size in every plot
mode_colors = {"small": "tab:red", "huge": "tab:blue"}
mode_labels = {"small": "4 KB pages", "huge": "2 MB pages"}

# P-core sizes (Lunar Lake): caches, and TLB reach for 4 KB pages
KB = 1024
MB = 1024 * KB
cache_lines = {"L1 48K": 48 * KB, "L2 2.5M": 2.5 * MB, "L3 12M": 12 * MB}
reach_lines = {"L1 dTLB reach 512K": 512 * KB, "STLB reach ~8M": 8 * MB}

fig, (ax_stride, ax_chase) = plt.subplots(1, 2, figsize=(14, 5))

# 1. stride: throughput
for mode, color in mode_colors.items():
    rows = stride_df[stride_df["page_mode"] == mode].sort_values("step_size")
    if rows.empty:
        continue
    ax_stride.plot(rows["step_size"], rows["increments_per_second"] / 1e9,
                   ".", markersize=3, color=color, label=mode_labels[mode])
ax_stride.set_title("for (i = 0; i < N * step; i += step) a[i]++   (N = 8192)")
ax_stride.set_xlabel("step (ints) = gap between 2 accesses\n"
                     "step 1024 = 4 KB apart --> every access is on a new 4 KB page")
ax_stride.set_ylabel("increments per second (10^9)")
ax_stride.set_ylim(bottom=0)
ax_stride.grid(alpha=0.3)
ax_stride.legend()

# 2. chase: latency
for mode, color in mode_colors.items():
    rows = chase_df[chase_df["page_mode"] == mode].sort_values("array_size_bytes")
    if rows.empty:
        continue
    ax_chase.plot(rows["array_size_bytes"], rows["ns_per_step"],
                  "o-", markersize=3, color=color, label=mode_labels[mode])
for name, size in cache_lines.items():
    ax_chase.axvline(size, color="gray", linestyle="--", linewidth=0.8)
    ax_chase.text(size, 1.0, f" {name}", transform=ax_chase.get_xaxis_transform(),
                  va="top", fontsize=8, color="gray")
# different heights so the labels do not overlap
for (name, size), height in zip(reach_lines.items(), (0.8, 0.65)):
    ax_chase.axvline(size, color="tab:red", linestyle=":", linewidth=0.8)
    ax_chase.text(size, height, f" {name}", transform=ax_chase.get_xaxis_transform(),
                  va="top", fontsize=8, color="tab:red")
ax_chase.set_xscale("log", base=2)
# readable sizes on the x axis instead of 2^n
size_ticks = [16 * KB, 256 * KB, 4 * MB, 64 * MB, 1024 * MB]
ax_chase.set_xticks(size_ticks)
ax_chase.set_xticklabels(["16 KB", "256 KB", "4 MB", "64 MB", "1 GB"])
ax_chase.set_title("random pointer chase: k = p[k]")
ax_chase.set_xlabel("array size = memory the chase runs through\n"
                    "(bigger array --> more pages to translate, and data from slower caches / RAM)")
ax_chase.set_ylabel("latency per step (ns)")
ax_chase.set_ylim(bottom=0)
ax_chase.grid(alpha=0.3)
ax_chase.legend(loc="center left")

# 3. perf table: one row per test/point/page mode, every count turned into "per load"
#    so 4 KB and 2 MB can be compared directly (chase: 1 step = 1 load)
perf_events_needed = ["cycles", "dtlb_load_misses.walk_completed", "dtlb_load_misses.walk_active",
                      "dtlb_load_misses.stlb_hit", "mem_inst_retired.all_loads",
                      "mem_load_retired.l1_miss", "mem_load_retired.l2_miss", "mem_load_retired.l3_miss",
                      # 2nd perf run: cycles waiting for data
                      "wait:cycles", "wait:l1d_pending.load_cycles",
                      "wait:offcore_requests_outstanding.cycles_with_demand_data_rd",
                      "wait:offcore_requests_outstanding.cycles_with_l3_miss_demand_data_rd"]
if perf_path.is_file():
    perf_df = panda.read_csv(perf_path)
    # "<not counted>" etc. --> NaN
    perf_df["value"] = panda.to_numeric(perf_df["value"], errors="coerce")
    table = perf_df.pivot_table(index=["test", "point", "page_mode"], columns="event",
                                values="value", sort=False)
    missing = [event for event in perf_events_needed if event not in table.columns]
    if missing:
        print(f"Error: {perf_path} has no {missing}. Run scripts/run_tlb.sh again!", file=sys.stderr)
        sys.exit(1)
    loads = table["mem_inst_retired.all_loads"]
    cycles_per_load = table["cycles"] / loads
    # the waiting counters come from a 2nd run: take their share of that run's cycles,
    # then turn it into cycles per load of the 1st run
    def wait_cycles_per_load(event):
        return table[f"wait:{event}"] / table["wait:cycles"] * cycles_per_load
    summary = panda.DataFrame({
        # total time per load, and the part of it spent on page walks
        "cycles_per_load": cycles_per_load,
        "walk_cycles_per_load": table["dtlb_load_misses.walk_active"] / loads,
        "walk_cycles_percent": 100 * table["dtlb_load_misses.walk_active"] / table["cycles"],
        # time per load spent waiting for data from beyond L1 / beyond L2 / RAM
        "wait_beyond_l1_per_load": wait_cycles_per_load("l1d_pending.load_cycles"),
        "wait_beyond_l2_per_load": wait_cycles_per_load("offcore_requests_outstanding.cycles_with_demand_data_rd"),
        "wait_ram_per_load": wait_cycles_per_load("offcore_requests_outstanding.cycles_with_l3_miss_demand_data_rd"),
        # how often translation missed the TLBs
        "page_walks_per_1k_loads": 1000 * table["dtlb_load_misses.walk_completed"] / loads,
        "stlb_hits_per_1k_loads": 1000 * table["dtlb_load_misses.stlb_hit"] / loads,
        # how often the DATA missed each cache level
        "l1_miss_percent": 100 * table["mem_load_retired.l1_miss"] / loads,
        "l2_miss_percent": 100 * table["mem_load_retired.l2_miss"] / loads,
        "l3_miss_percent": 100 * table["mem_load_retired.l3_miss"] / loads,
    })
    print(summary.to_string(float_format=lambda x: f"{x:,.1f}"))

    cell_text = [[f"{test}", f"{point:,}", mode_labels.get(mode, mode),
                  f"{row.cycles_per_load:.1f}",
                  f"{row.walk_cycles_per_load:.1f} ({row.walk_cycles_percent:.0f}%)",
                  # each wait: cycles per load, and (share of all cycles)
                  *[f"{cycles:.1f} ({100 * cycles / row.cycles_per_load:.0f}%)"
                    for cycles in (row.wait_beyond_l1_per_load, row.wait_beyond_l2_per_load,
                                   row.wait_ram_per_load)]]
                 for (test, point, mode), row in summary.iterrows()]
    col_labels = ["test", "step / size", "pages", "cycles\nper load", "page walk\ncycles/load",
                  "wait beyond L1\ncycles/load", "wait beyond L2\ncycles/load", "wait for RAM\ncycles/load"]
    fig.subplots_adjust(bottom=0.45)
    table_ax = fig.add_axes([0.01, 0.04, 0.98, 0.30])
    table_ax.axis("off")
    perf_table = table_ax.table(cellText=cell_text, colLabels=col_labels, loc="center")
    perf_table.auto_set_font_size(False)
    perf_table.set_fontsize(8)
    # taller header row for the 2-line labels
    for col in range(len(col_labels)):
        perf_table[0, col].set_height(perf_table[0, col].get_height() * 1.8)
    fig.text(0.5, 0.02,
             "cycles/load = cycles spent per load (chase: 1 step = 1 load); (%) = share of all cycles.  "
             "The wait columns are nested (beyond L1 includes beyond L2, which includes RAM), "
             "and a page walk can overlap with waiting, so the columns do not add up.",
             ha="center", fontsize=8, color="dimgray")
else:
    print(f"Note: {perf_path} not found, no perf table", file=sys.stderr)

fig.suptitle("4 KB vs 2 MB pages")
output_path = results_dir / "tlb.png"
fig.savefig(output_path, dpi=150, bbox_inches="tight")
print(f"saved {output_path}")
