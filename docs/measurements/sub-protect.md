# Sub Protect

Sub Protect moves the lowest part of LOW toward its trim-only gain. Amount defaults to 0%. Sub frequency sets the gradual transition of a one-pole filter, from 20 to 100 Hz with a default of 55 Hz. The filter processes the already time-aligned LOW channel signal in both engines. Manual trim, LOW mute and solo remain in the path. Long-term downward gain restoration is limited to 9 dB. The OTT Model detector, makeup calculation and gain floor retain their original definitions. Hover gain peaks describe that gain computer. The LOW output marker includes the correction.

The implementation adds the low-pass component multiplied by the difference between the protected target gain and the gain already applied. At neutral dynamics the gain difference is zero. At fully disabled Amount the filter is skipped and the same multiplication is used. Filtering introduces no additional latency or dry-path offset. With unequal gains in the two regions there is a phase change near the transition. The two controls ramp over 20 ms.

Run the Release OTTerTests executable with --sub-report and an optional destination WAV path. The full [measurement output](sub-protect.csv) uses the synthesized feed and actual processor. A separate detector-weighted comparison uses the pre-dynamics LOW and wet LOW from the same processor, computes a 40 ms smoothed sub-energy fraction, and relaxes the entire LOW band by a corresponding scalar. The detector model and makeup on the measured wet signal are identical for both approaches.

## Simultaneous tones

48 kHz, stereo, 256-sample blocks, full stereo linking, LOW crossover deliberately raised to 160 Hz, Sub frequency 55 Hz. A strong 35 Hz tone and separate 107 Hz tone occupy LOW together. The scalar competitor is calibrated to match the 35 Hz output magnitude. Changes are relative to unprotected OTTer at identical settings. Phase changes are relative to the same unprotected tone. Stereo comparison uses a fixed 2:1 input balance.

| Crossover | 35 Hz restoration | 107 Hz complementary shift | 107 Hz scalar shift | 35 Hz phase | 107 Hz phase | L/R shift at 35 Hz |
|---|---:|---:|---:|---:|---:|---:|
| Classic | +7.51 dB | +1.15 dB | +3.38 dB | -19.9° | -11.1° | 0.000000 dB |
| Lite | +7.57 dB | +1.61 dB | +4.40 dB | -20.0° | -14.8° | -0.000027 dB |
| HQ | +7.54 dB | +3.39 dB | +7.54 dB | -19.9° | -26.6° | -0.000007 dB |

The complementary path was chosen because it altered the higher tone less in every crossover mode for the same sub result. With the raised crossover, the remaining 107 Hz shift is still measurable, especially in HQ. A lower Amount can temper that effect. In the isolated-tone sweep with default 88.3 Hz LOW crossover, the maximum absolute shift at 150 and 250 Hz was 0.41 dB. At 30 Hz the loud tone regained 5.40–7.56 dB and the quiet tone gave up 5.41–6.18 dB of existing boost. The sweep includes 30, 45, 60, 90, 150 and 250 Hz and peak amplitudes 0.28 and 0.0007.

## Attack, reconstruction and stereo

For the eight 45 ms kick windows in the synthesized kick and bass example, full Amount shifted peak by -2.74 to -2.73 dB and window RMS by -0.73 to +0.55 dB after whole-loop RMS matching. This case does not demonstrate improved kick peak preservation. The WAV joins four seconds with Sub Protect off and four seconds with it on, both at −20 dBFS RMS. Human listening is open.

Automated checks compare bitwise disabled paths at different Sub frequencies and bitwise neutral reconstruction at −7 dB manual LOW trim at 100% Amount. Additional checks exercise both engines, all crossover modes, live parameter changes, linked stereo, mono and M/S Delta. Mix 0%, internal bypass and host bypass stay sample-aligned, including clip oversampling.

## Callback cost

For each cell, report the median of three prewarmed 2048-callback runs, alternating off/on run order at 128 samples. The test times one whole processor, with synthetic stereo music and default Clip off. Sampling and scheduling noise affect these short runs.

| kHz | Mode | 0% median µs | 100% median µs |
|---|---|---:|---:|
| 48 | Classic | 27.9 | 31 |
| 48 | Lite | 118.9 | 130.4 |
| 48 | HQ | 131.7 | 134.6 |
| 96 | Classic | 28.4 | 27 |
| 96 | Lite | 118.5 | 119.8 |
| 96 | HQ | 149.3 | 142.3 |

The small differences vary by case and sometimes reverse. Use the measurements as local observations. No general CPU premium or reduction is established.
