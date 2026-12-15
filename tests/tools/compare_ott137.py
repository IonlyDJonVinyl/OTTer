"""Compare paired baseline and fitted OTTer measurements from the Windows harness."""

import argparse
import csv
import math
from pathlib import Path
import statistics


def load(directory):
    with (directory / "static_curves.csv").open(newline="", encoding="utf-8-sig") as file:
        rows = list(csv.DictReader(file))
    result = {}
    for row in rows:
        key = (row["setting"], int(row["band"]), int(row["input_dbfs"]))
        if key in result:
            raise ValueError(f"{directory} has duplicate measurement {key}")
        result[key] = (float(row["ott_gain_db"]), abs(float(row["diff_db"])))
    return result


def stats(values):
    values = sorted(values)
    if not values:
        raise ValueError("No matching measurements")
    return f"{statistics.mean(values):.3f} / {statistics.median(values):.3f} / {values[math.ceil(0.95 * len(values)) - 1]:.3f} / {values[-1]:.3f}"


def compare(original, fitted):
    if original.keys() != fitted.keys():
        raise ValueError("Original and fit runs used different probe points")
    if any(abs(original[k][0] - fitted[k][0]) > 0.02 for k in original):
        raise ValueError("Xfer OTT reference differs between runs by more than 0.02 dB")
    training_settings = {"default", "depth 50 %", "upward 50 %", "downward 50 %"}
    selections = {
        "All": list(original),
        "Training": [k for k in original if k[0] in training_settings and k[2] % 10 == 0],
        "Held levels": [k for k in original if k[0] in training_settings and k[2] % 10 != 0],
        "Held settings": [k for k in original if k[0] not in training_settings],
        **{setting: [k for k in original if k[0] == setting] for setting in {k[0]: {} for k in original}},
    }
    print("| Probe group | Points | Baseline MAE / median / p95 / max (dB) | Fit MAE / median / p95 / max (dB) |")
    print("|---|---:|---:|---:|")
    for name, keys in selections.items():
        before = stats([original[k][1] for k in keys])
        after = stats([fitted[k][1] for k in keys])
        print(f"| {name} | {len(keys)} | {before} | {after} |")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("fit", type=Path)
    args = parser.parse_args()
    compare(load(args.baseline), load(args.fit))
