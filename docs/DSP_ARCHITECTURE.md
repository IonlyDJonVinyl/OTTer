# DSP architecture

OTTer is a JUCE stereo or mono effect with three bands. The [signal flow](SIGNAL_FLOW.md) maps the main audio path. [Callback safety](REALTIME.md) covers buffer ownership and filter handoff. The processor chunks oversized host blocks into prepared scratch storage. FFT partitions and filter histories are already allocated when the callback starts. Parameter reads use lock-free atomics. Meter peaks publish from the processing stage to the editor.

## Filters and stereo

Classic uses a fourth-order Linkwitz–Riley split and an allpass on LOW to match the second crossover. It introduces frequency-dependent phase at zero reported crossover latency. Linear Phase Lite and HQ use symmetric FIR filters scaled in length with sample rate. The middle band is delayed input minus LOW and HIGH. The parallel dry route adds the same delay. Optional M/S encodes half the sum and difference, then decodes by adding and subtracting the processed components.

## Gain calculation

OTT Model applies the pinned Faust 1.3.1 coefficients. Legacy keeps its original peak envelope and gain law. L/R linking in OTT Model combines independent and shared detector estimates. Legacy interpolates in gain. M/S uses independent estimates. Optional detection shaping and adaptive release change the OTT Model envelope without changing its baseline constants.

The upward cap runs before Noise Guard and affects only the upward branch. Noise Guard scales that branch around the floor. Punch Protect monitors separate fast and slow power and relaxes calculated downward reduction. A custom downward limit precedes Punch Protect. Model makeup and gain bounds precede band trim. Sub Protect can restore or reduce part of LOW toward its trim-only gain. Band output meters see that correction before solo or mute. Gain meters still describe the dynamics calculation. Wet M/S trims follow band sum.

## Output and references

Auto Gain compares delayed trimmed input and the processed sum before Auto Gain, Out Gain and Clip. It leaves the manual Out Gain adjustment in place. Clip precedes Mix. Audition Gain Match, where enabled, is a separate RMS adjustment after Mix. The normal wet/dry blend is linear. Modern Delta subtracts the matching neutral crossover response and scales the residual by Mix. Legacy Delta keeps its earlier reference and gain order. Host and internal bypass use the aligned original input.

## Optional signal paths

- The optional mono/stereo aux bus supplies detector power in OTT Model. It uses its own LR4 split and follows the FIR delay. Aux audio is excluded from the programme sum.
- Kaiser-window profiles vary the FIR transition and stopband tradeoff at a fixed tap count. Profile changes use the same off-thread bank replacement and fade as cutoff changes.
- Adaptive Noise Guard uses a qualified quiet detector peak to adjust its per-band noise floor. That estimate changes only the upward gain weighting.
- Clean uses two complementary first-order TPT sections inside Classic. Neutral sum retains the source phase with zero crossover latency. The processor blends the band signals and dry reference for 50 ms when toggled.
- Optional Hard and Saturation curves share the clipper oversampling and drive stage with Soft.
- Instant or 3 ms Lookahead limiting follows Mix. Lookahead aligns output, bypass and Delta by delaying them equally. The ceiling applies to processed mixtures above 0% Mix.
