# Optional OTT 1.37 static fit

Measured with the installed Xfer Records OTT 1.37.0 VST3 at 48 kHz and 512 samples. The fresh baseline gain table is byte-identical to the previous capture. The default 1.3.1 model is the control. The optional profile adjusts only static gain parameters. It uses 120 training points, with 108 alternate levels and 171 points from separately held settings excluded from the fit.

| Probe group | Points | Baseline MAE / median / p95 / max (dB) | Fit MAE / median / p95 / max (dB) |
|---|---:|---:|---:|
| All | 399 | 0.317 / 0.260 / 0.943 / 1.966 | 0.241 / 0.105 / 0.924 / 1.765 |
| Training | 120 | 0.247 / 0.249 / 0.461 / 0.772 | 0.123 / 0.081 / 0.356 / 0.772 |
| Held levels | 108 | 0.237 / 0.244 / 0.434 / 0.544 | 0.117 / 0.074 / 0.346 / 0.544 |
| Held settings | 171 | 0.417 / 0.299 / 1.268 / 1.966 | 0.403 / 0.286 / 1.330 / 1.765 |
| default | 57 | 0.258 / 0.258 / 0.491 / 0.558 | 0.099 / 0.053 / 0.346 / 0.544 |
| depth 50 % | 57 | 0.220 / 0.192 / 0.481 / 0.772 | 0.123 / 0.088 / 0.481 / 0.772 |
| upward 50 % | 57 | 0.216 / 0.217 / 0.445 / 0.544 | 0.129 / 0.099 / 0.346 / 0.544 |
| downward 50 % | 57 | 0.275 / 0.294 / 0.461 / 0.558 | 0.129 / 0.056 / 0.366 / 0.387 |
| thresh 150 % | 57 | 0.211 / 0.211 / 0.485 / 0.569 | 0.187 / 0.080 / 0.439 / 0.569 |
| thresh 50 % | 57 | 0.359 / 0.304 / 0.770 / 1.001 | 0.246 / 0.159 / 0.736 / 1.001 |
| time 640 % | 57 | 0.681 / 0.547 / 1.666 / 1.966 | 0.775 / 0.617 / 1.661 / 1.765 |

The median error improves across the full set and both held groups. The held-settings p95 rises from 1.268 to 1.330 dB, and the 640% Time median rises from 0.547 to 0.617 dB. The profile therefore stays an explicit static option under Detection. The nominal timing and the default model remain 1.3.1.

See the [fit CSV](ott-1.37-fit.csv) and [full harness output](ott-1.37-fit-harness.md). The repo ships the fitting and paired-analysis scripts in tests/tools. Run the existing Windows harness twice with the installed reference, using an extra --fit137 argument on the second run, then pass the two output directories to compare_ott137.py.
