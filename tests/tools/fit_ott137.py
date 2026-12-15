"""Fit the relative gain update to the installed OTT 1.37's static CSV."""
from pathlib import Path
import csv
import sys

import numpy as np
from scipy.optimize import least_squares


def main(path):
    with Path(path).open(encoding="utf-8-sig", newline="") as file:
        rows = list(csv.DictReader(file))
    band = np.array([int(r["band"]) for r in rows])
    level = np.array([float(r["input_dbfs"]) for r in rows])
    observed = np.array([float(r["diff_db"]) for r in rows])
    setting = np.array([r["setting"] for r in rows])
    measured = {key: value for key, value in {
        "default": (1, 1, 1, 1, 1),
        "depth 50 %": (.5, 1, 1, 1, 1),
        "upward 50 %": (1, 1, .5, 1, 1),
        "downward 50 %": (1, 1, 1, .5, 1),
        "thresh 150 %": (1, 1, 1, 1, 1.5),
        "thresh 50 %": (1, 1, 1, 1, .5),
        "time 640 %": (1, 6.4, 1, 1, 1),
    }.items()}
    d, t, u, ds, shift = np.array([measured[s] for s in setting]).T
    fields = np.array([
        [-46.0171,.0552,.74786,-38.9401,.5,14.0348,35.901,-26.26,.0062,.0309,1.83819,-1.21424,.37606,.96509,.03154,.00337,23.009],
        [-46.5885,.4509,.75601,-34.8204,.530023,9.05203,36.285,-31.70,.006,.0309,1.63851,-.83224,.19373,.96161,.02205,.01634,23.743],
        [-47.4393,.0338,.74738,-41.6879,.5,14.064,35.872,-25.95,.0097,.0104,1.84440,-1.22723,.38284,.97286,.05778,-.03064,24.021],
    ])
    tu, wu, su, td, wd, mk, cap, floor, att, rel, ma, mb, mc, da, db, dc, per_shift = fields[band].T
    tu = np.minimum(np.round((tu + (shift - 1) * per_shift) * 10) / 10, 0)
    td = np.maximum(np.round((td + (shift - 1) * per_shift) * 10) / 10, -60)
    tu = np.minimum(tu, td)
    ups = d * u * su
    dns = np.minimum(1, d * (da + d * (db + d * dc)) *
                     np.interp(ds, [0,.2,.4,.6,.8,1,2], [0,.189716,.389364,.590038,.793116,1,2]))
    makeup = d * (ma + d * (mb + d * mc)) * mk
    rate = 48000
    points = 1024
    power = np.zeros((len(rows), points))
    envdb = power.copy()
    # Numerically integrate the original signal-power follower. A coherent
    # phase grid represents an integer number of tone cycles after settling.
    for k in range(3):
        frequency = [40, 470, 8000][k]
        tangent = lambda f: np.tan(np.pi * f / rate)
        lr = lambda cutoff: 1 / (1 + (tangent(frequency) / tangent(cutoff))**4)
        attenuation = [lr(88.3), (1 - lr(88.3)) * lr(2500),
                       (1 - lr(88.3)) * (1 - lr(2500))][k]
        sample_power = attenuation**2 * np.sin(2 * np.pi * frequency * np.arange(rate * 3) / rate)**2
        indices = np.linspace(rate*2, rate*3, points, endpoint=False, dtype=int)
        for time in np.unique(t[band == k]):
            mask = (band == k) & (t == time)
            a, r = -np.expm1(-1/(np.array([att[mask][0], rel[mask][0] * time]) * rate))
            e = 0.0
            envelope = np.empty(rate * 3)
            for i, p in enumerate(sample_power):
                e += (a if p > e else r) * (p - e)
                envelope[i] = e
            power[mask] = sample_power[indices]
            envdb[mask] = 10*np.log10(envelope[indices])[None, :] + level[mask, None]

    def soft(z, width):
        return width[:, None] * np.logaddexp(0, z / width[:, None])

    downcurve = soft(envdb - td[:, None], wd)

    def prediction(par, subset):
        subband = band[subset]
        new_up = ups[subset] * (1 + par[:3][subband])
        upcurve = soft((tu[subset] + par[3:6][subband])[:, None] - envdb[subset], wu[subset])
        gain = makeup[subset, None] + np.minimum(cap[subset, None], new_up[:, None] * upcurve)
        gain -= (dns[subset] * (1 + par[6] * (subband == 1)))[:, None] * downcurve[subset]
        return 10*np.log10(np.mean(power[subset] * 10**(np.maximum(gain, floor[subset, None])/10), axis=1))

    train = (level % 10 == 0) & np.isin(setting, ["default", "depth 50 %", "upward 50 %", "downward 50 %"])
    seen = np.isin(setting, ["default", "depth 50 %", "upward 50 %", "downward 50 %"])
    zero = np.zeros(7)
    baseline = prediction(zero, train)
    result = least_squares(lambda par: observed[train] + prediction(par, train) - baseline, zero,
        bounds=([-0.025]*3 + [-.75]*3 + [-.04], [.025]*3 + [.75]*3 + [.04]),
        loss="soft_l1", f_scale=.25, diff_step=1.0e-3)

    def summary(values):
        sorted_values = np.sort(np.abs(values))
        return np.round([np.mean(sorted_values), np.median(sorted_values),
                         sorted_values[int(np.ceil(.95 * len(values)) - 1)], max(sorted_values)], 4).tolist()

    print("relative slope changes, knee offsets in dB, relative mid downward change", np.round(result.x, 6))
    for name, mask in (
        ("training", train),
        ("held levels", seen & ~train),
        ("held settings", ~seen),
        ("all", np.full(len(rows), True)),
        *((str(s), setting == s) for s in np.unique(setting)),
    ):
        errors = observed[mask]
        fitted = errors + prediction(result.x, mask) - prediction(zero, mask)
        print(name, len(errors), "MAE/median/p95/max", summary(errors), "=>", summary(fitted))
    return result.x


if __name__ == "__main__":
    main(sys.argv[1])
