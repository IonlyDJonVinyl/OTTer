# Audio callback safety

`processBlock` reuses scratch buffers prepared in `prepareToPlay` and splits oversized host blocks into chunks of at most 4096 samples. Mono input is duplicated inside the DSP and written back to one channel. DSP parameters and meters use lock-free atomics. Scoped denormal suppression covers the callback. Nonfinite audio input is replaced with silence per sample and finite input is bounded at ±1e8 before input gain, leaving headroom for float mean-square calculations.

The original timer called `juce::dsp::Convolution::loadImpulseResponse` while the callback called `process`. JUCE 8.0.4 requires these calls to be serialised and uses a single-producer command queue internally. Its full-queue fallback can also destroy retired engines on the audio thread. Its fallback FFT uses a spinlock and can allocate scratch for large transforms.

The FIR crossover now uses an allocation-free partitioned engine during processing. Preparation constructs the initial bank synchronously before audio starts. The 20 Hz control timer designs LOW and HIGH for both linear-phase modes in a spare bank. A release/acquire handoff publishes the entire bank at a chunk boundary. For cutoff updates in an active linear-phase mode, the callback fills the replacement's FIR history and then crossfades LOW and HIGH together over 50 ms. MID remains the delayed input minus LOW and HIGH, and both banks use the same delay. The callback returns the retired bank by index. The control thread can then rebuild it and coalesce cutoff changes to the latest parameter values. No engine is constructed or destroyed by the callback.

Each FIR bank owns a detector-only LR4 high-pass filter prepared on the control thread, with separate state for both channels of every serial stage. The processor stores the per-sample bank fade in a preallocated buffer, blends the two detector powers during the same transition and returns the old bank only after processing all bands. The guard switch ramps over 20 ms. Fixed-size scratch holds 32 samples per channel and stage. Classic, Legacy and the settled disabled path skip this detector.

Host latency notifications stay outside `processBlock`. Crossover mode switches still reset histories and may be audible because the modes have different latency. Live FIR cutoff changes depend on the message timer, so offline renders with no message dispatch use the prepared crossover settings.

The headless checks cover malformed samples, oversized blocks, mono and stereo, and successive FIR updates. These checks exercise audio output and bank reuse. The optional [benchmark](PERFORMANCE_BENCHMARKS.md) measures callback and control-thread timing separately.

## Windows Debug CRT heap check

Run the check from an x64 Visual Studio developer shell with CMake and Ninja.

```powershell
cmake -S . -B build-heap -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build-heap --target OTTerTests
& .\build-heap\OTTerTests_artefacts\Debug\OTTerTests.exe --heap-check
```

The test first verifies that the hook sees `malloc`, `realloc`, `free`, `new` and `delete`. It then counts allocation, reallocation and free calls made in the callback thread. The cases cover all three crossover modes, both engines, mono and stereo, sidechain layouts, 8x clipping, lookahead and mode changes, first and oversized blocks, a full live FIR transition and host bypass. Buffer creation and parameter changes sit outside the monitored callback. FIR preparation also serves as a positive control for allocations outside the audio callback.

The local December 16, 2026 run passed all 40 checks on Windows 11 with MSVC 19.50. The 34 monitored callback cases recorded zero allocations, reallocations or frees. Both direct allocator controls and all four offline FIR allocator controls passed.

This check measures calls to the test process's MSVC Debug CRT on the monitored thread. A successful run demonstrates zero observed heap operations through that allocator for these 48 kHz scenarios. Release builds, the VST3 wrapper, native allocators such as `HeapAlloc` and `VirtualAlloc`, other CRT instances and untested paths are outside its coverage. [Microsoft Debug CRT allocation hook](https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/crtsetallochook)

## Auto Gain

Auto Gain uses the delayed input after In Gain and the recombined dynamics output before compensation, Out Gain, clipping and parallel Mix. The adaptive mode compares one-second exponential RMS measurements. Learn accumulates input and output energy in an explicitly started pass. Select Learned to use the captured value without adapting. Freeze holds the compensation target and pauses measurements. Adaptive and learned compensation are limited to ±24 dB, with a 300 ms linear gain ramp. The readout shows the compensation currently applied.

Chunks with dry input below the gate or fully silent wet output cannot change compensation. Nonzero wet output remains eligible even when heavily attenuated. Pausing playback preserves the current target and learning history while the host stops calling the processor. Repreparing the DSP clears the measurement history. The learned and frozen compensation values survive state recall. Factory presets reset adaptive compensation and preserve the last learned value.
