// Offline checks for OTTer's DSP. Run: OTTerTests.exe  (exit code 0 = all passed)
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"

using namespace juce;
using namespace otter;

static int failures = 0;

static void check (bool ok, const String& what, const String& detail)
{
    std::cout << (ok ? "  [PASS] " : "  [FAIL] ") << what << "  (" << detail << ")" << std::endl;
    if (! ok) ++failures;
}

static void setP (OTTerProcessor& p, const String& id, float v)
{
    auto* prm = p.apvts.getParameter (id);
    jassert (prm != nullptr);
    prm->setValueNotifyingHost (prm->convertTo0to1 (v));
}

static void resetAll (OTTerProcessor& p)
{
    for (auto* prm : p.getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (prm))
            rp->setValueNotifyingHost (rp->getDefaultValue());
}

static void neutral (OTTerProcessor& p)
{
    setP (p, pid::upward, 0.0f);
    setP (p, pid::downward, 0.0f);
    for (int b = 0; b < numBands; ++b) setP (p, bandId (b, pid::gain), 0.0f);
}

static AudioBuffer<float> run (OTTerProcessor& p, const AudioBuffer<float>& in, int block = 512)
{
    AudioBuffer<float> out (in);
    MidiBuffer midi;
    for (int s = 0; s < out.getNumSamples(); s += block)
    {
        const int n = jmin (block, out.getNumSamples() - s);
        AudioBuffer<float> view (out.getArrayOfWritePointers(), out.getNumChannels(), s, n);
        p.processBlock (view, midi);
    }
    return out;
}

// Let the convolution engines pick up their freshly designed kernels.
static void warmUp (OTTerProcessor& p)
{
    AudioBuffer<float> silence (2, 512);
    MidiBuffer midi;
    for (int i = 0; i < 60; ++i)
    {
        silence.clear();
        p.processBlock (silence, midi);
        Thread::sleep (10);
    }
}

static AudioBuffer<float> noise (int n, float rms, int seed = 1)
{
    Random r (seed);
    AudioBuffer<float> b (2, n);
    const float a = rms * std::sqrt (3.0f);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < n; ++i)
            b.setSample (c, i, (r.nextFloat() * 2.0f - 1.0f) * a);
    return b;
}

static AudioBuffer<float> sine (int n, double sr, double hz, float amp)
{
    AudioBuffer<float> b (2, n);
    for (int i = 0; i < n; ++i)
    {
        const float v = amp * (float) std::sin (MathConstants<double>::twoPi * hz * i / sr);
        b.setSample (0, i, v);
        b.setSample (1, i, v);
    }
    return b;
}

static float rmsDb (const AudioBuffer<float>& b, int start, int len)
{
    double sum = 0.0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = start; i < start + len; ++i)
            sum += (double) b.getSample (c, i) * b.getSample (c, i);
    return (float) (10.0 * std::log10 (sum / (len * b.getNumChannels()) + 1e-30));
}

// max |out[i] - in[i - delay]| in dB relative to full scale
static float nullDb (const AudioBuffer<float>& in, const AudioBuffer<float>& out, int delay)
{
    float worst = 0.0f;
    for (int c = 0; c < in.getNumChannels(); ++c)
        for (int i = delay + 4096; i < in.getNumSamples(); ++i)
            worst = jmax (worst, std::abs (out.getSample (c, i) - in.getSample (c, i - delay)));
    return Decibels::gainToDecibels (worst, -200.0f);
}

// Renders the editor to a PNG, with some fake signal in the meters.
static int screenshot (const String& path, bool nerd)
{
    OTTerProcessor p;
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    if (nerd)
        if (auto* b = dynamic_cast<Button*> (ed->findChildWithID ("nerd")))
            b->triggerClick();
    MessageManager::getInstance()->runDispatchLoopUntil (100);

    const float det[] = { -14.0f, -24.0f, -30.0f }, out[] = { -22.0f, -28.0f, -33.0f };
    for (int i = 0; i < 20; ++i)
    {
        for (int b = 0; b < numBands; ++b)
        {
            p.meters.bandDet[b] = det[b];
            p.meters.bandOut[b] = out[b];
        }
        MessageManager::getInstance()->runDispatchLoopUntil (40);
    }

    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.5f);
    File f (File::getCurrentWorkingDirectory().getChildFile (path));
    f.deleteFile();
    FileOutputStream os (f);
    PNGImageFormat png;
    const bool ok = os.openedOk() && png.writeImageToStream (img, os);
    std::cout << (ok ? "wrote " : "failed ") << f.getFullPathName() << std::endl;
    return ok ? 0 : 1;
}

// Dev helper: composite SVG files (same viewBox) onto a dark card and save as PNG.
//   OTTerTests --svg out.png width a.svg [b.svg ...]
static int renderSvgs (const StringArray& args)
{
    const File out = File::getCurrentWorkingDirectory().getChildFile (args[0]);
    const int w = args[1].getIntValue();
    OwnedArray<Drawable> ds;
    Rectangle<float> vb;
    for (int i = 2; i < args.size(); ++i)
    {
        auto xml = XmlDocument::parse (File::getCurrentWorkingDirectory().getChildFile (args[i]));
        if (xml == nullptr) { std::cout << "cannot parse " << args[i] << std::endl; return 1; }
        if (vb.isEmpty())
        {
            // all files share the first file's viewBox
            const auto n = StringArray::fromTokens (xml->getStringAttribute ("viewBox"), " ,", "");
            if (n.size() == 4)
                vb = { n[0].getFloatValue(), n[1].getFloatValue(), n[2].getFloatValue(), n[3].getFloatValue() };
        }
        ds.add (Drawable::createFromSVG (*xml).release());
    }
    if (vb.isEmpty()) vb = { 0, 0, 560, 330 };
    const int h = roundToInt (w * vb.getHeight() / vb.getWidth());
    Image img (Image::ARGB, w, h, true, SoftwareImageType());
    {
        Graphics g (img);
        g.fillAll (Colour (0xff15181c));
        const auto t = AffineTransform::translation (-vb.getX(), -vb.getY()).scaled ((float) w / vb.getWidth());
        for (auto* d : ds) d->draw (g, 1.0f, t);
    }
    out.deleteFile();
    FileOutputStream os (out);
    PNGImageFormat png;
    png.writeImageToStream (img, os);
    std::cout << "wrote " << out.getFullPathName() << std::endl;
    return 0;
}

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc >= 5 && String (argv[1]) == "--svg")
    {
        StringArray a;
        for (int i = 2; i < argc; ++i) a.add (argv[i]);
        return renderSvgs (a);
    }
    if (argc >= 3 && String (argv[1]) == "--shot")
        return screenshot (argv[2], argc >= 4 && String (argv[3]) == "--nerd");

    const double sr = 48000.0;
    const int len = (int) sr * 2;

    OTTerProcessor p;
    p.prepareToPlay (sr, 512);

    std::cout << "OTTer DSP checks @ 48 kHz" << std::endl;

    // 1. Neutral settings null against the delayed input -----------------------
    for (int mode : { (int) linearHQ, (int) linearLite })
    {
        resetAll (p);
        neutral (p);
        setP (p, pid::mode, (float) mode);
        p.updateReportedLatency();
        warmUp (p);
        const int lat = p.getLatencySamples();
        const auto in = noise (len, 0.1f);
        const auto out = run (p, in);
        const float err = nullDb (in, out, lat);
        check (lat == (tapsForMode (mode, sr) - 1) / 2, String ("latency reported, mode ") + String (mode), String (lat) + " samples");
        check (err < -100.0f, String ("neutral null test, mode ") + String (mode), String (err, 1) + " dB");
    }

    // 2. Depth 0 = delayed dry, even with heavy compression ---------------------
    {
        resetAll (p);
        setP (p, pid::depth, 0.0f);
        p.updateReportedLatency();
        warmUp (p);
        const auto in = noise (len, 0.1f, 2);
        const auto out = run (p, in);
        const float err = nullDb (in, out, p.getLatencySamples());
        check (err < -120.0f, "depth 0 = dry", String (err, 1) + " dB");
    }

    // 3. Linear crossover really splits -----------------------------------------
    {
        auto bandLevel = [&] (double hz, int soloBand)
        {
            resetAll (p);
            neutral (p);
            setP (p, bandId (soloBand, pid::solo), 1.0f);
            warmUp (p);
            const auto in = sine (len, sr, hz, 0.5f);
            const auto out = run (p, in);
            return rmsDb (out, len / 2, len / 2) - rmsDb (in, len / 2, len / 2);
        };
        const float lowInLow = bandLevel (50.0, 0), lowInHigh = bandLevel (50.0, 2);
        const float hiInHigh = bandLevel (10000.0, 2), hiInLow = bandLevel (10000.0, 0);
        const float midInMid = bandLevel (700.0, 1), midInLow = bandLevel (700.0, 0);
        check (std::abs (lowInLow) < 0.5f, "50 Hz lives in LOW", String (lowInLow, 2) + " dB");
        check (lowInHigh < -60.0f, "50 Hz not in HIGH", String (lowInHigh, 1) + " dB");
        check (std::abs (hiInHigh) < 0.5f, "10 kHz lives in HIGH", String (hiInHigh, 2) + " dB");
        check (hiInLow < -60.0f, "10 kHz not in LOW", String (hiInLow, 1) + " dB");
        check (std::abs (midInMid) < 0.5f, "700 Hz lives in MID", String (midInMid, 2) + " dB");
        check (midInLow < -60.0f, "700 Hz not in LOW", String (midInLow, 1) + " dB");
    }

    // 4. Classic: allpass sum keeps level -----------------------------------
    {
        resetAll (p);
        neutral (p);
        setP (p, pid::mode, (float) classic);
        p.updateReportedLatency();
        warmUp (p);
        const auto in = noise (len, 0.1f, 3);
        const auto out = run (p, in);
        const float diff = rmsDb (out, len / 2, len / 2) - rmsDb (in, len / 2, len / 2);
        check (p.getLatencySamples() == 0, "classic has 0 latency", String (p.getLatencySamples()));
        check (std::abs (diff) < 0.2f, "classic neutral keeps level", String (diff, 3) + " dB");
    }

    // 5. Auto gain ----------------------------------------------------------
    for (int mode : { (int) linearHQ, (int) classic })
    {
        resetAll (p);
        setP (p, pid::mode, (float) mode);
        setP (p, pid::autoGain, 1.0f);
        setP (p, pid::outGain, 0.0f);
        p.updateReportedLatency();
        warmUp (p);
        const int n = (int) sr * 8;
        const auto in = noise (n, 0.05f, 4);
        const auto out = run (p, in);
        const float diff = rmsDb (out, n - (int) sr * 2, (int) sr * 2) - rmsDb (in, n - (int) sr * 2, (int) sr * 2);
        check (std::abs (diff) < 1.5f, String ("auto gain matches loudness, mode ") + String (mode), String (diff, 2) + " dB");
    }

    // 6. Every preset on noise: finite, and the clipper holds the ceiling ---
    for (int preset = 0; preset < OTTerProcessor::getPresetNames().size(); ++preset)
    {
        p.applyPreset (preset);
        warmUp (p);
        auto in = noise (len, 0.3f, 5 + preset);
        const auto out = run (p, in);
        bool finite = true;
        float peak = 0.0f;
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < len; ++i)
            {
                finite = finite && std::isfinite (out.getSample (c, i));
                peak = jmax (peak, std::abs (out.getSample (c, i)));
            }
        const bool clipOn = p.apvts.getRawParameterValue (pid::clip)->load() > 0.5f;
        check (finite && (! clipOn || peak <= 1.0f) && peak < Decibels::decibelsToGain (1.0f),
               "preset '" + OTTerProcessor::getPresetNames()[preset] + "'",
               "peak " + String (Decibels::gainToDecibels (peak), 1) + " dBFS" + (clipOn ? ", clipper on" : ""));
    }

    // 7. Otter mode round trip restores settings ---------------------------
    {
        resetAll (p);
        setP (p, pid::depth, 42.0f);
        p.setOtterMode (true);
        const float cooked = p.apvts.getRawParameterValue (pid::depth)->load();
        p.setOtterMode (false);
        const float back = p.apvts.getRawParameterValue (pid::depth)->load();
        check (cooked == 100.0f && std::abs (back - 42.0f) < 0.01f, "certified otter mode restores",
               "cooked " + String (cooked) + ", back " + String (back));
    }

    std::cout << (failures == 0 ? "ALL PASSED" : String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
