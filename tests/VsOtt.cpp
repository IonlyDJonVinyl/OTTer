// Measures OTTer against a real OTT plug-in that is installed on this machine.
//   OTTerTests --vs-ott <path to OTT.vst3> --list
//   OTTerTests --vs-ott <path to OTT.vst3> <out dir>
// Only for local measurement; nothing of OTT is shipped or linked into OTTer.
#include <juce_audio_utils/juce_audio_utils.h>
#include <limits>
#include "FirHighProbe.h"
#include "../Source/PluginProcessor.h"

using namespace juce;
using namespace otter;

namespace vsott
{
static std::unique_ptr<AudioPluginInstance> load (const String& path, double sr, int block)
{
    AudioPluginFormatManager fm;
    fm.addDefaultFormats();
    OwnedArray<PluginDescription> descs;
    for (auto* f : fm.getFormats())
        if (f->getName() == "VST3")
            f->findAllTypesForFile (descs, path);
    if (descs.isEmpty()) { std::cout << "no VST3 found in " << path << std::endl; return {}; }

    String err;
    auto inst = fm.createPluginInstance (*descs[0], sr, block, err);
    if (inst == nullptr) { std::cout << "load failed: " << err << std::endl; return {}; }
    inst->setPlayConfigDetails (2, 2, sr, block);
    inst->prepareToPlay (sr, block);
    std::cout << "loaded " << descs[0]->manufacturerName << " " << descs[0]->name << " " << descs[0]->version
              << ", latency " << inst->getLatencySamples() << std::endl;
    return inst;
}

static AudioProcessorParameter* find (AudioProcessor& p, const String& name)
{
    for (auto* prm : p.getParameters())
        if (prm->getName (64).equalsIgnoreCase (name))
            return prm;
    std::cout << "parameter not found: " << name << std::endl;
    return nullptr;
}

// Sets a hosted parameter so its displayed value is `target` (bisection on the text).
static float setByText (AudioProcessorParameter* prm, float target)
{
    if (prm == nullptr) return 0.0f;
    float lo = 0.0f, hi = 1.0f;
    const bool rising = prm->getText (1.0f, 64).getFloatValue() > prm->getText (0.0f, 64).getFloatValue();
    for (int i = 0; i < 40; ++i)
    {
        const float mid = 0.5f * (lo + hi);
        const float v = prm->getText (mid, 64).getFloatValue();
        if ((v < target) == rising) lo = mid; else hi = mid;
    }
    const float norm = 0.5f * (lo + hi);
    prm->setValueNotifyingHost (norm);
    return norm;
}

static void resetToDefaults (AudioProcessor& p)
{
    for (auto* prm : p.getParameters())
        prm->setValueNotifyingHost (prm->getDefaultValue());
}

static void process (AudioProcessor& p, AudioBuffer<float>& buf, int block, bool bypassed = false)
{
    MidiBuffer midi;
    for (int s = 0; s < buf.getNumSamples(); s += block)
    {
        const int n = jmin (block, buf.getNumSamples() - s);
        AudioBuffer<float> view (buf.getArrayOfWritePointers(), 2, s, n);
        if (bypassed) p.processBlockBypassed (view, midi);
        else p.processBlock (view, midi);
    }
}

static double rmsDb (const AudioBuffer<float>& b, int start, int len)
{
    double sum = 0.0;
    for (int c = 0; c < 2; ++c)
        for (int i = start; i < start + len; ++i)
            sum += (double) b.getSample (c, i) * b.getSample (c, i);
    return 10.0 * std::log10 (sum / (2.0 * len) + 1e-30);
}

struct Stats { double median = 0, p95 = 0, max = 0; int n = 0; };
static Stats stats (std::vector<double> e)
{
    Stats s;
    if (e.empty()) return s;
    for (auto& v : e) v = std::abs (v);
    std::sort (e.begin(), e.end());
    s.n = (int) e.size();
    s.median = e[e.size() / 2];
    s.p95 = e[std::min (e.size() - 1, (size_t) std::ceil (0.95 * (double) e.size()) - 1)];
    s.max = e.back();
    return s;
}
static String fmt (const Stats& s)
{
    return "median " + String (s.median, 2) + " / p95 " + String (s.p95, 2) + " / max " + String (s.max, 2) + " dB (n=" + String (s.n) + ")";
}

static float maxResidual (const AudioBuffer<float>& a, const AudioBuffer<float>& b, int start, int delay = 0)
{
    float error = 0.0f;
    for (int c = 0; c < a.getNumChannels(); ++c)
        for (int i = start; i < a.getNumSamples(); ++i)
        {
            const auto actual = a.getSample (c, i);
            const auto reference = b.getSample (c, i - delay);
            if (! std::isfinite (actual) || ! std::isfinite (reference))
                return std::numeric_limits<float>::infinity();
            error = jmax (error, std::abs (actual - reference));
        }
    return error;
}

int validateBuiltVst (const String& path)
{
    constexpr int block = 257;
    for (double rate : { 48000.0, 96000.0 })
    {
        auto instance = load (path, rate, block);
        if (instance == nullptr) return 1;
        auto* mix = find (*instance, "Mix");
        if (mix == nullptr) return 1;
        const int delay = instance->getLatencySamples();
        if (delay <= 0 || delay >= 8192) return 1;
        mix->setValueNotifyingHost (0.0f);
        AudioBuffer<float> in (2, 16384);
        Random random (317);
        for (int c = 0; c < in.getNumChannels(); ++c)
            for (int i = 0; i < in.getNumSamples(); ++i)
                in.setSample (c, i, 0.2f * (random.nextFloat() - 0.5f));
        AudioBuffer<float> out (in);
        process (*instance, out, block);
        const auto peakError = maxResidual (out, in, 10000, delay);
        MemoryBlock saved;
        instance->getStateInformation (saved);
        mix->setValueNotifyingHost (1.0f);
        instance->setStateInformation (saved.getData(), (int) saved.getSize());
        const auto restored = mix->getValue();
        std::cout << rate << " Hz: reported latency " << delay
                  << ", Mix 0% peak residual " << peakError << ", recalled Mix " << restored << '\n';
        if (peakError > 1.0e-6f || restored > 0.001f || saved.getSize() == 0) return 1;

        {
            auto offline = load (path, rate, block);
            if (offline == nullptr || offline->getLatencySamples() != delay) return 1;
            offline->releaseResources();
            offline->setNonRealtime (true);
            offline->prepareToPlay (rate, block);
            offline->setStateInformation (saved.getData(), (int) saved.getSize());
            AudioBuffer<float> rendered (in);
            process (*offline, rendered, block);
            const auto offlineError = maxResidual (rendered, out, 10000);

            mix->setValueNotifyingHost (1.0f);
            AudioBuffer<float> wet (in);
            process (*instance, wet, block);
            const auto wetDifference = maxResidual (wet, out, 10000);
            AudioBuffer<float> bypass (in);
            process (*instance, bypass, block, true);
            const auto bypassError = maxResidual (bypass, in, 10000, delay);
            std::cout << rate << " Hz: second instance offline residual " << offlineError
                      << ", wet automation difference " << wetDifference
                      << ", host bypass residual " << bypassError << '\n';
            if (offlineError > 1.0e-6f || ! std::isfinite (wetDifference) || wetDifference < 1.0e-4f
                || bypassError > 1.0e-6f) return 1;
            offline->releaseResources();
        }

        instance->releaseResources();
        if (instance->getBusCount (true) < 2) return 1;
        auto layout = instance->getBusesLayout();
        layout.inputBuses.set (1, AudioChannelSet::stereo());
        if (! instance->setBusesLayout (layout))
        {
            std::cerr << "The VST3 did not accept a stereo sidechain layout.\n";
            return 1;
        }
        instance->prepareToPlay (rate, block);
        auto* key = find (*instance, "External Sidechain");
        if (key == nullptr) return 1;
        mix->setValueNotifyingHost (1.0f);
        key->setValueNotifyingHost (1.0f);
        AudioBuffer<float> aux (4, block);
        MidiBuffer midi;
        float leakedKey = 0;
        for (int repeat = 0; repeat < 64; ++repeat)
        {
            aux.clear();
            for (int ch = 2; ch < 4; ++ch)
                for (int i = 0; i < block; ++i)
                    aux.setSample (ch, i, 0.25f * std::sin (0.13f * (repeat * block + i)));
            instance->processBlock (aux, midi);
            if (repeat >= 32)
                leakedKey = jmax (leakedKey, aux.getMagnitude (0, 0, block), aux.getMagnitude (1, 0, block));
        }
        std::cout << rate << " Hz: stereo aux enabled, key leakage into silent main " << leakedKey << '\n';
        if (! std::isfinite (leakedKey) || leakedKey > 1.0e-7f) return 1;
        instance->releaseResources();
    }
    std::cout << "VST3 SMOKE PASSED\n";
    return 0;
}

static int renderAudition (AudioProcessor& reference, AudioProcessor& otter, const File& input,
                           const File& output, double rate, int block)
{
    WavAudioFormat wav;
    auto inputStream = input.createInputStream();
    if (inputStream == nullptr) return 1;
    std::unique_ptr<AudioFormatReader> reader (wav.createReaderFor (inputStream.release(), true));
    if (reader == nullptr || reader->sampleRate != rate || reader->numChannels < 1 || reader->numChannels > 2
        || reader->lengthInSamples <= 0 || reader->lengthInSamples > (int64) (rate * 60.0))
    {
        std::cerr << "Audition requires a mono or stereo 48 kHz WAV up to one minute.\n";
        return 1;
    }

    const int frames = (int) reader->lengthInSamples;
    const int referenceDelay = reference.getLatencySamples();
    const int otterDelay = otter.getLatencySamples();
    const int tail = jmax (referenceDelay, otterDelay);
    if (jmin (referenceDelay, otterDelay) < 0 || tail > (int) rate) return 1;
    AudioBuffer<float> inputAudio (2, frames + tail);
    inputAudio.clear();
    if (! reader->read (&inputAudio, 0, frames, 0, true, true)) return 1;
    if (reader->numChannels == 1) inputAudio.copyFrom (1, 0, inputAudio, 0, 0, frames);

    const auto render = [&] (AudioProcessor& processor, int delay)
    {
        AudioBuffer<float> raw (inputAudio);
        process (processor, raw, block);
        AudioBuffer<float> aligned (2, frames);
        for (int channel = 0; channel < aligned.getNumChannels(); ++channel)
            aligned.copyFrom (channel, 0, raw, channel, delay, frames);
        return aligned;
    };
    auto a = render (reference, referenceDelay);
    auto b = render (otter, otterDelay);

    const auto aRms = rmsDb (a, 0, frames);
    const auto bRms = rmsDb (b, 0, frames);
    if (! std::isfinite (aRms) || ! std::isfinite (bRms) || jmin (aRms, bRms) < -100.0)
        return 1;
    const auto peakDb = [&] (const AudioBuffer<float>& audio)
    {
        return Decibels::gainToDecibels ((double) jmax (audio.getMagnitude (0, 0, frames),
                                                        audio.getMagnitude (1, 0, frames)));
    };
    const auto target = jmin (-20.0, -1.0 - jmax (peakDb (a) - aRms, peakDb (b) - bRms));
    a.applyGain ((float) Decibels::decibelsToGain (target - aRms));
    b.applyGain ((float) Decibels::decibelsToGain (target - bRms));

    const auto referenceFile = output.getChildFile ("Xfer-OTT.wav");
    const auto otterFile = output.getChildFile ("OTTer-Classic.wav");
    if (referenceFile.exists() || otterFile.exists())
    {
        std::cerr << "Choose a directory without existing audition WAVs.\n";
        return 1;
    }
    const auto writeWav = [&] (const File& file, const AudioBuffer<float>& audio)
    {
        auto stream = file.createOutputStream();
        if (stream == nullptr) return false;
        std::unique_ptr<AudioFormatWriter> writer (wav.createWriterFor (stream.get(), rate, 2u, 24, {}, 0));
        if (writer == nullptr) return false;
        stream.release();
        return writer->writeFromAudioSampleBuffer (audio, 0, frames);
    };
    if (! writeWav (referenceFile, a) || ! writeWav (otterFile, b)) return 1;
    std::cout << "Audition RMS (dBFS): Xfer " << rmsDb (a, 0, frames)
              << ", OTTer " << rmsDb (b, 0, frames) << "; frames " << frames << '\n';
    return 0;
}

// --vs-ott <installed OTT.vst3> <output dir> --fir-high
// This local-only comparison uses the actual hosted reference at its defaults.
static int compareFirHigh (const String& path, const File& out)
{
    if (out.createDirectory().failed()) return 1;
    constexpr int block = 256;
    constexpr firprobe::Pair pairs[] {
        { 0, -18, -70 }, { 220, -18, -70 }, { 440, -18, -70 }, { 650, -18, -70 },
        { 997, -18, -70 }, { 997, -30, -70 }, { 997, -10, -70 }, { 1200, -18, -70 },
        { 1500, -18, -70 }, { 2000, -18, -70 }, { 2300, -18, -70 }, { 997, -18, -45 },
        { 997, -18, -24 }, { 1500, -18, -45 }, { 2000, -18, -32 },
        { 997, -18, -70, 4013 }, { 997, -18, -70, 11093 }
    };
    String csv ("rate,mid_hz,mid_dbfs,high_hz,high_dbfs,xfer_db,classic_db,hq_off_db,hq_on_db,lite_off_db,lite_on_db\n");
    struct ModeSetting { int mode; bool guard; };
    const ModeSetting settings[] { { classic, true }, { linearHQ, false }, { linearHQ, true },
                                   { linearLite, false }, { linearLite, true } };
    std::vector<double> errors[5];
    for (int rate : { 44100, 48000, 96000 })
    {
        auto reference = load (path, rate, block);
        if (! reference) return 1;
        resetToDefaults (*reference);
        for (const auto& pair : pairs)
        {
            const auto input = firprobe::signal (rate, pair);
            AudioBuffer<float> referenceOutput (input);
            process (*reference, referenceOutput, block);
            const auto ref = firprobe::gain (referenceOutput, rate, pair);
            if (! std::isfinite (ref)) return 1;
            csv << rate << "," << pair.midHz << "," << pair.midDb << "," << pair.highHz << "," << pair.highDb
                << "," << String (ref, 5);
            int index = 0;
            for (const auto& setting : settings)
            {
                OTTerProcessor p;
                auto* mode = p.apvts.getParameter (pid::mode);
                mode->setValueNotifyingHost (mode->convertTo0to1 ((float) setting.mode));
                p.apvts.getParameter (pid::firHighGuard)->setValueNotifyingHost (setting.guard ? 1.0f : 0.0f);
                p.prepareToPlay (rate, block);
                AudioBuffer<float> output (input);
                process (p, output, block);
                const auto actual = firprobe::gain (output, rate, pair);
                if (! std::isfinite (actual)) return 1;
                csv << "," << String (actual, 5);
                errors[index++].push_back (actual - ref);
            }
            csv << "\n";
        }
    }
    const char* labels[] = { "Classic", "HQ off", "HQ on", "Lite off", "Lite on" };
    for (int i = 0; i < 5; ++i)
        std::cout << labels[i] << ": " << fmt (stats (errors[i])) << std::endl;
    return out.getChildFile ("fir-high.csv").replaceWithText (csv) ? 0 : 1;
}

int run (const StringArray& args)
{
    if (args.size() == 3 && args[2] == "--fir-high")
        return compareFirHigh (args[0], File::getCurrentWorkingDirectory().getChildFile (args[1]));
    const bool fitRequested = args.size() == 3 && args[2] == "--fit137";
    const bool audition = args.size() == 4 && args[2] == "--listen";
    if (args.size() > 2 && ! fitRequested && ! audition)
    {
        std::cerr << "Expected optional --fir-high, --fit137 or --listen <48 kHz WAV> after the output directory." << std::endl;
        return 2;
    }
    const double sr = 48000.0;
    const int block = 512;
    auto ott = load (args[0], sr, block);
    if (ott == nullptr) return 1;

    if (args[1] == "--list")
    {
        auto& ps = ott->getParameters();
        for (int i = 0; i < ps.size(); ++i)
        {
            auto* p = ps[i];
            std::cout << i << "  " << p->getName (64) << "  default " << p->getDefaultValue()
                      << " = '" << p->getText (p->getDefaultValue(), 64) << "'  [0]='" << p->getText (0.0f, 64)
                      << "' [0.5]='" << p->getText (0.5f, 64) << "' [1]='" << p->getText (1.0f, 64) << "'" << std::endl;
        }
        return 0;
    }

    const File outDir = File::getCurrentWorkingDirectory().getChildFile (args[1]);
    if (outDir.createDirectory().failed()) return 1;

    OTTerProcessor otr;
    otr.setPlayConfigDetails (2, 2, sr, block);
    otr.prepareToPlay (sr, block);
    auto setO = [&] (const String& id, float v)
    {
        auto* prm = otr.apvts.getParameter (id);
        prm->setValueNotifyingHost (prm->convertTo0to1 (v));
    };

    // One setting, applied to both plug-ins. Values in OTT's units (percent).
    struct Setting { String name; float depth = 100, time = 100, up = 100, down = 100, thresh = 100; };
    auto apply = [&] (const Setting& st, int soloBand)
    {
        resetToDefaults (*ott);
        setByText (find (*ott, "Depth"), st.depth);
        setByText (find (*ott, "Time"), st.time);
        setByText (find (*ott, "Upwd Strgth"), st.up);
        setByText (find (*ott, "Dnwd Strgth"), st.down);
        for (auto* t : { "Thresh L", "Thresh M", "Thresh H" }) setByText (find (*ott, t), st.thresh);

        for (auto* prm : otr.getParameters())
            if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
                rp->setValueNotifyingHost (rp->getDefaultValue());
        setO (pid::mode, (float) classic);
        setO (pid::engine, (float) ottModel);
        setO (pid::staticFit137, fitRequested ? 1.0f : 0.0f);
        setO (pid::depth, st.depth);
        setO (pid::time, timeParamFromPercent (st.time));
        setO (pid::upward, jmin (100.0f, st.up));
        setO (pid::downward, jmin (100.0f, st.down));
        for (int b = 0; b < numBands; ++b)
        {
            const float sh = (st.thresh / 100.0f - 1.0f) * ottmodel::bands[b].shiftPerUnit;
            setO (bandId (b, pid::thrUp), ottmodel::bands[b].tu + sh);
            setO (bandId (b, pid::thrDown), ottmodel::bands[b].td + sh);
        }

        if (soloBand >= 0)
        {
            const char* gains[] = { "Gain L", "Gain M", "Gain H" };
            for (int b = 0; b < numBands; ++b)
                if (b != soloBand)
                    find (*ott, gains[b])->setValueNotifyingHost (0.0f); // -inf
            setO (bandId (soloBand, pid::solo), 1.0f);
        }
        otr.updateReportedLatency();

        // settle parameter smoothing and envelopes on silence
        AudioBuffer<float> sil (2, (int) sr / 2);
        sil.clear(); process (*ott, sil, block);
        sil.clear(); process (otr, sil, block);
    };

    if (audition)
    {
        apply ({ "default" }, -1);
        return renderAudition (*ott, otr, File::getCurrentWorkingDirectory().getChildFile (args[3]),
                               outDir, sr, block);
    }

    String report;
    report << "# OTTer vs Xfer OTT (measured)\n\n"
           << "Generated by `OTTerTests --vs-ott`. OTT " << ott->getPluginDescription().version
           << " (VST3), 48 kHz, block 512. OTTer: OTT Model engine, Classic crossover. Static fit: "
           << (fitRequested ? "OTT 1.37" : "off") << ".\n\n";

    // --- A. static curves, one band active -----------------------------------
    const Setting staticSettings[] = { { "default" }, { "depth 50 %", 50 }, { "upward 50 %", 100, 100, 50 },
                                       { "downward 50 %", 100, 100, 100, 50 }, { "thresh 150 %", 100, 100, 100, 100, 150 },
                                       { "thresh 50 %", 100, 100, 100, 100, 50 }, { "time 640 %", 100, 640 } };
    const double toneHz[] = { 40.0, 470.0, 8000.0 };
    String csv ("setting,band,input_dbfs,ott_gain_db,otter_gain_db,diff_db\n");
    report << "## A. Static curves (one band active, sine 40 Hz / 470 Hz / 8 kHz, -90 to 0 dBFS in 5 dB steps)\n\n"
           << "| Setting | Low | Mid | High |\n|---|---|---|---|\n";
    std::vector<double> allStatic;
    for (const auto& st : staticSettings)
    {
        report << "| " << st.name;
        for (int b = 0; b < numBands; ++b)
        {
            apply (st, b);
            std::vector<double> errs;
            for (int lvl = -90; lvl <= 0; lvl += 5)
            {
                const int n = (int) sr;
                AudioBuffer<float> in (2, n);
                const float a = std::pow (10.0f, (float) lvl / 20.0f);
                for (int i = 0; i < n; ++i)
                {
                    const float v = a * (float) std::sin (MathConstants<double>::twoPi * toneHz[b] * i / sr);
                    in.setSample (0, i, v); in.setSample (1, i, v);
                }
                AudioBuffer<float> o1 (in), o2 (in);
                process (*ott, o1, block);
                process (otr, o2, block);
                const double inDb = rmsDb (in, n / 2, n / 2);
                const double g1 = rmsDb (o1, n / 2, n / 2) - inDb, g2 = rmsDb (o2, n / 2, n / 2) - inDb;
                csv << st.name << "," << b << "," << lvl << "," << String (g1, 3) << "," << String (g2, 3) << "," << String (g2 - g1, 3) << "\n";
                errs.push_back (g2 - g1);
                allStatic.push_back (g2 - g1);
            }
            const auto s2 = stats (errs);
            report << " | " << String (s2.median, 2) << " / " << String (s2.max, 2);
        }
        report << " |\n";
    }
    report << "\nCells: median / max |OTTer - OTT| in dB over the 19 levels. All: " << fmt (stats (allStatic)) << "\n\n";
    outDir.getChildFile ("static_curves.csv").replaceWithText (csv);

    // --- B. envelopes on program-like material, all bands active ---------------
    auto program = [&] (int kind)
    {
        const int n = (int) sr * 6;
        AudioBuffer<float> b (2, n);
        Random r (7);
        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr;
            float l = 0, rr = 0;
            if (kind == 0) // the Faust test: 220 Hz bursts left, 3 kHz in the gaps right, 3 Hz
            {
                const bool g = (i % (int) (sr / 3)) < (int) (sr / 6);
                l = g ? 0.3f * (float) std::sin (MathConstants<double>::twoPi * 220.0 * t) : 0.0f;
                rr = g ? 0.0f : 0.03f * (float) std::sin (MathConstants<double>::twoPi * 3000.0 * t);
            }
            else if (kind == 1) // drums at 120 BPM: kick, snare, hats
            {
                const double beat = std::fmod (t, 0.5), bar = std::fmod (t, 1.0), eighth = std::fmod (t, 0.25);
                const float kick = beat < 0.3 ? 0.8f * (float) (std::exp (-beat * 18.0) * std::sin (MathConstants<double>::twoPi * (50.0 * beat + 60.0 * (1.0 - std::exp (-beat * 30.0)) / 30.0))) : 0.0f;
                const double sn = bar - 0.5;
                const float snare = (sn >= 0 && sn < 0.25) ? 0.35f * (float) std::exp (-sn * 25.0) * (r.nextFloat() * 2.0f - 1.0f) : 0.0f;
                const float hat = 0.08f * (float) std::exp (-eighth * 80.0) * (r.nextFloat() * 2.0f - 1.0f);
                l = kick + snare + hat; rr = kick + snare * 0.8f + hat * 1.2f;
            }
            else // noise with level steps every 0.5 s (-50 ... -6 dBFS)
            {
                const float steps[] = { -30, -6, -50, -20, -40, -12 };
                const float a = std::pow (10.0f, steps[(int) (t / 0.5) % 6] / 20.0f);
                l = a * (r.nextFloat() * 2.0f - 1.0f); rr = a * (r.nextFloat() * 2.0f - 1.0f);
            }
            b.setSample (0, i, l); b.setSample (1, i, rr);
        }
        return b;
    };
    const char* programNames[] = { "Faust burst test (220 Hz L / 3 kHz R)", "synthetic drums", "noise level steps" };
    const Setting envSettings[] = { { "default" }, { "depth 50 %", 50 }, { "time 280 %", 100, 280 }, { "time 640 %", 100, 640 } };

    report << "## B. 50 ms envelopes, all bands active\n\n"
           << "| Program | Setting | Envelope error (median / p95 / max) | Level OTTer - OTT |\n|---|---|---|---|\n";
    otr.updateReportedLatency();
    const int lat = ott->getLatencySamples() - otr.getLatencySamples();
    jassert (lat >= 0);
    for (int kind = 0; kind < 3; ++kind)
        for (const auto& st : envSettings)
        {
            apply (st, -1);
            auto in = program (kind);
            AudioBuffer<float> o1 (in), o2 (in);
            process (*ott, o1, block);
            process (otr, o2, block);
            const int w = (int) (0.05 * sr), n = in.getNumSamples();
            std::vector<double> errs;
            double e1 = 0, e2 = 0;
            for (int s0 = (int) sr; s0 + w + lat < n; s0 += w)
            {
                const double a = rmsDb (o1, s0 + lat, w), b2 = rmsDb (o2, s0, w);
                if (a > -80.0) errs.push_back (b2 - a);
            }
            for (int c = 0; c < 2; ++c)
                for (int i = (int) sr; i + lat < n; ++i)
                {
                    e1 += (double) o1.getSample (c, i + lat) * o1.getSample (c, i + lat);
                    e2 += (double) o2.getSample (c, i) * o2.getSample (c, i);
                }
            const auto s2 = stats (errs);
            report << "| " << programNames[kind] << " | " << st.name << " | " << String (s2.median, 2) << " / "
                   << String (s2.p95, 2) << " / " << String (s2.max, 2) << " dB | "
                   << String (10.0 * std::log10 ((e2 + 1e-30) / (e1 + 1e-30)), 2) << " dB |\n";
        }

    report << "\nEnvelope error: |OTTer - OTT| of 50 ms RMS windows (after 1 s settling, windows where OTT is above -80 dBFS). "
           << "Latency difference compensated: " << lat << " samples.\n";
    outDir.getChildFile ("report.md").replaceWithText (report);
    std::cout << report << std::endl;
    return 0;
}
} // namespace vsott
