# Whole-processor performance

Build the Release test executable with build.bat OTTerTests and run OTTerTests.exe --bench. Redirect stdout to save the JSON report.

The harness times the full stereo AudioProcessor callback with a single instance. It copies into a reused buffer and reserves timing storage before starting the capture. Input copying, setup and reporting are outside the measured interval. The results are wall-clock times from steady_clock with nearest-rank percentiles. Budget is block duration. Over budget counts callbacks strictly longer than that duration.

Silence and synthetic stereo programme use the default OTT Model and inactive protection and Clip. Input contains repeated kick bursts, a 432 Hz tone and deterministic noise. Each case warms for about a second. Steady captures exercise at least 512 callbacks. Live FIR rows alternate LOW between 88.3 and 135 Hz twelve times after priming both envelopes and filter history. Samples cover the replacement history fill and 50 ms fade. Between callbacks the harness times rebuildCrossoverNow separately. Rebuilds can contend with the audio thread in a real host.

## Recorded results

2026-12-15T11:00:42.451+01:00 local | Windows 11 | AMD Ryzen 9 8945HS w/ Radeon 780M Graphics | 8 physical / 16 logical | MSVC 195035721 | Release. See the [complete JSON](measurements/processor-benchmark.json) for all 52 rows.

| Case | Mode | kHz | Block | N | Mean µs | P95 µs | P99 µs | Max µs | Budget µs | Over |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| programme | Classic | 48 | 64 | 750 | 13.76 | 15.60 | 20.90 | 36.70 | 1333.33 | 0 |
| programme | Lite | 48 | 64 | 750 | 60.21 | 74.20 | 79.70 | 164.80 | 1333.33 | 0 |
| fir transition | Lite | 48 | 64 | 648 | 106.38 | 129.40 | 144.30 | 250.00 | 1333.33 | 0 |
| programme | HQ | 48 | 64 | 750 | 68.07 | 98.00 | 106.30 | 145.60 | 1333.33 | 0 |
| fir transition | HQ | 48 | 64 | 1224 | 124.98 | 174.60 | 234.80 | 332.50 | 1333.33 | 0 |
| programme | Classic | 48 | 256 | 512 | 54.28 | 66.30 | 78.60 | 87.90 | 5333.33 | 0 |
| programme | Lite | 48 | 256 | 512 | 233.31 | 252.80 | 269.80 | 388.90 | 5333.33 | 0 |
| fir transition | Lite | 48 | 256 | 168 | 413.97 | 458.50 | 502.20 | 539.10 | 5333.33 | 0 |
| programme | HQ | 48 | 256 | 512 | 268.04 | 310.50 | 331.30 | 355.70 | 5333.33 | 0 |
| fir transition | HQ | 48 | 256 | 312 | 459.66 | 523.70 | 565.10 | 600.30 | 5333.33 | 0 |
| programme | Classic | 48 | 1024 | 512 | 210.70 | 235.60 | 266.60 | 311.20 | 21333.33 | 0 |
| programme | Lite | 48 | 1024 | 512 | 1023.03 | 1251.90 | 1532.30 | 2045.80 | 21333.33 | 0 |
| programme | HQ | 48 | 1024 | 512 | 1130.98 | 1291.20 | 1427.40 | 1691.80 | 21333.33 | 0 |
| programme | Classic | 96 | 64 | 1500 | 16.43 | 22.10 | 24.70 | 31.10 | 666.67 | 0 |
| programme | Lite | 96 | 64 | 1500 | 73.54 | 99.90 | 108.90 | 157.00 | 666.67 | 0 |
| fir transition | Lite | 96 | 64 | 1284 | 120.07 | 138.40 | 153.60 | 202.40 | 666.67 | 0 |
| programme | HQ | 96 | 64 | 1500 | 74.61 | 110.20 | 134.00 | 228.40 | 666.67 | 0 |
| fir transition | HQ | 96 | 64 | 2436 | 144.81 | 192.10 | 240.20 | 374.00 | 666.67 | 0 |
| programme | Classic | 96 | 256 | 512 | 53.24 | 65.00 | 77.00 | 97.30 | 2666.67 | 0 |
| programme | Lite | 96 | 256 | 512 | 241.59 | 282.70 | 298.50 | 349.10 | 2666.67 | 0 |
| fir transition | Lite | 96 | 256 | 324 | 461.57 | 525.20 | 563.70 | 628.70 | 2666.67 | 0 |
| programme | HQ | 96 | 256 | 512 | 330.13 | 425.20 | 485.70 | 543.30 | 2666.67 | 0 |
| fir transition | HQ | 96 | 256 | 612 | 591.32 | 737.80 | 862.20 | 941.50 | 2666.67 | 0 |
| programme | Classic | 96 | 1024 | 512 | 288.74 | 378.50 | 412.70 | 453.30 | 10666.67 | 0 |
| programme | Lite | 96 | 1024 | 512 | 1138.68 | 1411.20 | 1498.60 | 1892.50 | 10666.67 | 0 |
| programme | HQ | 96 | 1024 | 512 | 1304.46 | 1509.50 | 1673.90 | 1933.70 | 10666.67 | 0 |
| clip 1x | Classic | 48 | 256 | 512 | 61.42 | 83.70 | 101.80 | 107.10 | 5333.33 | 0 |
| clip 2x | Classic | 48 | 256 | 512 | 91.14 | 114.30 | 130.40 | 162.30 | 5333.33 | 0 |
| clip 4x | Classic | 48 | 256 | 512 | 112.87 | 147.70 | 171.90 | 180.50 | 5333.33 | 0 |
| clip 8x | Classic | 48 | 256 | 512 | 143.16 | 188.10 | 230.40 | 287.90 | 5333.33 | 0 |

Observed 0 callback deadline misses over 35,216 callbacks. Largest observed deadline fraction was 79.5% (2121.10 µs, silence, HQ at 96 kHz / 256 samples). Control rebuild maxima ranged from 637.30 to 1950.40 µs.

The clip rows intentionally drive the clipper with +18 dB output trim. They include the full processor and are separate from the [isolated clipper results](measurements/clip-oversampling.md).

These timings depend on the machine, host load, scheduler and power state. The harness excludes DAW overhead and concurrent rebuild contention. Timing stays outside the CI pass criteria. The regression suite checks the deterministic statistics implementation.

## Serial multi-instance capture

Use the same Release executable and redirect the JSON output from `OTTerTests.exe --bench-multi` and `OTTerTests.exe --bench-multi --protected`. Each mode runs 1, 4 and 8 independent stereo processors at 48 and 96 kHz with 64- and 256-sample blocks in Classic, Lite and HQ. One thread invokes the instances in sequence against one shared deadline per audio block. Each has its own prepared processor, buffer and MIDI state, staggered across the same synthetic input. The timed interval includes the group of processor calls. Fixture copying, warmup and reporting occur outside it. The protected profile enables Noise Guard, Punch at 50%, Sub Protect at 60% and Adaptive Release at 60%.

2026-12-16 on Windows 11, Ryzen 9 8945HS (8 physical / 16 logical cores), MSVC 195035721, Release. Each profile has 36 cases and 29,466 timed groups. Worst percentiles and maxima below are per-row values. Deadline misses are summed across the 12 cases at each instance count. [Default JSON](measurements/processor-multi-baseline.json) · [Protected JSON](measurements/processor-multi-protected.json)

| Profile | Instances | Groups | Over budget | Worst row p99 (% of budget) | Worst row max (% of budget) |
|---|---:|---:|---:|---:|---:|
| Default | 1 | 9,822 | 0 | 29.45 | 64.07 |
| Default | 4 | 9,822 | 148 | 150.65 | 224.03 |
| Default | 8 | 9,822 | 1,316 | 189.03 | 251.55 |
| Protected | 1 | 9,822 | 0 | 20.49 | 53.05 |
| Protected | 4 | 9,822 | 8 | 91.20 | 293.95 |
| Protected | 8 | 9,822 | 862 | 149.81 | 198.22 |

Eight HQ instances at 96 kHz and 64 samples missed 543 of 1,500 deadlines with defaults and 651 of 1,500 with protection enabled. Eight Classic instances missed zero deadlines with defaults and two with protection enabled across their four cases. The two profiles ran separately. Scheduler and clock variation can affect the comparison, and the serial schedule excludes DAW routing and parallel track processing.


## Individual features and process memory

Start a fresh Windows Release test process per case. For example, run `OTTerTests.exe --bench-case clean 48000 256 1` or `OTTerTests.exe --bench-case hq 96000 64 8`. The available cases are Classic, Lite, HQ, Clean Split, M/S, Noise Guard, Punch Protect (50%) and Adaptive Release (60%). Feature cases start with Classic and enable one feature. The timing window and synthetic fixture match the serial benchmark.

The Windows [process memory counters](https://learn.microsoft.com/en-us/windows/win32/api/psapi/ns-psapi-process_memory_counters_ex) are read outside the callback, before creating instances and after processing but before destroying the fixture and instances. Extra private MiB is the change in private committed memory for the whole test process, including its buffers and timing storage. The peak working set covers the process lifetime. These are process-level measurements and include test-harness and OS effects.

Measured on December 16, 2026 on the Windows 11 Ryzen 9 8945HS machine with MSVC 195035721 in Release. The 42 fresh-process captures include three runs per row, with the 48 kHz Classic single-instance baseline repeated in both sets. [Raw timing and memory counters](measurements/processor-isolated-cases.json)

| Case | kHz | Block | Instances | Runs | Median mean µs | Median p99 µs | Max µs | Misses | Median extra private MiB | Median peak working set MiB |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| classic | 48 | 256 | 1 | 6 | 53.03 | 70.60 | 118.30 | 0 | 1.04 | 13.58 |
| clean | 48 | 256 | 1 | 3 | 54.10 | 60.20 | 181.90 | 0 | 1.05 | 13.59 |
| lite | 48 | 256 | 1 | 3 | 201.25 | 246.20 | 324.50 | 0 | 1.05 | 13.60 |
| hq | 48 | 256 | 1 | 3 | 217.01 | 268.30 | 409.90 | 0 | 1.05 | 13.60 |
| ms | 48 | 256 | 1 | 3 | 83.56 | 117.40 | 187.80 | 0 | 1.05 | 13.58 |
| guard | 48 | 256 | 1 | 3 | 53.92 | 72.50 | 116.40 | 0 | 1.04 | 13.59 |
| punch | 48 | 256 | 1 | 3 | 57.27 | 75.10 | 134.80 | 0 | 1.05 | 13.58 |
| adaptive | 48 | 256 | 1 | 3 | 61.64 | 77.90 | 144.40 | 0 | 1.04 | 13.60 |
| hq | 96 | 64 | 1 | 3 | 61.12 | 108.60 | 173.00 | 0 | 1.78 | 14.34 |
| classic | 48 | 256 | 4 | 3 | 212.36 | 255.60 | 342.00 | 0 | 2.97 | 15.49 |
| hq | 96 | 64 | 4 | 3 | 256.18 | 394.30 | 666.60 | 0 | 4.80 | 17.34 |
| classic | 48 | 256 | 8 | 3 | 431.52 | 624.70 | 688.40 | 0 | 5.72 | 18.13 |
| hq | 96 | 64 | 8 | 3 | 537.00 | 1027.10 | 2004.00 | 742 | 8.79 | 21.31 |

The eight-HQ case at 96 kHz / 64 samples missed 742 of 4,500 deadlines. At 48 kHz / 256 samples, Lite and HQ were the most expensive single-instance cases in this capture. M/S had the largest median mean of the individually enabled Classic features. Applying these numbers to a DAW depends on its routing and scheduling.
