# OTTer: The Ultimate OTT Successor
## DSP Engineering, Architecture, Sound Quality & Product Overhaul (product brief, verbatim)

Act as a senior audio DSP engineer, experienced JUCE/C++ developer, electronic music producer and professional audio plugin architect.
We are building OTTer: an independent, modern, significantly more capable successor to the classic OTT-style multiband dynamics processor.
The objective is not to create another generic multiband compressor with an OTT-inspired interface.
The objective is to create the definitive OTT-style plugin.
OTTer should retain everything producers love about the original OTT: its aggressive sound, immediate results, simplicity, spectral detail, extreme compression and sound-design capabilities.
However, it should fundamentally improve the technical limitations, workflow problems and unwanted artifacts associated with traditional OTT processing.
Product philosophy: Over The Top. Under Control.
Serious DSP. Unserious otter.

## PHASE 0: ENGINEERING RULES
Before changing anything, inspect the entire existing project.
Understand:
* Existing DSP architecture.
* Audio processing pipeline.
* Crossover implementations.
* Envelope detectors.
* Gain computers.
* Upward and downward compression algorithms.
* Parameter definitions and mappings.
* Existing smoothing mechanisms.
* Preset management.
* State serialization.
* JUCE AudioProcessor and AudioProcessorEditor architecture.
* Latency reporting.
* Oversampling implementation.
* Existing tests.
* Metering implementation.
* Thread safety.
* Current UI and Nerd Zone functionality.

Do not assume that a feature works correctly simply because it has a button in the UI.
Audit the actual signal processing.
Preserve existing functionality wherever it is correct. Replace technically inadequate implementations where necessary.
Do not break existing parameter IDs, automation, preset compatibility or saved project states.
Introduce parameter-state migration where genuinely necessary.
Do not unnecessarily rewrite working systems.
Do not redesign or procedurally redraw the approved otter mascot. Preserve the existing approved artwork, orange/cyan branding and playful visual identity.
This task is primarily about DSP quality, functionality and professional usability.

## PHASE 1: STUDY THE MEASURED FAUST OTT DSP MODEL
This is mandatory.
A publicly available measured model of Xfer OTT exists in the Faust DSP libraries.
Study these sources:
- Official documentation: https://faustlibraries.grame.fr/libs/compressors/#coxfer_ott
- Actual DSP source code: https://github.com/grame-cncm/faustlibraries/blob/master/compressors.lib
- Raw source: https://raw.githubusercontent.com/grame-cncm/faustlibraries/master/compressors.lib
- Demo implementation: https://github.com/grame-cncm/faustlibraries/blob/master/demos.lib
- Demo documentation: https://faustlibraries.grame.fr/libs/demos/

Locate the following functions:
* co.xfer_ott
* dm.xfer_ott_demo

Do not merely read the documentation. Inspect the complete implementation, including its internal helper functions, dependencies and constants.
Pin the exact source revision used for reference and document it.

### Why this model matters
The Faust implementation is based on measurements of Xfer OTT version 1.3.1.
It provides a technical reference for:
* Fourth-order Linkwitz-Riley crossover behavior.
* Crossover frequencies of approximately 88.3 Hz and 2.5 kHz.
* Stereo-linked mean-square detection.
* Sample-based envelope processing.
* Upward compression curves.
* Downward compression curves.
* Soft knees.
* Gain limits.
* Depth-dependent makeup gain.
* Threshold movement.
* Time behavior.
* Per-band gain.
* Stereo behavior.

The published measurements show very close agreement for static compression curves and good agreement on tested program material, but the model is not a bit-perfect reproduction.
It has documented limitations, including differences at extreme Time settings and the absence of the original Clean XOV mode.
An important improvement in the Faust model is its sample-rate-independent release behavior.
Study and validate these details rather than blindly copying assumptions from generic compressor implementations.

### Reference model interface
The function exposes:
```
xfer_ott(
    depth, time, ingain, outgain,
    upward, downward,
    threshL, threshM, threshH,
    gainL, gainM, gainH,
    bypUpL, bypUpM, bypUpH,
    bypDnL, bypDnM, bypDnH
)
```
Use this reference to understand how the original controls interact.
In particular, investigate whether the existing OTTer implementation correctly reproduces:
* Depth scaling.
* Upward and downward strength scaling.
* Threshold offsets.
* Internal gain compensation.
* Maximum upward gain.
* Attack and release behavior.
* Stereo linking.
* Branch bypass behavior.
* Crossover reconstruction.

Do not assume Depth is equivalent to Dry/Wet.
Do not assume Time scales attack and release identically. The measured reference primarily associates it with release scaling.
Do not assume conventional compressor ratio mappings reproduce OTT.

### Licensing requirements
Before incorporating any Faust source code or generated code into OTTer:
* Inspect the applicable license of the specific functions and all relevant dependencies.
* Verify compatibility with OTTer's intended distribution model.
* Preserve required copyright notices and attribution.
* Do not assume the entire Faust library uses one uniform license.
* Do not assume generated C++ is automatically free of source-license obligations.

If direct incorporation is unsuitable, use the reference as a behavioral benchmark and implement an independent, legally appropriate DSP architecture.
Do not copy proprietary Xfer source code or proprietary assets.
The purpose of this reference is measurable behavioral accuracy, not blind cloning.

### Deliverable
Create a technical document: docs/OTT_REFERENCE_ANALYSIS.md
Include:
* Reference revision.
* Source locations.
* Relevant measurements.
* Existing OTTer behavior.
* Identified differences.
* Known reference limitations.
* Licensing findings.
* Proposed corrections.
* Objective validation methodology.

Do not fabricate measurements or claim reference parity without testing.

## PHASE 2: CREATE AN AUTHENTIC CLASSIC DSP MODE
OTTer needs a Classic mode that delivers the recognizable OTT sound.
This mode must be a reliable baseline against which all improvements are evaluated.
When advanced features are disabled, Classic mode should reproduce the measured OTT-style behavior as closely as reasonably possible.
Investigate and reproduce the reference behavior of:
* Band crossover frequencies and slopes.
* Per-band envelope detection.
* Upward and downward curves.
* Compression knees.
* Internal thresholds.
* Time constants.
* Depth-dependent processing.
* Makeup gain.
* Gain floors and ceilings.
* Stereo linking.
* Per-band gain.
* Initial envelope behavior.
* Attack overshoot.
* Release behavior.
* Extreme input-level behavior.

Do not introduce modern enhancements into Classic mode if they silently change its intended sound.
Noise Guard, Punch Protect, adaptive release and other enhancements should be independently switchable.
Make compatibility behavior explicit.
Where sample-rate-dependent behavior differs between original OTT and the measured model, document the choice and provide an appropriate compatibility option if justified.
The default preset must immediately sound like a recognizable OTT-style processor.

## PHASE 3: BUILD A ROBUST CROSSOVER AND PHASE ARCHITECTURE
One of the biggest technical criticisms of traditional OTT is crossover-induced phase rotation.
This matters particularly when:
* Using OTT in parallel.
* Layering basses.
* Processing kick drums.
* Processing stereo buses.
* Blending dry and processed signals.
* Mastering.
* Using multiple OTT instances.

Audit the current crossover system thoroughly.
Provide three meaningful processing options.

**Classic.** Authentic OTT-style minimum-phase crossover behavior. Preserve the expected sound and coloration. Keep this mode efficient and suitable for real-time production.

**Clean.** A carefully designed minimum-phase crossover architecture optimized for:
- Accurate unity-gain band reconstruction.
- Minimal unintended magnitude-response coloration.
- Consistent band summation.
- Stable crossover automation.
- Low CPU usage.
- Low or zero algorithmic latency where technically possible.

Do not falsely describe minimum-phase crossovers as phase-free.

**Linear Phase HQ.** A properly designed complementary FIR crossover system. Requirements:
* Matched delay across all bands.
* Accurate unity-gain reconstruction.
* Controlled transition bands.
* Appropriate FIR length and design.
* Accurate plugin latency reporting.
* Correct dry/wet alignment.
* Stable behavior at different sample rates.
* Clearly communicated CPU and latency trade-offs.
* Assessment of pre-ringing, especially on low-frequency transients.

Longer FIR filters are not automatically better.
Evaluate whether multiple FIR quality levels make sense.
Avoid unnecessarily massive latency.

### Crossover automation
When crossover frequencies or processing modes change:
* Prevent audible clicks.
* Prevent unstable filter states.
* Prevent sudden gain discontinuities.
* Avoid reallocations on the audio thread.
* Use suitable smoothing, state transitions or crossfades.
* Correctly handle host latency changes.

Do not construct or redesign expensive FIR filters synchronously inside processBlock.
Implement an appropriate preparation and handoff mechanism.

### Verification
Measure:
* Impulse response.
* Magnitude response.
* Phase response.
* Group delay.
* Band reconstruction error.
* CPU consumption.
* Actual versus reported latency.

Test at several crossover positions and sample rates.
A flat magnitude response does not imply a flat phase response.
A linear-phase filter does not automatically guarantee perfect reconstruction.
Validate both.

## PHASE 4: IMPLEMENT TRUE DRY/WET MIXING
Depth and Mix must be independent parameters.

**Depth.** Controls the intensity of the dynamics-processing algorithm. Preserve the intended Classic response.

**Mix.** Controls actual parallel blending between the dry and processed signal. Provide a dedicated 0–100% Mix parameter.

Requirements:
* 0% Mix produces the unchanged dry signal, except for necessary latency compensation.
* 100% Mix produces the full processed signal.
* Correct sample alignment.
* Appropriate phase handling.
* Smooth automation.
* No unnecessary gain jumps.

Investigate phase cancellation in minimum-phase modes.
If necessary, offer two explicitly differentiated paths:
* Original Dry: preserves the original signal.
* Phase-Matched Dry: uses an appropriate matching filter path to reduce cancellation during blending.

Do not claim Phase-Matched Dry is identical to the original signal.
Clearly distinguish exact dry passthrough from crossover-matched parallel processing.
Use a blending law appropriate for correlated dry and wet signals.
Do not blindly use equal-power crossfades, which can increase level when both signals are highly correlated.

## PHASE 5: NOISE GUARD
One of the most frustrating aspects of OTT is that upward compression raises unwanted low-level content.
This includes:
* Noise floors.
* Hiss.
* Room ambience.
* Unwanted reverb tails.
* Background noise.
* Extremely quiet artifacts.
* Residual audio between notes.

Build an integrated feature called Noise Guard.
Do not implement it as a crude noise gate placed after the compressor.
The objective is to control the upward gain calculation itself.

### Required controls
* Noise Guard enable.
* Noise floor threshold.
* Transition softness or range.
* Maximum upward gain.
* Optional per-band overrides.
* Optional advanced adaptive mode.

### Core behavior
Above the Noise Guard transition region, upward compression should behave normally.
As the detected level approaches the selected noise floor, progressively reduce the amount of positive upward gain.
Below the floor, excessive upward amplification should be prevented.
Do not automatically mute the underlying signal.
The underlying upward-compression transfer function should remain continuous.
A conceptual design is:
```
baseUpwardGainDb = calculated upward compression gain
limitedUpwardGainDb = min(baseUpwardGainDb, maxUpwardGainDb)
guardWeight = smoothTransition(detectedLevelDb, noiseFloorDb, transitionRangeDb)
protectedUpwardGainDb = limitedUpwardGainDb * guardWeight
```
This is a conceptual starting point, not a complete DSP implementation.
Validate:
* Gain continuity.
* Time-domain smoothing.
* Envelope behavior.
* Noise-floor transitions.
* Transient recovery.
* Behavior during silence.
* Prevention of unwanted modulation.

Avoid hard gain discontinuities.
Use appropriate detector smoothing.
When disabled, Noise Guard must not alter Classic processing.

### Maximum upward gain
Implement maximum upward gain independently from Noise Guard.
This allows users to retain the original behavior above the noise floor while controlling how aggressively quiet signals are amplified.
Consider a sensible range from 0 to 60 dB or a range justified by reference measurements.
Provide an unlimited or authentic Classic setting where appropriate.
Do not silently reduce the characteristic OTT sound in existing presets.

### Adaptive mode
An adaptive noise-floor estimator is optional and should only be introduced after the static implementation has been validated.
If implemented:
* Use a robust, slowly adapting estimator.
* Prevent the estimator from learning loud musical passages as noise.
* Freeze or slow adaptation during active signals.
* Provide manual override.
* Avoid unstable moving thresholds.

Do not market a basic amplitude threshold as intelligent noise removal.
Noise Guard reduces excessive amplification of low-level content. It is not a source-separation algorithm.
Possible product tagline: "All the detail. Less unwanted noise."

## PHASE 6: PUNCH PROTECT
OTT is excellent for aggressive sound design but can reduce the impact of kicks, snares, plucks and other transient-heavy material.
Implement transient-aware processing under the name Punch Protect.

### Required functionality
* Global amount from 0–100%.
* Optional per-band overrides.
* Advanced detector sensitivity.
* Recovery or hold-time control.
* Optional frequency-dependent protection.

The detector should distinguish fast signal changes from sustained energy.
Investigate suitable approaches, such as:
* Fast and slow envelope comparison.
* Crest-factor-based detection.
* Log-domain onset detection.
* Band-specific transient detection.

Use a properly smoothed transient score to reduce compression strength temporarily.
Evaluate whether upward gain, downward gain reduction, or both should be modified.
Do not blindly exempt every loud peak from downward compression.
The feature must retain transient impact without generating uncontrolled peaks or excessive clicking.

### Suggested behavior
At 0%, Punch Protect is completely inactive.
At intermediate settings, transient attacks retain more of their original shape.
At high settings, transient preservation becomes stronger while sustained material remains compressed.
Validate using:
* Isolated kicks.
* Snares.
* Drum loops.
* Plucked synths.
* Bass attacks.
* Piano.
* Percussive electronic music.

Measure crest factor, peak level, attack-envelope preservation and sustained compression.
Use gain-matched listening tests.
Do not claim improved punch solely because the output became louder.
Possible tooltip: "Crush the dynamics. Spare the punch."

## PHASE 7: INTELLIGENT AUTO GAIN
Louder does not necessarily mean better.
OTT can create dramatic increases in perceived loudness, making fair A/B comparisons difficult.
Audit and improve the existing Auto Gain implementation.
Do not simply calculate output compensation from Depth or an arbitrary fixed gain formula.

### Required functionality
* Input loudness measurement.
* Processed loudness measurement.
* Gain compensation calculated from the difference.
* Slow, stable gain adjustment.
* Freeze function.
* Visible compensation amount.
* Gain-matched bypass and A/B auditioning.

Evaluate suitable measurement methods:
* RMS.
* K-weighted energy.
* Short-term loudness.
* Integrated or gated loudness where appropriate.

Do not rely exclusively on instantaneous peaks.

### Stability requirements
* Do not turn Auto Gain into a second audible compressor.
* Avoid gain chasing and pumping.
* Limit compensation to a sensible range.
* Freeze or slow adaptation during silence.
* Prevent division by zero.
* Prevent extreme compensation on very quiet material.
* Smooth transitions when enabled or disabled.
* Define behavior during transport stops and restarts.

Measure input and output at explicitly documented points in the signal chain.
Avoid feedback loops where Auto Gain measures its own compensated output and becomes unstable.
Provide a fixed learned compensation mode for users who want predictable gain rather than continuously adapting loudness.
Manual Out Gain must remain meaningful.
Possible tooltip: "Pretend we didn't just make it louder."

## PHASE 8: REBUILD THE THRESHOLD SYSTEM CORRECTLY
In classic OTT, each frequency band has a neutral region separating upward and downward compression.
The two knees or thresholds move together when the user drags the central region.
The visible dark region must correspond to the real DSP thresholds.
Do not hardcode arbitrary pixel widths.
Do not infer exact original threshold values from screenshots.
Extract or measure the reference behavior.

### Classic behavior
Preserve the appropriate reference threshold spacing per band.
Dragging the central block should move both thresholds together while retaining their distance.
Provide:
* Smooth horizontal dragging.
* Fine adjustment with Shift.
* Double-click reset.
* Numerical dB readouts.
* Direct value entry.
* Clear automation behavior.

### Nerd Zone behavior
Expose independent control over:
* Upward threshold.
* Downward threshold.
* Threshold Gap.
* Upward strength or ratio.
* Downward strength or ratio.
* Upward knee.
* Downward knee.
* Maximum upward gain.
* Maximum downward gain reduction, where appropriate.

Define the relationship between threshold center and gap unambiguously. For example:
```
upwardThresholdDb = centerDb - gapDb / 2
downwardThresholdDb = centerDb + gapDb / 2
```
This mapping is a possible advanced-control design. It does not imply that the original reference thresholds are symmetric around its UI center.
Ensure valid threshold ordering.
If overlapping compression regions are supported as an intentional creative feature, specify and test how both branches interact.
Otherwise, constrain them appropriately.
Remember that soft knees can extend into the nominal neutral region.
The UI must accurately communicate actual threshold and knee behavior.
Provide a reset-to-Classic action for every band.

## PHASE 9: PER-BAND DYNAMICS ENGINE
Each band should support advanced independent control.
Required controls:
* Upward amount.
* Downward amount.
* Upward threshold.
* Downward threshold.
* Attack.
* Release.
* Band output gain.
* Band Depth.
* Solo.
* Mute.
* Dynamics bypass.
* Independent upward branch bypass.
* Independent downward branch bypass.

Where appropriate, add:
* Separate upward/downward attack and release.
* Knee width.
* Maximum gain limits.
* Detector type.
* Adaptive release.
* Transient protection.
* Noise Guard overrides.

### Important architectural distinction
These functions are not interchangeable:
* Band mute removes the band's audio.
* Band solo auditions the selected band.
* Band dynamics bypass retains the band but disables its dynamics processing.
* Branch bypass disables only one compression branch.

Implement and label these correctly.
Avoid phase discontinuities when bypassing individual bands.
Smooth all band-level transitions.
Ensure the resulting band summation remains correct.

## PHASE 10: STEREO LINK AND MID/SIDE PROCESSING
Audit the existing stereo behavior.
Independent dynamics processing of left and right channels can cause unwanted movement in the stereo image.
Implement a configurable Stereo Link parameter.

### Stereo Link
At 100%, both channels should receive a common gain response derived from a clearly defined linked detector.
At 0%, each channel should have independent dynamics detection.
Intermediate values should blend the chosen linked and independent behavior consistently.
Investigate:
* Mean-square linking.
* Maximum-channel detection.
* Gain-domain linking.
* Detector-domain linking.

Do not assume these approaches produce equivalent results.
Preserve the appropriate Classic behavior.

### Mid/Side
Preserve and improve the existing M/S feature.
Use a correctly normalized encoding and decoding matrix.
Provide independent Mid and Side behavior where useful.
Ensure:
* Correct reconstruction at unity.
* Mono compatibility.
* Stable stereo image.
* No accidental level changes caused by normalization errors.
* Safe handling of mono input.
* Appropriate metering.

Consider advanced per-band M/S weighting.
Do not introduce arbitrary stereo widening that users cannot predict.

## PHASE 11: SUB PROTECT
OTT can significantly alter low-frequency dynamics.
This is especially problematic for:
* Subbass.
* Kick fundamentals.
* Bass-heavy electronic music.
* Mastering.
* Low-frequency transient consistency.

Implement an optional Sub Protect feature.
Possible approaches:
* Frequency-dependent dynamics strength.
* Reduced upward gain at very low frequencies.
* Reduced transient compression.
* A smoothly blended protected low-frequency region.

Expose:
* Protection amount.
* Protection frequency.
* Optional upward/downward weighting.

Evaluate the architecture carefully.
Adding an additional crossover can create extra phase and reconstruction problems.
Do not introduce a fourth audio band casually.
Investigate detector weighting or complementary filtering before choosing the final implementation.
Avoid unintended bass boosts.
Sub Protect should preserve low-frequency stability, not function as an undocumented EQ.

## PHASE 12: ADAPTIVE ENVELOPES AND DETECTION
Provide modern alternatives to fixed envelope behavior while retaining authentic Classic timing.

### Detector modes
Investigate:
* Peak.
* RMS.
* Hybrid detection.
* Per-band detector selection.

### Adaptive Release
Allow release behavior to respond to the signal.
Possible benefits:
* Less pumping.
* Better sustained-note behavior.
* Improved transient recovery.
* More stable low-frequency processing.

Use an appropriate combination of short and long time constants or another justified program-dependent model.
Ensure gain envelopes do not fluctuate excessively at audio frequencies.
This is especially important when processing subbass.

### Time control
Preserve and document the Classic Time mapping.
Do not allow the same displayed parameter value to have undocumented meanings across modes.
If enhanced modes use different timing behavior, communicate it clearly.
Implement time constants in seconds rather than arbitrary sample counts unless intentionally reproducing a documented compatibility behavior.

## PHASE 13: OUTPUT PROTECTION AND OVERSAMPLING
Extreme OTT processing can produce unexpectedly high peaks.
Audit the existing Clip feature.

### Optional clipping modes
Consider:
* Hard Clip.
* Soft Clip.
* A tasteful saturation mode.

All nonlinear processing must be explicitly optional.
Do not silently saturate Classic mode.

### Oversampling
Oversampling should be applied where it provides measurable benefit, particularly nonlinear stages such as clipping or saturation.
Do not oversample the entire plugin merely for marketing purposes.
Evaluate:
* 1x.
* 2x.
* 4x.
* 8x.

Measure aliasing reduction, CPU consumption and latency.
Ensure correct gain and filter normalization.
Keep oversampling state and latency handling robust.

### Optional limiter
Consider an optional output limiter with adjustable ceiling.
If claiming true-peak limiting, validate inter-sample peaks using an appropriate oversampled measurement method.
Do not label a simple sample clipper as a true-peak limiter.
Keep output protection separate from the core compression behavior.

## PHASE 14: TRUE BYPASS, DELTA AND GAIN-MATCHED AUDITIONING
### True Bypass
Implement a bypass path that preserves the original signal while respecting the plugin's reported latency.
At unity gain, the bypass path should null against a correctly time-aligned original signal within a suitable numerical tolerance.
Ensure smooth bypass transitions.
Clearly differentiate:
* Host bypass.
* Internal bypass.
* Depth 0%.
* Mix 0%.
* Phase-matched dry.

These are not necessarily equivalent.

### Delta
Audit the existing Delta mode.
Delta should allow users to audition what the processing changes.
A conceptual definition:
```
delta = processedSignal - alignedReferenceSignal
```
Provide a clearly documented reference path.
Avoid interpreting crossover phase differences as compression artifacts.
Consider an optional dynamics-only Delta based on a crossover-matched reference.
Account for gain compensation consistently.
Provide a Delta output level control if necessary.
Possible tooltip: "Listen to your questionable decisions."

### A/B comparison
Implement:
* A and B parameter states.
* Copy A to B.
* Copy B to A.
* Gain-matched comparison.
* Undo and Redo.
* Safe preset switching.

Use proper state management and parameter notifications.
Do not introduce audible clicks.

## PHASE 15: COMPRESSION CHARACTERS
Provide distinct processing characters that solve different musical problems.
Keep compression character independent from crossover phase mode.
Do not confuse Clean compression character with Clean crossover processing.
- **Classic:** Authentic OTT-style processing. All modern protection features are disabled or configured to preserve the measured baseline.
- **Clean:** Controlled upward gain, smoother knees, improved gain management and optional Noise Guard. Designed for mixing, buses and controlled enhancement.
- **Punchy:** Transient-aware processing with strong low-end preservation. Designed for drums, basses and percussive material.
- **Absolutely Cooked:** Extreme compression and deliberately aggressive sound design. Optional saturation or clipping, with appropriate oversampling and output control. This mode should sound intentionally extreme, not technically broken.

These characters can initially be implemented as coherent parameter configurations rather than entirely separate DSP engines.
Avoid hidden parameter changes that users cannot inspect.
Clearly expose what each character enables.

## PHASE 16: NERD ZONE ARCHITECTURE
The Nerd Zone is one of OTTer's defining features.
Preserve and expand it without turning the plugin into an overwhelming wall of controls.
The main interface should remain immediately understandable to anyone familiar with original OTT.
Keep the six main controls:
* Depth.
* Time.
* Upward.
* Downward.
* In Gain.
* Out Gain.

Add Mix and essential modern features in a compact, deliberate layout.
Keep the three familiar horizontal High, Mid and Low displays.
Do not replace them with a generic spectrum analyzer.

### Advanced panel organization
Divide the Nerd Zone into logical tabs.

**DYNAMICS**
* Per-band thresholds.
* Ratios or strengths.
* Knees.
* Attack and release.
* Band Depth.
* Gain limits.
* Noise Guard.
* Punch Protect.

**FILTERS**
* Crossover frequencies.
* Crossover slopes, if supported.
* Phase modes.
* FIR quality settings.
* Sub Protect.
* Band auditioning.
* Filter response information.

**SIGNAL**
* Stereo Link.
* M/S.
* Detector mode.
* External sidechain, if implemented.
* Lookahead, if implemented.
* Oversampling.
* Output clipping and limiting.
* Auto Gain settings.
* Delta options.

**LAB** (an optional engineering and diagnostic tab). Expose useful information:
* Actual plugin latency.
* Current sample rate.
* Active processing mode.
* Gain-compensation amount.
* Peak and RMS information.
* Per-band gain reduction.
* Upward gain.
* Optional transfer-curve visualization.
* Optional frequency-response visualization.

Do not display invented diagnostic values.
Every meter and readout must correspond to real DSP state.

### UX requirements
* Opening the Nerd Zone must not shrink the main interface.
* Maintain consistent spacing.
* Use logical grouping.
* Provide tooltips.
* Support numerical entry.
* Support fine dragging.
* Support parameter reset.
* Display meaningful units.
* Clearly distinguish enabled, disabled and overridden parameters.
* Avoid duplicate controls that can become inconsistent.

Retain the cheeky branding.
Possible subtitle: "Advanced otter engineering department."

## PHASE 17: VISUALIZE WHAT THE DSP IS ACTUALLY DOING
The meters must not be decorative animations.
They must represent real audio processing.
For each frequency band, consider displaying:
* Detected input level.
* Upward gain.
* Downward gain reduction.
* Net dynamics gain.
* Output level.
* Threshold positions.
* Knee regions.
* Band makeup gain.

Use the same parameter-to-coordinate mapping for meter levels and threshold positions.
Do not show thresholds at arbitrary normalized positions that disagree with the actual dB scale.
Cyan should primarily represent technical signal information.
Orange should represent branding, interaction and meaningful processing highlights.
Ensure users can distinguish between:
* Signal level.
* Gain reduction.
* Positive upward gain.
* Threshold position.

Provide sensible metering ballistics.
Publish meter data safely from the audio thread to the GUI thread.
Avoid expensive UI calculations or allocations inside the audio callback.

## PHASE 18: FACTORY PRESETS
Create musically meaningful presets that demonstrate the actual improvements.
Do not simply generate random parameter combinations with funny names.
Suggested presets:
* Default Otter: authentic starting point.
* Absolutely Cooked: aggressive full-band sound design.
* Otterly Destroyed: extreme resampling-oriented processing.
* Unsupervised Otter: intentionally excessive compression.
* Mastering Crime: humorous name for aggressive bus processing.
* A Reasonable Amount of OTT: subtle enhancement.
* Crispy Business: controlled high-frequency detail.
* Submarine: stable low-end enhancement.
* Certified Drum Abuse: drum compression with Punch Protect.
* No Hiss, Just Vibes: Noise Guard demonstration.
* Emotional Compression: sustained melodic material.
* Dynamics? Never Heard of Her: extreme compression.
* Just One More OTT: restrained stacking preset.
* The Responsible Otter: gain-matched clean processing.

Document what each preset does.
Avoid dangerous default output gain jumps.
Make sure presets showcase why OTTer is technically superior, not just why its names are funny.

## PHASE 19: REAL-TIME DSP SAFETY
This must meet professional audio software standards.
Absolutely no unnecessary:
* Heap allocations inside processBlock.
* Blocking mutexes on the audio thread.
* File access on the audio thread.
* Logging on the audio thread.
* GUI operations from the audio thread.
* Expensive synchronous filter design.
* Unbounded loops.
* Unsafe parameter access.
* Undefined behavior.

Handle:
* NaN and infinity.
* Denormals.
* Near-silence.
* Zero-valued signals.
* Extremely loud floating-point input.
* Extreme parameter settings.
* Sample-rate changes.
* Block-size changes.
* Non-power-of-two block sizes.
* Mono and stereo layouts.
* Transport discontinuities.
* Offline rendering.
* Rapid automation.

Use appropriate parameter smoothing.
Different parameters may require different smoothing methods.
Frequency parameters may benefit from logarithmic interpolation.
Gain parameters may benefit from dB-domain smoothing.
Mode switches may require crossfaded processing paths.
Do not apply one arbitrary smoothing constant to everything.
Preallocate required buffers.
Ensure expensive DSP changes are prepared safely outside the real-time processing path.

## PHASE 20: BUILD A REAL DSP VALIDATION FRAMEWORK
Do not consider the work finished because the plugin compiles.
Build automated, reproducible tests.
Where practical, create a headless C++ DSP test runner and Python-based analysis tools.
Generate test signals programmatically.
Export measurement results as readable reports, CSV data and plots.

### A. Static transfer curves
For each band:
* Sweep input amplitudes.
* Measure steady-state output.
* Compare upward-only processing.
* Compare downward-only processing.
* Compare combined processing.
* Test multiple Depth settings.
* Test threshold offsets.
* Test strength extremes.
* Test gain caps.
* Test knee continuity.

Compare Classic mode against the pinned Faust reference.
Use sufficiently long signals for envelopes to settle.
Report median error, maximum error and relevant percentiles.

### B. Dynamic envelope tests
Use:
* Amplitude steps.
* Tone bursts.
* Sudden level decreases.
* Alternating loud and quiet passages.
* Impulses.
* Sustained notes.

Measure:
* Attack response.
* Release response.
* Overshoot.
* Gain recovery.
* Time mapping.
* Sample-rate consistency.

### C. Frequency-response tests
Use:
* Impulses.
* Sine sweeps.
* Pink noise.
* White noise.

Measure:
* Crossover behavior.
* Band reconstruction.
* Magnitude ripple.
* Phase response.
* Group delay.
* Crossover automation artifacts.

### D. Null tests
Test:
* True Bypass.
* Mix 0%.
* Unity processing.
* Linear-phase crossover reconstruction.
* M/S encoding and decoding.
* Correctly aligned dry/wet paths.

Do not expect a phase-rotated minimum-phase signal to null against the original dry signal.
Use the appropriate reference for each test.

### E. Noise Guard tests
Use known low-level noise mixed with useful program material.
Measure:
* Noise amplification with Noise Guard disabled.
* Noise amplification with Noise Guard enabled.
* Preservation of wanted low-level content.
* Transition behavior.
* Absence of gate-like artifacts.
* Gain stability during silence.

### F. Punch Protect tests
Use drum recordings and synthetic transient signals.
Measure:
* Crest-factor preservation.
* Attack-envelope preservation.
* Peak changes.
* Sustained compression.
* Gain-matched audible improvement.

### G. Auto Gain tests
Use material with substantially different crest factors and loudness levels.
Measure:
* Loudness matching.
* Compensation stability.
* Adaptation time.
* Behavior during silence.
* Behavior during parameter automation.
* Compensation limits.

### H. Stereo tests
Use:
* Identical left/right signals.
* Independent left/right signals.
* Hard-panned signals.
* Correlated stereo.
* Anti-correlated stereo.
* Mid-only signals.
* Side-only signals.

Measure stereo-image stability and reconstruction.

### I. Nonlinear processing tests
Measure:
* Harmonic distortion.
* Intermodulation distortion.
* Aliasing.
* Oversampling effectiveness.
* Clipping ceiling.
* True-peak behavior, if applicable.

### J. Compatibility tests
Test sample rates:
* 44.1 kHz.
* 48 kHz.
* 88.2 kHz.
* 96 kHz.
* 176.4 kHz.
* 192 kHz.

Test block sizes ranging from very small blocks to large offline blocks.
Test mono and stereo.
Test automation and state recall.
Test multiple instances.
Test plugin suspension and reactivation.

### K. Host validation
Use pluginval or other suitable validation tools.
Test the actual plugin in supported DAWs where the environment permits.
Verify:
* Latency compensation.
* Automation.
* State saving.
* Preset recall.
* Bypass.
* Editor opening and closing.
* Resizing.
* Offline rendering.
* Multiple-instance stability.

Do not claim DAW compatibility for hosts you could not test.

## PHASE 21: PERFORMANCE BENCHMARKING
Measure CPU and memory rather than guessing.
Benchmark:
* Classic.
* Clean.
* Linear Phase HQ.
* Noise Guard.
* Punch Protect.
* M/S.
* Adaptive release.
* Different oversampling modes.
* Different sample rates.
* Different block sizes.
* Multiple simultaneous plugin instances.

Measure both average and worst-case callback execution time.
Identify expensive processing stages.
Avoid evaluating algorithms that are disabled unless required for seamless transitions.
Optimize only after establishing correctness.
Use SIMD where appropriate and justified by profiling.
Do not sacrifice audio quality or numerical stability for insignificant benchmark improvements.
Classic should remain lightweight enough for producers who use OTT on many mixer channels.

## PHASE 22: IMPLEMENTATION PRIORITIES
Do not attempt to implement every feature simultaneously in one enormous unverified rewrite.
Work in manageable, testable milestones.

**P0: Correctness before features**
1. Audit existing DSP.
2. Study and benchmark the Faust reference.
3. Correct Classic processing.
4. Validate crossover reconstruction.
5. Correct latency reporting.
6. Implement accurate metering.
7. Correct parameter mappings.
8. Ensure real-time safety.
9. Establish regression tests.

**P1: Essential product improvements**
1. Noise Guard.
2. Maximum upward gain.
3. Punch Protect.
4. True Mix.
5. Intelligent Auto Gain.
6. True Bypass.
7. Correct Delta.
8. Independent thresholds and Threshold Gap.
9. Stereo Link.
10. Per-band dynamics bypass.

**P2: Advanced control**
1. Sub Protect.
2. Adaptive release.
3. Detector modes.
4. Per-band advanced dynamics.
5. Improved M/S.
6. A/B comparison.
7. Undo/Redo.
8. Nerd Zone tabs.
9. Compression characters.
10. Meaningful factory presets.

**P3: Additional capabilities**
1. External sidechain.
2. Lookahead.
3. Advanced crossover slopes.
4. Adaptive Noise Guard.
5. Additional saturation modes.
6. Advanced output limiting.
7. Expanded diagnostic visualizations.

Prioritize features that produce genuinely better results.
If a proposed feature requires a fundamentally unsafe or unnecessarily complicated implementation, document the problem and choose a technically justified alternative.
Do not add features merely to increase the feature count.

## PHASE 23: DOCUMENTATION AND ENGINEERING REPORTS
Create and maintain:
```
docs/
    DSP_ARCHITECTURE.md
    OTT_REFERENCE_ANALYSIS.md
    SIGNAL_FLOW.md
    PARAMETER_REFERENCE.md
    DSP_VALIDATION.md
    PERFORMANCE_BENCHMARKS.md
    KNOWN_LIMITATIONS.md
    CHANGELOG.md
```
Document the actual signal flow, including:
* Input gain.
* Stereo or M/S encoding.
* Crossovers.
* Envelope detection.
* Gain calculation.
* Noise Guard.
* Punch Protect.
* Band gain.
* Band recombination.
* Dry/wet blending.
* Auto Gain.
* Output gain.
* Clipping or limiting.
* Meter tap points.
* Delta.
* Bypass.

The order above is a proposed starting point, not a mandatory topology.
Determine and justify the final processing order.
Explicitly define how features interact. For example:
* Does Noise Guard apply before or after gain limiting?
* Does Punch Protect alter the detector or calculated gain?
* Is Delta measured before or after Auto Gain?
* Is Mix applied before or after clipping?
* Does Auto Gain compensate user-selected output gain?
* How does Sub Protect interact with upward compression?
* How does stereo linking interact with M/S?

These decisions must be intentional, documented and testable.

## PHASE 24: ACCEPTANCE CRITERIA
OTTer is not complete simply because all the features appear in the interface.
The implementation must satisfy the following:
* Classic sounds recognizably like OTT.
* Reference accuracy is objectively measured.
* Crossovers reconstruct correctly.
* Phase behavior is understood and documented.
* Plugin latency is accurately reported.
* True Mix behaves predictably.
* Noise Guard reduces excessive low-level amplification.
* Punch Protect preserves transients without uncontrolled artifacts.
* Auto Gain enables meaningful loudness-matched comparisons.
* Threshold controls correspond to actual DSP behavior.
* Stereo processing is stable.
* Meters show real processing data.
* Advanced features can be completely disabled.
* Existing automation and presets remain functional.
* Parameter changes do not create unnecessary clicks.
* CPU consumption is appropriate.
* The audio thread remains real-time safe.
* The normal interface remains simple.
* The Nerd Zone provides meaningful additional control.
* The existing playful orange/cyan visual identity remains intact.

For every completed milestone, provide:
1. What was implemented.
2. Which files changed.
3. Why the implementation was chosen.
4. Tests executed.
5. Actual measurement results.
6. Remaining limitations.
7. Regressions or compatibility concerns.

Distinguish between implemented, compiled, tested, measured and subjectively auditioned.
Never claim that a feature is verified if you only inspected its code.
Never fabricate benchmark results.

## FINAL INSTRUCTION
Begin by inspecting the existing repository and the Faust OTT reference implementation.
Produce a concrete engineering audit and identify the current differences between OTTer and the measured reference.
Then begin implementing the highest-priority corrections.
Do not stop after producing a plan.
Implement, build, test, measure and iterate.
Preserve working features. Avoid scope creep. Keep the product usable throughout development.
I do not want a generic compressor with more parameters than OTT.
I want a plugin that captures the immediate magic of OTT while giving experienced producers the control, sound quality and technical reliability they have always wanted.
Make the simple mode effortless.
Make the Nerd Zone ridiculously powerful.
Make the DSP trustworthy.
Make the branding memorable.
OTTer: Over The Top. Under Control.
The otter can be unserious. The engineering cannot.
