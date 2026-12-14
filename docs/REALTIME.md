# Audio callback safety

`processBlock` reuses scratch buffers prepared in `prepareToPlay` and splits oversized host blocks into chunks of at most 4096 samples. Mono input is duplicated inside the DSP and written back to one channel. DSP parameters and meters use lock-free atomics. Scoped denormal suppression covers the callback. Nonfinite audio input is replaced with silence per sample and finite input is bounded at ±1e8 before input gain, leaving headroom for float mean-square calculations.

The original timer called `juce::dsp::Convolution::loadImpulseResponse` while the callback called `process`. JUCE 8.0.4 requires these calls to be serialised and uses a single-producer command queue internally. Its full-queue fallback can also destroy retired engines on the audio thread. Its fallback FFT uses a spinlock and can allocate scratch for large transforms.

The FIR crossover now uses an allocation-free partitioned engine during processing. Preparation constructs the initial bank synchronously before audio starts. The 20 Hz control timer designs LOW and HIGH for both linear-phase modes in a spare bank. A release/acquire handoff publishes the entire bank at a chunk boundary. For cutoff updates in an active linear-phase mode, the callback fills the replacement's FIR history and then crossfades LOW and HIGH together over 50 ms. MID remains the delayed input minus LOW and HIGH, and both banks use the same delay. The callback returns the retired bank by index. The control thread can then rebuild it and coalesce cutoff changes to the latest parameter values. No engine is constructed or destroyed by the callback.

Host latency notifications stay outside `processBlock`. Crossover mode switches still reset histories and may be audible because the modes have different latency. Live FIR cutoff changes depend on the message timer, so offline renders with no message dispatch use the prepared crossover settings.

The headless checks cover malformed samples, oversized blocks, mono and stereo, and successive FIR updates. These checks exercise audio output and bank reuse. They do not measure callback timing or instrument heap use.
