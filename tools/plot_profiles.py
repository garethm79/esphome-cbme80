"""Plot CBME80 signal profiles as a time-height backscatter chart.

Reads the CSV written by the Home Assistant "Log ceilometer signal profile"
automation (see ../PROFILE_PLOTTING.md): one line per profile, an ISO timestamp followed
by 360 signal values. Other lines, such as the header the File integration
writes, are skipped.

    python plot_profiles.py profiles.csv
    python plot_profiles.py profiles.csv --start 2026-11-22 --end 2026-11-23 -o today.png
    python plot_profiles.py profiles.csv --max-height 3000

Requires numpy and matplotlib.
"""

import argparse
import sys
from datetime import datetime, timedelta
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.dates as mdates  # noqa: E402
import matplotlib.pyplot as plt  # noqa: E402
import numpy as np  # noqa: E402
from matplotlib.colors import LogNorm  # noqa: E402

NUM_VALUES = 360
MAX_SIGNAL = 0xFFF

# Bin edges in metres (User's Guide section 5.6.4): 160 bins of 10 m up to
# 1600 m, then 200 bins of 30 m up to 7600 m.
HEIGHT_EDGES = np.concatenate([np.arange(0, 1601, 10), np.arange(1630, 7601, 30)])
assert len(HEIGHT_EDGES) == NUM_VALUES + 1


def parse_time(text):
    t = datetime.fromisoformat(text)
    return t.replace(tzinfo=None) if t.tzinfo is None else t.astimezone().replace(tzinfo=None)


def read_profiles(paths, start, end):
    times, rows = [], []
    skipped = 0
    for path in paths:
        with open(path, encoding="utf-8", errors="replace") as f:
            for line in f:
                parts = line.strip().split(",")
                if len(parts) != NUM_VALUES + 1:
                    skipped += bool(line.strip())
                    continue
                try:
                    t = parse_time(parts[0])
                    values = [int(v) for v in parts[1:]]
                except ValueError:
                    skipped += 1
                    continue
                if (start and t < start) or (end and t >= end):
                    continue
                times.append(t)
                rows.append(values)
    if skipped:
        print(f"Skipped {skipped} unparseable line(s)", file=sys.stderr)
    order = np.argsort(times)
    return [times[i] for i in order], np.array(rows, dtype=float)[order]


def time_edges_with_gaps(times, data):
    """Column edges for pcolormesh, with blank columns where data is missing."""
    steps = np.diff([t.timestamp() for t in times])
    step = timedelta(seconds=float(np.median(steps)) if len(steps) else 30.0)
    max_gap = step * 3

    edges, columns = [times[0]], []
    for i, t in enumerate(times):
        nxt = times[i + 1] if i + 1 < len(times) else t + step
        if nxt - t > max_gap:
            edges.append(t + step)
            columns.append(data[i])
            edges.append(nxt)
            columns.append(np.full(NUM_VALUES, np.nan))
        else:
            edges.append(nxt)
            columns.append(data[i])
    if np.isnan(columns[-1]).all():
        edges.pop()
        columns.pop()
    return edges, np.array(columns)


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("csv", nargs="+", type=Path, help="profile CSV file(s)")
    parser.add_argument("-o", "--output", type=Path, help="PNG to write (default: next to the first CSV)")
    parser.add_argument("--start", type=parse_time, help="first time to include, e.g. 2026-11-22 or 2026-11-22T06:00")
    parser.add_argument("--end", type=parse_time, help="time to stop at (exclusive)")
    parser.add_argument("--max-height", type=float, default=7600, help="top of the chart in metres (default 7600)")
    parser.add_argument("--title", default="Ceilometer backscatter")
    args = parser.parse_args()

    times, data = read_profiles(args.csv, args.start, args.end)
    if not times:
        sys.exit("No profiles found in the selected range")

    edges, columns = time_edges_with_gaps(times, data)
    # A log scale can't show 0; nudge zeros below vmin so they get the "under" colour, not "bad".
    columns = np.where(columns < 1, 0.5, columns)
    masked = np.ma.masked_invalid(columns.T)

    cmap = plt.get_cmap("viridis").copy()
    cmap.set_bad("white")  # no data
    cmap.set_under("#20002a")  # zero signal

    fig, ax = plt.subplots(figsize=(14, 6), constrained_layout=True)
    mesh = ax.pcolormesh(
        edges, HEIGHT_EDGES, masked, cmap=cmap, norm=LogNorm(vmin=1, vmax=MAX_SIGNAL), shading="flat"
    )
    ax.set_ylim(0, args.max_height)
    ax.set_ylabel("Height (m)")
    ax.set_title(f"{args.title}: {times[0]:%Y-%m-%d %H:%M} to {times[-1]:%Y-%m-%d %H:%M}")
    locator = mdates.AutoDateLocator()
    ax.xaxis.set_major_locator(locator)
    ax.xaxis.set_major_formatter(mdates.ConciseDateFormatter(locator))
    fig.colorbar(mesh, ax=ax, label="Signal (0-4095, log scale)", extend="min")

    output = args.output or args.csv[0].with_suffix(".png")
    fig.savefig(output, dpi=150)
    print(f"Wrote {output} ({len(times)} profiles)")


if __name__ == "__main__":
    main()
