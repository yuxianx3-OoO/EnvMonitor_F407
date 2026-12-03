import csv
import re
import sys
from pathlib import Path
from statistics import mean, median, pstdev


def filtered(values, method):
    previous = values[0]
    result = []
    for index, value in enumerate(values):
        window = values[max(0, index - 4):index + 1]
        if method == "mean5":
            current = mean(window)
        elif method == "trimmed5":
            current = mean(sorted(window)[1:-1]) if len(window) >= 3 else mean(window)
        elif method == "median5":
            current = median(window)
        elif method == "lowpass":
            current = previous + (value - previous) / 3
        else:
            raise ValueError(method)
        result.append(current)
        previous = current
    return result


def compare(source):
    rows = re.findall(r"^AGS10,(\d+),(\d+) ppb\s*$", source.read_text(encoding="utf-8-sig"), re.M)
    times = [int(stamp) for stamp, value in rows]
    values = [int(value) for stamp, value in rows]
    if len(values) < 20:
        raise ValueError("Need at least 20 TVOC samples")
    gaps = [later - earlier for earlier, later in zip(times, times[1:])]
    if min(gaps) <= 0:
        raise ValueError("Device timestamps must increase")
    interval = median(gaps) / 1000
    methods = ["mean5", "trimmed5", "median5", "lowpass"]
    curves = [filtered(values, method) for method in methods]
    with source.with_suffix(".filtered.csv").open("w", newline="", encoding="utf-8-sig") as stream:
        writer = csv.writer(stream)
        writer.writerow(["time_ms", "raw_ppb", *methods])
        writer.writerows(zip(times, values, *curves))
    print(f"samples={len(values)} span_s={(times[-1]-times[0])/1000:.3f} median_dt_s={interval:.3f}")
    print(f"range_ppb={min(values)}..{max(values)} first10_mean={mean(values[:10]):.2f} last10_mean={mean(values[-10:]):.2f}")
    print(f"gap_ms={min(gaps)}..{max(gaps)} raw_sd_ppb={pstdev(values[5:]):.3f}")
    summary = [["filter", "sd_ppb", "t50_s", "t90_s"]]
    for method, curve in zip(methods, curves):
        step = filtered([100] * 10 + [200] * 20, method)[10:]
        t50 = next(index for index, value in enumerate(step) if value >= 150) * interval
        t90 = next(index for index, value in enumerate(step) if value >= 190) * interval
        summary.append([method, round(pstdev(curve[5:]), 3), round(t50, 3), round(t90, 3)])
    with source.with_suffix(".summary.csv").open("w", newline="", encoding="utf-8-sig") as stream:
        csv.writer(stream).writerows(summary)
    for row in summary:
        print(*row, sep="\t")


if __name__ == "__main__":
    compare(Path(sys.argv[1]))
