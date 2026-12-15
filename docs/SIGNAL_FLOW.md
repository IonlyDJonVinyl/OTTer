# Signal flow

1. Save a latency-aligned copy of the input before trim. Apply In Gain to the processing path. Optional Mid/Side encodes half the sum and half the difference.
2. Split with Classic LR4 plus phase alignment, Linear Phase HQ or Lite. Keep the two original FIR delays. Stereo Link interpolates between independent and shared power envelopes for the OTT Model. Legacy interpolates smoothed gain in dB toward its peak-linked gain. Mid/Side stays independent.
3. Compute each band's upward and downward branches. An optional lift ceiling precedes Noise Guard, whose weight rises smoothly from zero at the floor to unity over Transition. Punch Protect compares fast and slow power and can relieve up to half of downward reduction, capped at 6 dB. These layers leave the model constants unchanged.
4. Apply model makeup and gain floor, then band trim. Sub Protect can move the lowest part of LOW toward its trim-only gain. Publish the existing detector and gain peaks plus the corrected band output peak before solo and mute. Mute wins over solo. Recombine and decode Mid/Side. Legacy Depth still blends with delayed, trimmed dry input.
5. Auto Gain compares trimmed delayed input and recombined output. Apply compensation, Out Gain and optional Clip. The higher clip rates reserve 32 extra samples for all paths. The dry references include this delay.
6. Mix interpolates linearly between dry and processed audio. Original Dry gives delayed input at 0%. Phase-Matched Dry rotates Classic dry through both matching allpasses. At 100% Mix only the processed signal remains.
7. Delta auditions Mix times the difference between processed wet and the neutral crossover response to untrimmed input. Legacy Depth also weights the neutral reference. Pre-v3 projects use Legacy Delta, which subtracts trimmed delayed dry before output gain and clipping and disables Auto Gain.
8. Internal and host bypass each ramp to the original delayed input, overriding Delta and all trims. Processing keeps running. The output peak measures the final signal.

The [callback review](REALTIME.md) explains FIR replacement and the timing limits of live mode changes. Select latency-changing modes while stopped.
