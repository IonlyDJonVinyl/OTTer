# Output limiter

Use **Nerd Zone → Output** to choose Off, Instant or 3 ms Lookahead and a ceiling from −12 to 0 dBFS. The limiter controls individual sample peaks. Inter-sample peaks can exceed the ceiling.

The limiter follows clipping, Mix and comparison gain matching. It applies the same gain to both channels and has a 55 ms release time constant. In Lookahead mode, the detector examines the next 3 ms of programme and averages gain requests across that window. The peak check against the delayed sample enforces the ceiling. At 48 kHz it adds 144 samples to the reported latency. At 96 kHz it adds 288. Select latency settings while stopped.

Lookahead delays the final mixture and original dry by the same amount. The ceiling applies to processed mixtures above 0% Mix. Both bypass paths and Mix 0% skip the limiter and can exceed this ceiling. A bypass fade can also expose louder original input. Modern Delta includes the change caused by the output limiter. Legacy Delta keeps its previous subtraction and is delayed by the same lookahead. Resetting the limiter or changing routing modes can restart its history. No extra latency is reserved in Off or Instant mode.

The standard OTTerTests run checks the sample ceiling, advance attenuation before an isolated peak, latency, Delta, bypass and project recall. Limiter lookahead affects the output stage only. The independently selectable 3 ms dynamics lookahead in Detection advances the band compressors. The two delays add when both are enabled.
