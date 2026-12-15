# External sidechain

Route a key track to OTTer's **Sidechain** input in the host, then switch on **External Sidechain** in Nerd Zone → Detection. The optional bus accepts mono or stereo. The switch defaults off, and the original detector remains active when the bus is disabled or absent. A host-enabled bus carrying silence is a valid silent key. Legacy uses the main signal as before.

The key drives the per-band detector, Noise Guard and Punch Protect in the OTT Model. It uses a dedicated minimum-phase LR4 split at the current crossover frequencies in every mode. In FIR modes, it is delayed by the current main crossover latency before the split. Its frequency response near the crossovers differs from the audio FIR. It adds no output latency. The input gain adjusts the main signal, while the aux level follows its host send.

The processor ramps between internal and external power over 20 ms, after allowing the key to reach the FIR delay tap when switching on. A stereo key follows the main L/R or M/S choice. A mono key uses the same detector feed for both channels, including Mid and Side. Muting the main audio does not pass the key to the output.
