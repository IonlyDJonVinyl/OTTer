# Known limitations

- The OTT Model defaults to the fitted 1.3.1 baseline. An optional [OTT 1.37 fit](measurements/ott-1.37-fit.md) covers static measurements. Differences still vary by setting, and parity has not been established.
- Classic LR4 rotates phase and reports zero crossover latency. FIR uses delay and can ring around transients. Changing the main crossover mode can reset filter histories. Select latency-changing modes while stopped.
- Live FIR cutoff replacement uses the control timer. Offline hosts that skip message dispatch can use the prepared cutoff settings. The existing handoff can coalesce rapid successive edits.
- RMS Gain Match and Auto Gain estimate level. Perceived loudness depends on the source. Lowering a level-matched peak ceiling can change the audition result.
- Callback captures use one local machine and synthetic inputs. [Multi-instance profiling](PERFORMANCE_BENCHMARKS.md) uses a serial schedule on one thread. The [Debug CRT check](REALTIME.md) covers its monitored processor calls. Release wrapper allocation tracing and a cross-host matrix remain open.
- The lab displays captured block peaks and shared peak history where available. Those values can occur at different samples. The gain readout is not a frequency-resolved spectrum of final gain.
- External keying in FIR audio modes uses a delayed LR4 detector split. Key-band response near a crossover differs from the audio FIR. The Legacy engine continues to use internal detection.
- Narrow FIR transitions trade stopband attenuation for selectivity. Wide transitions increase overlap. Near DC the lowest Lite split can have a shifted half-amplitude point.
- Clean uses gradual first-order transitions. Individual bands retain their own phase. Both Classic and Clean histories run to support the morph, and intermediate mixes can cancel near crossover frequencies.
- Adaptive Noise Guard follows an amplitude estimate in a limited quiet range. It can respond to quiet musical material in that range and performs no source separation.
- Output limiting uses sample peaks, so inter-sample peaks can exceed the ceiling. At Mix 0% and during bypass the original can exceed the selected ceiling. Output lookahead does not advance the band compressors.
- Oversampling reduces aliasing under measured conditions. Clip includes a final reconstructed-sample clamp, and the published oversampling comparison used the original Soft curve.
