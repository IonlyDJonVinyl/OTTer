// Included by OTTerTests.cpp after the shared test signal helpers.
namespace
{
constexpr double reportRate = 48000.0;
constexpr int reportBlock = 256;

void configureSubReport (OTTerProcessor& p, int mode, float amount, bool solo = false,
                         bool clean = false, float crossover = 160.0f,
                         double rate = reportRate, int block = reportBlock)
{
    setP (p, pid::mode, (float) mode);
    setP (p, pid::xlow, crossover);
    setP (p, pid::subAmount, amount);
    setP (p, pid::subFrequency, 55.0f);
    if (solo) setP (p, bandId (0, pid::solo), 1.0f);
    if (clean) neutral (p);
    p.prepareToPlay (rate, block);
}

AudioBuffer<float> renderSub (const AudioBuffer<float>& input, int mode, float amount,
                              bool solo = false, bool clean = false, float crossover = 160.0f)
{
    OTTerProcessor p;
    configureSubReport (p, mode, amount, solo, clean, crossover);
    return run (p, input, reportBlock);
}

std::complex<double> component (const AudioBuffer<float>& x, int channel, int frequency)
{
    const int size = (int) reportRate;
    const auto* data = x.getReadPointer (channel, x.getNumSamples() - size);
    const auto step = std::polar (1.0, -MathConstants<double>::twoPi * frequency / reportRate);
    std::complex<double> phase (1.0), sum (0.0);
    for (int i = 0; i < size; ++i)
    {
        sum += (double) data[i] * phase;
        phase *= step;
    }
    return sum * (2.0 / size);
}

double levelChange (std::complex<double> a, std::complex<double> b)
{
    return 20.0 * std::log10 (std::max (std::abs (a), 1.0e-12) / std::max (std::abs (b), 1.0e-12));
}

// Detector-weighted comparator. Keep the OTT envelope and weights, but scale
// the whole LOW band's correction by its smoothed sub-energy fraction.
AudioBuffer<float> scalarDetectorCorrection (const AudioBuffer<float>& input, int mode,
                                             const AudioBuffer<float>& wet)
{
    const auto cleanLow = renderSub (input, mode, 0, true, true);
    const auto wetLow = renderSub (input, mode, 0, true);
    AudioBuffer<float> result (wet);
    const double tangent = std::tan (MathConstants<double>::pi * 55.0 / reportRate);
    const float coefficient = (float) (tangent / (1.0 + tangent));
    const auto powerStep = (float) -std::expm1 (-1.0 / (0.04 * reportRate));
    float state[2] {}, subPower = 0, lowPower = 0;
    for (int i = 0; i < input.getNumSamples(); ++i)
    {
        float filteredPower = 0, fullPower = 0;
        for (int c = 0; c < 2; ++c)
        {
            const float sample = cleanLow.getSample (c, i);
            const float v = (sample - state[c]) * coefficient;
            const float filtered = v + state[c];
            state[c] = filtered + v;
            filteredPower += filtered * filtered;
            fullPower += sample * sample;
        }
        subPower += powerStep * (filteredPower - subPower);
        lowPower += powerStep * (fullPower - lowPower);
        const float amount = std::clamp (subPower / (lowPower + 1.0e-20f), 0.0f, 1.0f);
        for (int c = 0; c < 2; ++c)
            result.addSample (c, i, amount * (cleanLow.getSample (c, i) - wetLow.getSample (c, i)));
    }
    return result;
}

AudioBuffer<float> subDemoInput()
{
    AudioBuffer<float> input (2, (int) (4 * reportRate));
    const std::array<int, 8> notes { 40, 40, 47, 36, 40, 54, 47, 36 };
    for (int i = 0; i < input.getNumSamples(); ++i)
    {
        const double seconds = i / reportRate;
        const double beat = seconds * 2.0;
        const auto beatIndex = (size_t) beat;
        const double t = (beat - (double) beatIndex) * 0.5;
        const double base = notes[beatIndex];
        auto sinePhase = [] (double cycles) { return std::sin (MathConstants<double>::twoPi * cycles); };
        const double env = std::min (t / 0.006, 1.0) * std::clamp ((0.49 - t) / 0.08, 0.0, 1.0);
        const double kick = 0.40 * std::min (t / 0.002, 1.0) * std::exp (-21.0 * t)
                            * sinePhase (47.0 * t + 0.64 * (1.0 - std::exp (-95.0 * t)));
        const double bass = env * (0.14 * sinePhase (base * t) + 0.051 * sinePhase (base * 3 * t + 0.1));
        const double click = std::sin (t * 8000) * std::exp (-220 * t) * std::min (t / 0.002, 1.0) * 0.055;
        const double hats = 0.028 * std::exp (-55.0 * std::fmod (t + 0.001, 0.125))
                            * (sinePhase (6390 * seconds) + 0.47 * sinePhase (8213 * seconds));
        input.setSample (0, i, (float) (kick + bass + click + hats));
        input.setSample (1, i, (float) (kick + bass + click - 0.75 * hats));
    }
    return input;
}

bool writeSubWav (const String& name, const AudioBuffer<float>& a, const AudioBuffer<float>& b)
{
    const int n = a.getNumSamples();
    AudioBuffer<float> joined (2, n * 2);
    for (int ch = 0; ch < 2; ++ch)
    {
        joined.copyFrom (ch, 0, a, ch, 0, n);
        joined.copyFrom (ch, n, b, ch, 0, n);
    }
    for (int segment = 0; segment < 2; ++segment)
    {
        joined.applyGainRamp (segment * n, 240, 0, 1);
        joined.applyGainRamp ((segment + 1) * n - 240, 240, 1, 0);
        joined.applyGain (segment * n, n, Decibels::decibelsToGain (-20.0f - rmsDb (joined, segment * n, n)));
    }
    const float peak = joined.getMagnitude (0, 2 * n);
    if (peak > 0.95f) joined.applyGain (0.95f / peak);
    std::cout << "WAV matched RMS dBFS," << rmsDb (joined, 0, n) << "," << rmsDb (joined, n, n) << "\n";
    const auto file = File::getCurrentWorkingDirectory().getChildFile (name);
    auto stream = file.createOutputStream();
    if (stream == nullptr || ! stream->openedOk()) return false;
    stream->setPosition (0);
    if (stream->truncate().failed()) return false;
    WavAudioFormat format;
    auto* raw = format.createWriterFor (stream.get(), reportRate, 2, 24, {}, 0);
    if (raw == nullptr) return false;
    stream.release();
    std::unique_ptr<AudioFormatWriter> writer (raw);
    return writer->writeFromAudioSampleBuffer (joined, 0, 2 * n);
}

double timeSub (int mode, float amount, double rate)
{
    constexpr int blockSize = 128;
    constexpr int count = 2048;
    OTTerProcessor p;
    configureSubReport (p, mode, amount, false, false, 160, rate, blockSize);
    const auto signal = subDemoInput();
    AudioBuffer<float> buffer (2, blockSize);
    MidiBuffer midi;
    std::vector<double> times ((size_t) count);
    auto callback = [&] (int i)
    {
        const int offset = (i % (signal.getNumSamples() / blockSize)) * blockSize;
        for (int ch = 0; ch < 2; ++ch)
            buffer.copyFrom (ch, 0, signal, ch, offset, blockSize);
        const auto start = std::chrono::steady_clock::now();
        p.processBlock (buffer, midi);
        return std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - start).count();
    };
    for (int i = 0; i < 512; ++i) callback (i);
    for (int i = 0; i < count; ++i) times[(size_t) i] = callback (i);
    std::sort (times.begin(), times.end());
    return times[(size_t) count / 2];
}

void checkSubIsolation()
{
    auto input = sine (72000, reportRate, 35, 0.28f);
    const auto upper = sine (72000, reportRate, 107, 0.075f);
    for (int c = 0; c < 2; ++c)
        input.addFrom (c, 0, upper, c, 0, 72000);
    for (int mode : { classic, linearLite, linearHQ })
    {
        const auto dry = renderSub (input, mode, 0);
        const auto wet = renderSub (input, mode, 100);
        const auto sub = levelChange (component (wet, 0, 35), component (dry, 0, 35));
        const auto bass = std::abs (levelChange (component (wet, 0, 107), component (dry, 0, 107)));
        check (sub > 6.0 && sub < 9.0 && bass < 3.8 && bass < sub * 0.5,
               "Sub Protect is selective within LOW",
               "mode " + String (mode) + ", 35 Hz " + String (sub, 3) + " dB, 107 Hz " + String (bass, 3) + " dB");
    }

    auto msInput = sine (9600, reportRate, 38, 0.12f);
    msInput.applyGain (1, 0, msInput.getNumSamples(), -1.0f);
    OTTerProcessor ms;
    setP (ms, pid::ms, 1.0f);
    setP (ms, pid::delta, 1.0f);
    configureSubReport (ms, classic, 100, false, true);
    const auto stereo = run (ms, msInput, reportBlock);
    check (stereo.getMagnitude (0, stereo.getNumSamples()) < 2.0e-5f,
           "Sub Protect neutral M/S Delta null",
           String (stereo.getMagnitude (0, stereo.getNumSamples()), 9));

    OTTerProcessor mono;
    mono.setPlayConfigDetails (1, 1, reportRate, reportBlock);
    configureSubReport (mono, classic, 100);
    AudioBuffer<float> monoInput (1, msInput.getNumSamples());
    monoInput.copyFrom (0, 0, msInput, 0, 0, msInput.getNumSamples());
    const auto monoOut = run (mono, monoInput, reportBlock);
    const auto peak = monoOut.getMagnitude (0, monoOut.getNumSamples());
    check (peak > 0.001f && std::isfinite (peak), "Sub Protect processes mono input", String (peak, 4));
}

int subProtectReport (const String& wav)
{
    std::cout << "mode,sub_mix_frequency,complement_35_db,detector_35_db,calibration_weight,shift_107_comp_db,shift_107_detector_db,phase_35_comp_deg,phase_107_comp_deg,stereo_ratio_change_db\n";
    for (int mode : { classic, linearLite, linearHQ })
    {
        auto input = sine (96000, reportRate, 35, 0.28f);
        const auto upper = sine (96000, reportRate, 107, 0.075f);
        for (int c = 0; c < 2; ++c)
            input.addFrom (c, 0, upper, c, 0, 96000);
        input.applyGain (1, 0, 96000, 0.5f);

        const auto off = renderSub (input, mode, 0);
        const auto complement = renderSub (input, mode, 100);
        const auto det = scalarDetectorCorrection (input, mode, off);
        const auto a35 = component (off, 0, 35), a107 = component (off, 0, 107);
        const auto c35 = component (complement, 0, 35), c107 = component (complement, 0, 107);
        const auto diff35 = component (det, 0, 35) - a35, diff107 = component (det, 0, 107) - a107;
        // Match the protected sub magnitude by scaling the scalar detector experiment.
        double lo = 0, hi = 1.0;
        for (int j = 0; j < 26; ++j)
        {
            const double mid = (lo + hi) / 2;
            if (std::abs (a35 + diff35 * mid) < std::abs (c35)) lo = mid;
            else hi = mid;
        }
        const auto d35 = a35 + diff35 * hi, d107 = a107 + diff107 * hi;
        const auto phase = [] (auto a, auto b) { return std::arg (a * std::conj (b)) * 180.0 / MathConstants<double>::pi; };
        std::cout << mode << ",35+107," << levelChange (c35, a35) << "," << levelChange (d35, a35) << ","
                  << hi << "," << levelChange (c107, a107) << "," << levelChange (d107, a107) << ","
                  << phase (c35, a35) << "," << phase (c107, a107) << ","
                  << levelChange (c35, component (complement, 1, 35)) - levelChange (a35, component (off, 1, 35)) << "\n";
    }

    std::cout << "mode,frequency,complement_loud_db,complement_quiet_db\n";
    for (int mode : { classic, linearLite, linearHQ })
        for (int frequency : { 30, 45, 60, 90, 150, 250 })
        {
            std::cout << mode << "," << frequency;
            for (float amplitude : { 0.28f, 0.0007f })
            {
                const auto input = sine (96000, reportRate, frequency, amplitude);
                const auto off = renderSub (input, mode, 0, false, false, 88.3f);
                const auto on = renderSub (input, mode, 100, false, false, 88.3f);
                std::cout << "," << levelChange (component (on, 0, frequency), component (off, 0, frequency));
            }
            std::cout << "\n";
        }

    const auto program = subDemoInput();
    const auto a = renderSub (program, classic, 0, false, false, 88.3f);
    const auto b = renderSub (program, classic, 100, false, false, 88.3f);
    const float gainMatch = Decibels::decibelsToGain (rmsDb (a, 0, a.getNumSamples()) - rmsDb (b, 0, b.getNumSamples()));
    std::cout << "kick-window,baseline_peak,matched_peak,baseline_rms_dbfs,matched_rms_dbfs\n";
    for (int beat = 0; beat < 8; ++beat)
    {
        const auto start = beat * (int) reportRate / 2;
        const auto length = (int) (0.045 * reportRate);
        std::cout << beat << "," << a.getMagnitude (start, length) << "," << b.getMagnitude (start, length) * gainMatch
                  << "," << rmsDb (a, start, length) << "," << rmsDb (b, start, length)
                        + Decibels::gainToDecibels (gainMatch) << "\n";
    }

    std::cout << "rate,mode,baseline_median_us,enabled_median_us\n";
    for (double rate : { 48000.0, 96000.0 })
        for (int mode : { classic, linearLite, linearHQ })
        {
            std::array<double, 3> baselineRuns {}, activeRuns {};
            for (size_t trial = 0; trial < baselineRuns.size(); ++trial)
            {
                if (trial % 2 == 0) baselineRuns[trial] = timeSub (mode, 0, rate);
                activeRuns[trial] = timeSub (mode, 100, rate);
                if (trial % 2 != 0) baselineRuns[trial] = timeSub (mode, 0, rate);
            }
            std::sort (baselineRuns.begin(), baselineRuns.end());
            std::sort (activeRuns.begin(), activeRuns.end());
            const auto baseline = baselineRuns[1], active = activeRuns[1];
            std::cout << rate << "," << mode << "," << baseline << "," << active << "\n";
        }
    return wav.isEmpty() || writeSubWav (wav, a, b) ? 0 : 1;
}
} // namespace
