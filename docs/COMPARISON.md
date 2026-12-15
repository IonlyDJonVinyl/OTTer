# A/B comparison

**Nerd Zone → Compare** stores independent A and B parameter snapshots in the project. Choose a slot to edit it. A new slot starts from current settings. Copy buttons keep their stated direction, regardless of which slot is active. The slots store the learned and adaptive Auto Gain values. Undo and Redo track editor gestures and grouped audition actions while the project stays open. Host automation is excluded. Project recall restores slot contents and starts a fresh edit history.

While rendering, A/B changes, preset selection and history commands ramp to time-aligned original audio. Settings then apply outside the audio callback and the processor holds the dry signal for about 300 ms of processing before fading back. This can briefly expose the dry mix. Stop transport for changes that affect reported latency. Hosts can react differently to latency changes during playback.

**Gain Match** compares the RMS of the processed mixture with its time-aligned original. A 350 ms measurement and 150 ms gain ramp apply up to ±24 dB during audition. It is an optional listening aid for the current editor session. The gain follows Clip and can raise peaks beyond Clip's ceiling. Delta and bypass exclude the adjustment. The regression suite checks project recall, copy and edit history, the dry bridge on a continuous 500 Hz tone and residual error after a +8 dB output trim.
