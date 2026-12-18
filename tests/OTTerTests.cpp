// Offline checks for OTTer's DSP. Run: OTTerTests.exe  (exit code 0 = all passed)
#include <juce_audio_utils/juce_audio_utils.h>
#include "../Source/PluginProcessor.h"
#include "FirHighProbe.h"
#include "../Source/ui/Thresholds.h"
#include "../Source/ui/UpdateNotice.h"

#include <array>
#include <complex>
#include <chrono>
#include <cstring>
#include <limits>
#include <numeric>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <psapi.h>
#endif

#if defined(_WIN32) && defined(_MSC_VER) && defined(_DEBUG)
 #include <crtdbg.h>
 #include <cstdlib>
 #include <new>
#endif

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

// Dynamics fully neutral on both engines: the OTT model still applies its
// depth-dependent makeup with Upward and Downward at 0, so Depth goes to 0 too.
static void neutral (OTTerProcessor& p)
{
    setP (p, pid::depth, 0.0f);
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

// Settle parameter ramps and envelope history. Initial kernels are ready at prepareToPlay.
static void warmUp (OTTerProcessor& p)
{
    AudioBuffer<float> silence (2, 512);
    MidiBuffer midi;
    for (int i = 0; i < 60; ++i)
    {
        silence.clear();
        p.processBlock (silence, midi);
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

static Component* findControl (Component& root, const String& id)
{
    if (root.getComponentID() == id) return &root;
    for (auto* child : root.getChildren())
        if (auto* found = findControl (*child, id)) return found;
    return nullptr;
}

static ReleaseCheck::Result releaseFixture (const String& tag)
{
    var release (new DynamicObject());
    auto& object = *release.getDynamicObject();
    object.setProperty ("tag_name", tag);
    object.setProperty ("draft", false);
    object.setProperty ("prerelease", false);
    object.setProperty ("html_url", "https://example.com/ignored");
    return ReleaseCheck::parseResponse (200, JSON::toString (release));
}

static void releaseChecks()
{
    using State = ReleaseCheck::State;
    const auto next = releaseFixture ("v999.10.2");
    check (next.state == State::updateAvailable && next.version == "999.10.2"
           && next.releaseUrl == "https://github.com/IonlyDJonVinyl/OTTer/releases/tag/v999.10.2",
           "update links target the validated OTTer release tag", next.releaseUrl);
    check (releaseFixture (OTTER_VERSION).state == State::upToDate
           && releaseFixture ("v" OTTER_VERSION "+build.2").state == State::upToDate
           && releaseFixture ("0.0.1").state == State::upToDate,
           "same and older releases stay quiet", OTTER_VERSION);
    check (releaseFixture ("v999.10.2-rc.1").state == State::noPublicRelease
           && ReleaseCheck::parseResponse (200, R"({"tag_name":"v999.1.0","draft":true,"prerelease":false})").state == State::noPublicRelease
           && ReleaseCheck::parseResponse (200, R"({"tag_name":"v999.1.0","draft":false,"prerelease":true})").state == State::noPublicRelease,
           "drafts and preview releases stay quiet", "stable releases only");
    check (ReleaseCheck::parseResponse (404, {}).state == State::noPublicRelease
           && ReleaseCheck::parseResponse (403, {}).state == State::unavailable
           && ReleaseCheck::parseResponse (200, "bad JSON").state == State::unavailable
           && releaseFixture ("999.2.0/path").state == State::unavailable
           && releaseFixture ("v999.02.0").state == State::unavailable,
           "missing, invalid and failed responses never report an update", "no release, invalid tag, bad response");

    OTTerProcessor processor;
    std::unique_ptr<AudioProcessorEditor> editor (processor.createEditor());
    auto* overlay = dynamic_cast<otter::ui::UpdateNotice*> (findControl (*editor, "updateNotice"));
    auto* version = dynamic_cast<Button*> (findControl (*editor, "checkForUpdates"));
    auto* later = dynamic_cast<Button*> (findControl (*editor, "updateLater"));
    auto* link = dynamic_cast<Button*> (findControl (*editor, "viewRelease"));
    auto* close = dynamic_cast<Button*> (findControl (*editor, "closeUpdate"));
    const bool present = overlay && version && later && link && close;
    check (present && ! overlay->isVisible() && ReleaseCheck::getResult().state == State::idle,
           "editor starts with no update overlay or test network request", "offline fixture");
    if (! present) return;
    overlay->present (next);
    const bool visible = overlay->isVisible() && link->isVisible() && later->isVisible()
                      && ! link->getBounds().intersects (later->getBounds());
    later->onClick();
    check (visible && ! overlay->isVisible(), "Later dismisses the update without leaving the editor", "new release");
    overlay->present (ReleaseCheck::parseResponse (404, {}));
    const bool hiddenLink = ! link->isVisible();
    close->onClick();
    check (hiddenLink && ! overlay->isVisible(), "an unavailable public release has no download link", "Close dismisses");
}

// Renders the editor to a PNG while processing a real signal.
static int screenshot (const String& path, bool nerd, float uiScale, int page,
                       const String& updateTag, bool hover)
{
    OTTerProcessor p;
    p.prepareToPlay (48000.0, 512);
    std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
    if (nerd)
    {
        if (auto* b = dynamic_cast<Button*> (findControl (*ed, "nerd")))
            b->triggerClick();
    }
    MessageManager::getInstance()->runDispatchLoopUntil (100);

    if (nerd && page != 1)
    {
        std::function<void (Component&)> selectPage = [&] (Component& parent)
        {
            for (auto* child : parent.getChildren())
                if (child->getComponentID() == "advancedPage")
                    dynamic_cast<ComboBox&> (*child).setSelectedId (page, sendNotificationSync);
                else
                    selectPage (*child);
        };
        selectPage (*ed);
    }

    MidiBuffer midi;
    auto signal = noise (512, 0.1f, 42);
    for (int i = 0; i < 80; ++i)
    {
        AudioBuffer<float> block (signal);
        p.processBlock (block, midi);
        if (i % 4 == 0) MessageManager::getInstance()->runDispatchLoopUntil (35);
    }

    // --scale s: resize the window like a user would, then capture it 1:1
    if (uiScale > 0.0f)
    {
        ed->setSize (roundToInt (ed->getWidth() * uiScale), roundToInt (ed->getHeight() * uiScale));
        MessageManager::getInstance()->runDispatchLoopUntil (100);
        std::cout << "window " << ed->getWidth() << " x " << ed->getHeight() << std::endl;
    }
    if (updateTag.isNotEmpty())
    {
        auto* notice = dynamic_cast<otter::ui::UpdateNotice*> (findControl (*ed, "updateNotice"));
        if (notice == nullptr) return 1;
        notice->present (releaseFixture (updateTag));
        if (hover)
            if (auto* button = dynamic_cast<Button*> (findControl (*notice, "viewRelease")))
                button->setState (Button::buttonOver);
    }
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, uiScale > 0.0f ? 1.0f : 1.5f);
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
    juce::Rectangle<float> vb;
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

//==============================================================================
// Independent double-precision transcription of co.xfer_ott's band gain from
// faustlibraries compressors.lib @ c0af057 (MIT, David Braun). Typed from the Faust
// source, not from Source/dsp/OttModel.h, so it catches porting mistakes.
struct FaustBandRef
{
    int K; double depth, time, upward, downward, thresh, sr;
    double e = 0.0;

    static double soft (double w, double z) { return std::max (z, 0.0) + w * std::log (1.0 + std::exp (0.0 - std::abs (z) / w)); }
    static double bpf (double x, std::initializer_list<std::pair<double, double>> pts)
    {
        auto prev = *pts.begin();
        if (x <= prev.first) return prev.second;
        for (auto& pt : pts)
        {
            if (x <= pt.first) return prev.second + (pt.second - prev.second) * (x - prev.first) / (pt.first - prev.first);
            prev = pt;
        }
        return prev.second;
    }
    double tr (double pct) const
    {
        if (K == 0) return bpf (pct, { { 0, 0.0100376 }, { 50, 0.0148167 }, { 100, 0.030877 } });
        if (K == 1) return bpf (pct, { { 0, 0.0118089 }, { 50, 0.0174314 }, { 100, 0.030877 } });
        return bpf (pct, { { 0, 0.00702632 }, { 50, 0.00702632 }, { 100, 0.0103717 } });
    }
    double gain (double l, double r)
    {
        const double tu[] = { -46.0171, -46.5885, -47.4393 }, wu[] = { 0.0552, 0.4509, 0.0338 };
        const double su[] = { 0.74786, 0.75601, 0.74738 }, td[] = { -38.9401, -34.8204, -41.6879 };
        const double wd[] = { 0.5, 0.530023, 0.5 }, mk[] = { 14.0348, 9.05203, 14.064 };
        const double cu[] = { 35.901, 36.285, 35.872 }, gmin[] = { -26.26, -31.70, -25.95 };
        const double ta[] = { 0.00621537, 0.006, 0.0096577 }, sh[] = { 23.009, 23.743, 24.021 };
        const double mA[] = { 1.83819, 1.63851, 1.84440 }, mB[] = { -1.21424, -0.83224, -1.22723 }, mC[] = { 0.37606, 0.19373, 0.38284 };
        const double dA[] = { 0.96509, 0.96161, 0.97286 }, dB[] = { 0.03154, 0.02205, 0.05778 }, dC[] = { 0.00337, 0.01634, -0.03064 };

        const double tp = 100.0 * std::max (0.0, time);
        const double trel = tr (std::min (100.0, tp)) * std::max (1.0, tp / 100.0);
        const double ca = -std::expm1 (-1.0 / (std::max (1e-5, ta[K]) * sr));
        const double cr = -std::expm1 (-1.0 / (std::max (1e-4, trel) * sr));
        const double x2 = 0.5 * (l * l + r * r);
        double en = e + (x2 > e ? ca : cr) * (x2 - e);
        e = en * (en > 1e-30 ? 1.0 : 0.0);
        const double E = 10.0 * std::log10 (std::max (e, 1e-20));
        const double tsh = (thresh - 1.0) * sh[K];
        const double d = depth;
        const double mks = d * (mA[K] + d * (mB[K] + d * mC[K]));
        const double ups = std::max (0.0, d) * std::max (0.0, upward);
        const double fd = bpf (downward, { { 0, 0 }, { 0.2, 0.189716 }, { 0.4, 0.389364 }, { 0.6, 0.590038 },
                                           { 0.8, 0.793116 }, { 1, 1 }, { 2, 2 } });
        const double dns = std::min (1.0, d * (dA[K] + d * (dB[K] + d * dC[K])) * fd);
        const double gdb = mks * mk[K] + std::min (cu[K], ups * su[K] * soft (wu[K], tu[K] + tsh - E))
                         - dns * soft (wd[K], E - td[K] - tsh);
        return std::pow (10.0, std::max (gmin[K], gdb) / 20.0);
    }
};

// A test signal for one band: sine bursts at several levels with silences.
static std::vector<float> levelSteps (double sr, double hz)
{
    const float levels[] = { -20.0f, -60.0f, 0.0f, -100.0f, -35.0f, -80.0f, -10.0f };
    std::vector<float> x;
    for (float db : levels)
    {
        const int n = (int) (0.3 * sr);
        for (int i = 0; i < n; ++i)
            x.push_back (std::pow (10.0f, db / 20.0f) * (float) std::sin (MathConstants<double>::twoPi * hz * (double) x.size() / sr));
        for (int i = 0; i < n / 3; ++i) x.push_back (0.0f);
    }
    return x;
}

static void modelChecks()
{
    namespace om = otter::ottmodel;
    std::cout << "OTT model engine" << std::endl;

    // A. Port fidelity: OttModel.h vs the transcription, per sample, several settings.
    struct Case { double depth, time, upward, downward, thresh; };
    const Case cases[] = { { 1, 1, 1, 1, 1 }, { 0.5, 2.8, 0.7, 0.4, 1 }, { 0.25, 0.3, 1, 0.9, 1.4 }, { 1, 6.4, 0.3, 1, 0.6 } };
    for (double sr : { 44100.0, 96000.0 })
    for (const auto& c : cases)
    for (int k = 0; k < 3; ++k)
    {
        FaustBandRef ref { k, c.depth, c.time, c.upward, c.downward, c.thresh, sr };
        om::Band band;
        om::Band::Settings s;
        const auto& bc = om::bands[k];
        const float d = (float) c.depth, tp = (float) (100.0 * c.time), sh = (float) ((c.thresh - 1.0) * bc.shiftPerUnit);
        s.tu = bc.tu + sh; s.td = bc.td + sh;
        s.ups = d * (float) c.upward;
        s.dns = std::min (1.0f, om::downShape (k, d) * om::downStrength ((float) c.downward));
        s.makeupDb = om::makeupShape (k, d) * bc.mk;
        s.ca = om::coef (bc.ta, sr);
        s.cr = om::coef (om::releaseSeconds (k, tp), sr);

        const auto x = levelSteps (sr, k == 0 ? 50.0 : k == 1 ? 470.0 : 6000.0);
        double worst = 0.0;
        for (float v : x)
        {
            float l = v, r = 0.5f * v, det, pk;
            const double g = ref.gain (v, 0.5 * v);
            band.process (k, &l, &r, 1, s, det, pk);
            if (std::abs (v) > 1e-7f)
                worst = std::max (worst, std::abs (20.0 * std::log10 (std::abs (l / v)) - 20.0 * std::log10 (g)));
        }
        check (worst < 0.01, "port matches Faust co.xfer_ott, band " + String (k) + ", sr " + String (sr / 1000.0, 1)
                                 + ", depth " + String (c.depth) + " time " + String (c.time),
               "max " + String (worst, 5) + " dB");
    }

    // B. Static curve through the whole plugin (Classic crossover, band soloed):
    //    steady sine gain vs the transcription on the same sine.
    const double sr = 48000.0;
    OTTerProcessor p;
    p.prepareToPlay (sr, 512);
    std::vector<double> errors;
    double worstStatic = 0.0;
    String where;
    for (int k = 0; k < 3; ++k)
        for (float db : { -90.0f, -70.0f, -50.0f, -40.0f, -30.0f, -15.0f, -3.0f })
            for (float depth : { 100.0f, 50.0f })
            {
                resetAll (p);
                setP (p, pid::mode, (float) classic);
                setP (p, pid::depth, depth);
                setP (p, bandId (k, pid::solo), 1.0f);
                p.updateReportedLatency();
                warmUp (p);
                const double hz = k == 0 ? 30.0 : k == 1 ? 470.0 : 9000.0;
                const int n = (int) sr;
                const auto in = sine (n, sr, hz, std::pow (10.0f, db / 20.0f));
                const auto out = run (p, in);
                FaustBandRef ref { k, depth / 100.0, 1, 1, 1, 1, sr };
                double gsum = 0.0, xsum = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    const double x = in.getSample (0, i), g = ref.gain (x, x);
                    if (i >= n / 2) { gsum += g * g * x * x; xsum += x * x; }
                }
                const double expectDb = 10.0 * std::log10 (gsum / xsum);
                const double gotDb = rmsDb (out, n / 2, n / 2) - rmsDb (in, n / 2, n / 2);
                errors.push_back (std::abs (gotDb - expectDb));
                if (std::abs (gotDb - expectDb) > worstStatic)
                {
                    worstStatic = std::abs (gotDb - expectDb);
                    where = "band " + String (k) + " at " + String (db) + " dBFS, depth " + String (depth) + ": "
                          + String (gotDb, 2) + " vs " + String (expectDb, 2) + " dB";
                }
            }
    std::sort (errors.begin(), errors.end());
    const auto median = (errors[20] + errors[21]) * 0.5;
    const auto p95 = errors[39]; // nearest rank, ceil (0.95 * 42)
    check (errors.size() == 42 && median < 0.1 && p95 < 0.2 && std::isfinite (errors.back()),
           "Classic vs independent Faust transcription, 42 static gains",
           "median " + String (median, 5) + ", p95 " + String (p95, 5) + ", max " + String (errors.back(), 5) + " dB");
    check (worstStatic < 0.3, "static curve through the plugin matches the model", "worst " + where);

    // C. No hidden noise-floor fade in the model: a -100 dBFS tone gets the full
    //    upward cap plus makeup (mid band: 36.285 + 9.052 dB).
    {
        resetAll (p);
        setP (p, pid::mode, (float) classic);
        setP (p, bandId (1, pid::solo), 1.0f);
        warmUp (p);
        const int n = (int) sr;
        const auto in = sine (n, sr, 470.0, std::pow (10.0f, -100.0f / 20.0f)); // not Decibels:: (-100 dB = 0 there)
        const auto out = run (p, in);
        const float g = rmsDb (out, n / 2, n / 2) - rmsDb (in, n / 2, n / 2);
        check (std::abs (g - 45.337f) < 0.3f, "quiet tone gets cap + makeup (no hidden floor)", String (g, 2) + " dB");
    }

    // D. Release in seconds: recovery after a level drop is the same at 44.1 / 96 kHz.
    {
        auto recoveryMs = [] (double rate)
        {
            OTTerProcessor q;
            q.prepareToPlay (rate, 512);
            setP (q, pid::mode, (float) classic);
            setP (q, bandId (1, pid::solo), 1.0f);
            warmUp (q);
            const int n = (int) rate;
            AudioBuffer<float> in (2, n);
            for (int i = 0; i < n; ++i)
            {
                const float a = i < n / 2 ? 0.3f : 0.003f;
                const float v = a * (float) std::sin (MathConstants<double>::twoPi * 470.0 * i / rate);
                in.setSample (0, i, v); in.setSample (1, i, v);
            }
            const auto out = run (q, in);
            // gain (out/in per 1 ms window) after the drop: find its dip (the crossover's
            // ring-out of the loud tone fills the first few ms), then the time until it is
            // within 1 dB of its new steady value.
            const int w = (int) (rate / 1000.0);
            auto gdbAt = [&] (int start) { return rmsDb (out, start, w) - rmsDb (in, start, w); };
            const float g1 = gdbAt (n - 4 * w);
            int tMin = n / 2;
            for (int t = n / 2; t < n / 2 + (int) (0.1 * rate); t += w / 4)
                if (gdbAt (t) < gdbAt (tMin)) tMin = t;
            for (int t = tMin; t < n - w; t += w / 4)
                if (gdbAt (t) >= g1 - 1.0f)
                    return 1000.0 * (t - n / 2) / rate;
            return -1.0;
        };
        const double a = recoveryMs (44100.0), b = recoveryMs (96000.0);
        check (a > 0 && std::abs (a - b) / a < 0.1, "release independent of sample rate",
               String (a, 1) + " ms @44.1k vs " + String (b, 1) + " ms @96k");
    }

    // E. State: a 1.0 project (no version, no engine) migrates to the legacy engine,
    //    a new state round-trips on the model.
    {
        OTTerProcessor q;
        auto old = q.apvts.copyState();
        for (int i = old.getNumChildren(); --i >= 0;)
            if (old.getChild (i).getProperty ("id").toString() == pid::engine)
                old.removeChild (i, nullptr);
        MemoryBlock mb;
        AudioProcessor::copyXmlToBinary (*old.createXml(), mb);
        q.setStateInformation (mb.getData(), (int) mb.getSize());
        const int migrated = (int) q.apvts.getRawParameterValue (pid::engine)->load();

        OTTerProcessor r;
        MemoryBlock mb2;
        r.getStateInformation (mb2);
        q.setStateInformation (mb2.getData(), (int) mb2.getSize());
        const int fresh = (int) q.apvts.getRawParameterValue (pid::engine)->load();
        check (migrated == legacyV1 && fresh == ottModel, "state migration (1.0 -> legacy engine, v2 -> model)",
               "1.0 state: " + String (migrated) + ", v2 state: " + String (fresh));
    }

    // F. Time knob speaks OTT: default 100 %, ends 0 % and 1000 %.
    {
        auto* t = p.apvts.getParameter (pid::time);
        const String mid = t->getText (t->getDefaultValue(), 10), lo = t->getText (0.0f, 10), hi = t->getText (1.0f, 10);
        check (mid == "100 %" && lo == "0 %" && hi == "1000 %", "Time text matches OTT", lo + " / " + mid + " / " + hi);
    }
}

static void meterChecks()
{
    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        OTTerProcessor p;
        setP (p, pid::mode, classic);
        setP (p, pid::engine, (float) engine);
        p.prepareToPlay (48000, 256);
        run (p, sine (24000, 48000, 470, 0.5f));
        const auto cut = p.meters.bandDown[1].exchange (0);
        const auto peak = p.meters.bandOut[1].exchange (-120);
        const auto detector = p.meters.bandDet[1].exchange (-120);
        check (cut > 10 && peak > -60 && detector > -15 && p.meters.bandDown[1].load() == 0,
               "Meters publish and release real peaks", String (cut, 2) + " dB reduction");
    }
}

static void firChecks()
{
    Fir fir;
    const auto input = noise (4567, 0.25f, 182);
    double error = 0.0;
    for (int taps : { 63, 128, 129, 1023, 4095 })
    {
        const auto coefficients = designLowpass (48000, 2567, taps);
        AudioBuffer<float> ir (1, taps);
        ir.copyFrom (0, 0, coefficients.data(), taps);
        fir.prepare (ir);
        for (int block : { 63, 480 })
        {
            fir.reset();
            for (int start = 0; start < input.getNumSamples(); start += block)
            {
                const int n = jmin (block, input.getNumSamples() - start);
                AudioBuffer<float> x (2, n), y (2, n);
                for (int c = 0; c < 2; ++c) x.copyFrom (c, 0, input, c, start, n);
                fir.process (x, y, n);
                for (int c = 0; c < 2; ++c)
                    for (int i = 0; i < n; ++i)
                    {
                        double expected = 0.0;
                        for (int k = 0; k < taps && k <= start + i; ++k)
                            expected += coefficients[(size_t) k] * (double) input.getSample (c, start + i - k);
                        const double err = std::abs (expected - y.getSample (c, i));
                        error = std::isfinite (err) ? std::max (error, err) : 1.0;
                    }
            }
        }
    }
    check (error < 2.0e-6, "partitioned stereo FIR vs direct convolution", String (error, 10));
}

static void guardChecks()
{
    Protection layer;
    layer.prepare (48000);
    layer.guard.setCurrentAndTargetValue (1);
    layer.floorDb.setCurrentAndTargetValue (-80);
    layer.rangeDb.setCurrentAndTargetValue (10);
    layer.capDb.setCurrentAndTargetValue (12);
    float previous = 0;
    bool continuous = true;
    for (int i = 0; i <= 1200; ++i)
    {
        const float lift = layer.lift (30, -81.0f + i * 0.01f);
        continuous = continuous && lift >= previous && lift - previous < 0.02f;
        previous = lift;
    }
    check (continuous && previous == 12 && layer.lift (30, -80) == 0 && layer.lift (30, -75) == 6,
           "Noise guard smooth transition and independent cap", "0 / 6 / 12 dB");

    auto gain = [] (bool guard, bool cap, float db)
    {
        OTTerProcessor p;
        setP (p, pid::mode, classic);
        setP (p, bandId (1, pid::solo), 1);
        setP (p, pid::guard, guard ? 1.0f : 0.0f);
        setP (p, pid::limitUp, cap ? 1.0f : 0.0f);
        setP (p, pid::maxUp, 6);
        p.prepareToPlay (48000, 256);
        const auto x = sine (48000, 48000, 470, std::pow (10.0f, db / 20));
        return rmsDb (run (p, x), 24000, 24000) - rmsDb (x, 24000, 24000);
    };
    const float baseline = gain (false, false, -100);
    const float guarded = gain (true, false, -100);
    const float capped = gain (false, true, -100);
    check (std::abs (baseline - 45.34f) < 0.3f && std::abs (guarded - 9.05f) < 0.3f
           && std::abs (capped - 15.05f) < 0.3f && gain (true, false, -50) == gain (false, false, -50),
           "Noise guard preserves quiet audio and leaves louder tone unchanged",
           String (baseline, 3) + " / " + String (guarded, 3) + " / " + String (capped, 3) + " dB");
}

static void punchChecks()
{
    const auto tone = sine (48000, 48000, 470, 0.5f);
    auto render = [&] (float amount)
    {
        OTTerProcessor p;
        setP (p, pid::mode, classic);
        setP (p, bandId (1, pid::solo), 1);
        setP (p, pid::punch, amount);
        p.prepareToPlay (48000, 256);
        return run (p, tone);
    };
    const auto base = render (0), half = render (50), full = render (100);
    const auto attack = [&] (const AudioBuffer<float>& x) { return rmsDb (x, 96, 240); };
    const float increase = attack (full) - attack (base);
    const float sustain = rmsDb (full, 24000, 24000) - rmsDb (base, 24000, 24000);
    check (increase > 0.5f && increase <= 6.01f && attack (half) > attack (base)
           && attack (half) < attack (full) && std::abs (sustain) < 0.02f,
           "punch attack and sustain", String (increase, 3) + " / " + String (sustain, 3) + " dB");
}

static void mixChecks()
{
    constexpr double rate = 48000.0;
    constexpr int block = 480;
    const auto input = noise (12000, 0.14f, 27);
    for (int mode : { (int) linearHQ, (int) linearLite, (int) classic })
    {
        OTTerProcessor p;
        setP (p, pid::mode, (float) mode);
        setP (p, pid::mix, 0.0f);
        setP (p, pid::inGain, 8.0f);
        setP (p, pid::outGain, 14.0f);
        setP (p, pid::clip, 1.0f);
        p.prepareToPlay (rate, block);
        const auto output = run (p, input, block);
        const int delay = p.getLatencySamples();
        bool exact = true;
        for (int ch = 0; ch < output.getNumChannels(); ++ch)
            for (int n = 0; n < output.getNumSamples(); ++n)
                exact = exact && output.getSample (ch, n) == (n < delay ? 0.0f : input.getSample (ch, n - delay));
        check (exact, "Mix 0% reproduces delayed original with active dynamics, gains and clip",
               String ("mode ") + String (mode) + ", delay " + String (delay));
    }

    const auto tone = sine (24000, rate, 88.3, 0.2f);
    auto classicOutput = [&] (float mix, bool matched)
    {
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, (float) classic);
        setP (p, pid::mix, mix);
        setP (p, pid::phasematch, matched ? 1.0f : 0.0f);
        p.prepareToPlay (rate, block);
        return run (p, tone, block);
    };
    const auto wet = classicOutput (100.0f, false);
    const auto matched = classicOutput (50.0f, true);
    const auto original = classicOutput (50.0f, false);
    const auto half = tone.getNumSamples() / 2;
    const float matchedNull = nullDb (wet, matched, 0);
    const float cancellation = rmsDb (original, half, half) - rmsDb (wet, half, half);
    check (matchedNull < -100.0f && cancellation < -12.0f,
           "Classic phase-matched Mix reconstructs the neutral wet level",
           String (matchedNull, 1) + " dB null, original dry blends to " + String (cancellation, 1) + " dB");

    OTTerProcessor ramp;
    neutral (ramp);
    setP (ramp, pid::mix, 0.0f);
    setP (ramp, pid::mode, (float) classic);
    setP (ramp, pid::outGain, -12.0f);
    ramp.prepareToPlay (rate, block);
    AudioBuffer<float> dc (2, 12000);
    for (int ch = 0; ch < dc.getNumChannels(); ++ch)
        for (int n = 0; n < dc.getNumSamples(); ++n)
            dc.setSample (ch, n, 0.2f);
    run (ramp, dc, block);
    setP (ramp, pid::mix, 100.0f);
    const auto output = run (ramp, dc, block);
    check (std::abs (output.getSample (0, 0) - 0.2f) < 0.001f
               && std::abs (output.getSample (0, 2000) - 0.2f * Decibels::decibelsToGain (-12.0f)) < 0.001f,
           "Mix automation ramps between endpoints", String (output.getSample (0, 0), 6));
}

static void autoGainChecks()
{
    constexpr double rate = 48000.0;
    OTTerProcessor p;
    neutral (p);
    setP (p, pid::mode, (float) linearLite);
    setP (p, pid::autoGain, 1.0f);
    auto setBandGain = [] (OTTerProcessor& proc, float db)
    {
        for (int band = 0; band < numBands; ++band)
            setP (proc, bandId (band, pid::gain), db);
    };
    auto compensation = [] (OTTerProcessor& proc) { return proc.meters.autoGainDb.load(); };
    const auto tone = sine (72000, rate, 380.0, 0.05f);
    setBandGain (p, 9.0f);
    p.prepareToPlay (rate, 512);
    run (p, tone);
    const float adapted = compensation (p);
    setP (p, pid::autofreeze, 1.0f);
    setBandGain (p, -3.0f);
    run (p, tone);
    const float frozen = compensation (p);
    check (std::abs (adapted + 9.0f) < 0.1f && std::abs (frozen - adapted) < 0.1f,
           "Auto Gain freeze holds adaptive compensation", String (frozen, 2) + " dB");

    setP (p, pid::autofreeze, 0.0f);
    setP (p, pid::automode, (float) autoLearn);
    run (p, tone);
    run (p, tone);
    const float trained = compensation (p);
    setP (p, pid::automode, (float) autoLearned);
    setBandGain (p, 12.0f);
    run (p, tone);
    const float held = compensation (p);

    MemoryBlock state;
    p.getStateInformation (state);
    OTTerProcessor restored;
    restored.setStateInformation (state.getData(), (int) state.getSize());
    restored.prepareToPlay (rate, 512);
    run (restored, tone);
    const float saved = compensation (restored);
    check (std::abs (trained - 3.0f) < 0.1f && std::abs (held - trained) < 0.1f
               && std::abs (saved - held) < 0.01f,
           "Learned Auto Gain is fixed and survives state recall", String (saved, 2) + " dB");
}

static void bypassAndDeltaChecks()
{
    constexpr double rate = 48000.0;
    constexpr int block = 480;
    const auto input = noise (12000, 0.18f, 29);
    for (int mode : { (int) linearHQ, (int) linearLite, (int) classic })
    for (bool host : { false, true })
    {
        OTTerProcessor p;
        setP (p, pid::mode, (float) mode);
        setP (p, pid::bypass, host ? 0.0f : 1.0f);
        setP (p, pid::delta, 1.0f);
        setP (p, pid::inGain, 7.0f);
        setP (p, pid::outGain, 12.0f);
        setP (p, pid::clip, 1.0f);
        p.prepareToPlay (rate, block);
        AudioBuffer<float> output (input);
        MidiBuffer midi;
        for (int start = 0; start < output.getNumSamples(); start += block)
        {
            const int n = jmin (block, output.getNumSamples() - start);
            AudioBuffer<float> view (output.getArrayOfWritePointers(), output.getNumChannels(), start, n);
            if (host) p.processBlockBypassed (view, midi);
            else      p.processBlock (view, midi);
        }
        const int delay = p.getLatencySamples();
        bool exact = true;
        for (int ch = 0; ch < output.getNumChannels(); ++ch)
            for (int n = 0; n < output.getNumSamples(); ++n)
                exact = exact && output.getSample (ch, n) == (n < delay ? 0.0f : input.getSample (ch, n - delay));
        check (exact, host ? "host bypass is exactly the delayed input" : "internal bypass is exactly the delayed input",
               String ("mode ") + String (mode) + ", delay " + String (delay));
    }

    const auto tone = sine (24000, rate, 88.3, 0.2f);
    auto classicOutput = [&] (float mix, bool delta, bool legacy, float outputGain)
    {
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, (float) classic);
        setP (p, pid::mix, mix);
        setP (p, pid::delta, delta ? 1.0f : 0.0f);
        setP (p, pid::legacydelta, legacy ? 1.0f : 0.0f);
        setP (p, pid::outGain, outputGain);
        p.prepareToPlay (rate, block);
        return run (p, tone, block);
    };

    const auto unchanged = classicOutput (50.0f, true, false, 0.0f);
    const auto legacy = classicOutput (100.0f, true, true, 0.0f);
    const auto zero = classicOutput (0.0f, true, false, -6.0f);
    const auto half = tone.getNumSamples() / 2;
    check (rmsDb (unchanged, half, half) < -100.0f && rmsDb (legacy, half, half) > -25.0f
               && rmsDb (zero, half, half) < -200.0f,
           "Corrected Delta removes crossover rotation and scales with Mix",
           String (rmsDb (unchanged, half, half), 1) + " dBFS neutral, "
               + String (rmsDb (legacy, half, half), 1) + " dBFS legacy");

    auto expected = classicOutput (100.0f, false, false, 0.0f);
    expected.applyGain (0.5f * (Decibels::decibelsToGain (-6.0f) - 1.0f));
    const auto delta = classicOutput (50.0f, true, false, -6.0f);
    const float error = nullDb (expected, delta, 0);
    check (error < -100.0f, "Delta retains the weighted processed change", String (error, 1) + " dBFS residual");

    OTTerProcessor migrated;
    auto old = migrated.apvts.copyState();
    old.setProperty ("stateVersion", 2, nullptr);
    MemoryBlock snapshot;
    AudioProcessor::copyXmlToBinary (*old.createXml(), snapshot);
    migrated.setStateInformation (snapshot.getData(), (int) snapshot.getSize());
    check (migrated.apvts.getRawParameterValue (pid::legacydelta)->load() > 0.5f,
           "pre-v3 projects retain their Delta reference", "legacy");

    OTTerProcessor ramp;
    neutral (ramp);
    setP (ramp, pid::mode, (float) classic);
    setP (ramp, pid::outGain, -12.0f);
    ramp.prepareToPlay (rate, block);
    AudioBuffer<float> dc (2, 12000);
    for (int ch = 0; ch < dc.getNumChannels(); ++ch)
        for (int n = 0; n < dc.getNumSamples(); ++n)
            dc.setSample (ch, n, 0.2f);
    const auto active = run (ramp, dc, block);
    setP (ramp, pid::bypass, 1.0f);
    const auto entering = run (ramp, dc, block);
    setP (ramp, pid::bypass, 0.0f);
    const auto leaving = run (ramp, dc, block);
    const float wet = active.getSample (0, active.getNumSamples() - 1);
    check (std::abs (entering.getSample (0, 0) - wet) < 0.001f
               && entering.getSample (0, 2000) == 0.2f
               && std::abs (leaving.getSample (0, 0) - 0.2f) < 0.001f
               && std::abs (leaving.getSample (0, 2000) - wet) < 0.001f,
           "internal bypass transitions smoothly in both directions", "20 ms ramp");
}

static void persistenceChecks()
{
    OTTerProcessor p;
    const std::pair<const char*, float> settings[] {
        { pid::guard, 1.0f }, { pid::limitUp, 1.0f }, { pid::maxUp, 7.0f },
        { pid::noiseFloor, -66.0f }, { pid::noiseRange, 21.0f },
        { pid::punch, 38.0f }, { pid::onset, 12.0f }, { pid::recovery, 49.0f },
        { pid::mix, 43.0f }, { pid::phasematch, 1.0f }, { pid::autoGain, 1.0f },
        { pid::automode, (float) autoLearned }, { pid::autofreeze, 1.0f },
        { pid::bypass, 1.0f }
    };

    ValueTree oldState (p.apvts.state.getType());
    oldState.setProperty ("stateVersion", 2, nullptr);
    oldState.appendChild (ValueTree ("PARAM", { { "id", pid::depth }, { "value", 37.0f } }), nullptr);
    MemoryBlock version2;
    AudioProcessor::copyXmlToBinary (*oldState.createXml(), version2);

    for (const auto& entry : settings) setP (p, entry.first, entry.second);
    MemoryBlock latest;
    p.getStateInformation (latest);
    p.setStateInformation (version2.getData(), (int) version2.getSize());

    auto value = [&] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
    bool defaults = std::abs (value (pid::depth) - 37.0f) < 0.001f
                    && value (pid::legacydelta) == 1.0f;
    for (const auto& entry : settings)
    {
        const auto* param = p.apvts.getParameter (entry.first);
        defaults &= std::abs (value (entry.first) - param->convertFrom0to1 (param->getDefaultValue())) < 0.001f;
    }
    check (defaults, "old state resets omitted controls on a reused instance", "v2 to v3");

    p.setStateInformation (latest.getData(), (int) latest.getSize());
    bool recalled = value (pid::legacydelta) == 0.0f;
    for (const auto& entry : settings)
        recalled &= std::abs (value (entry.first) - entry.second) < 0.001f;
    check (recalled, "protection and signal controls survive project recall", "v3 round trip");

    constexpr double rate = 48000.0;
    const auto tone = sine (72000, rate, 380.0, 0.05f);
    auto neutralGain = [&] (float db)
    {
        neutral (p);
        for (int band = 0; band < numBands; ++band)
            setP (p, bandId (band, pid::gain), db);
        setP (p, pid::autoGain, 1.0f);
        setP (p, pid::bypass, 0.0f);
    };

    resetAll (p);
    neutralGain (-3.0f);
    setP (p, pid::automode, (float) autoLearn);
    p.prepareToPlay (rate, 512);
    run (p, tone);
    const float learnedBefore = p.meters.autoGainDb.load();

    setP (p, pid::automode, (float) autoAdaptive);
    neutralGain (9.0f);
    run (p, tone);
    run (p, tone);
    setP (p, pid::autofreeze, 1.0f);
    const float frozenBefore = p.meters.autoGainDb.load();

    p.setOtterMode (true);
    neutralGain (12.0f);
    setP (p, pid::automode, (float) autoLearn);
    run (p, tone);
    const float temporary = p.meters.autoGainDb.load();
    p.setOtterMode (false);
    run (p, tone);
    const float frozenAfter = p.meters.autoGainDb.load();
    const bool recalledFreeze = value (pid::autofreeze) == 1.0f && value (pid::automode) == (float) autoAdaptive;

    setP (p, pid::automode, (float) autoLearned);
    run (p, tone);
    const float learnedAfter = p.meters.autoGainDb.load();
    check (recalledFreeze && std::abs (frozenBefore + 9.0f) < 0.1f
               && std::abs (learnedBefore - 3.0f) < 0.1f && temporary < -10.0f
               && std::abs (frozenAfter - frozenBefore) < 0.1f
               && std::abs (learnedAfter - learnedBefore) < 0.1f,
           "Certified Otter Mode restores frozen and learned Auto Gain",
           String (frozenAfter, 2) + " dB frozen, " + String (learnedAfter, 2) + " dB learned");
}

static void thresholdChecks()
{
    using otter::ui::fitThresholds;
    const auto normal = fitThresholds (-35.0f, 20.0f);
    const auto upper = fitThresholds (20.0f, 20.0f);
    const auto lower = fitThresholds (-100.0f, 20.0f);
    const auto widest = fitThresholds (-30.0f, 100.0f);
    check (normal.first == -45.0f && normal.second == -25.0f, "threshold gap preserves centre", "20 dB gap");
    check (upper.first == -20.0f && upper.second == 0.0f && lower.first == -80.0f && lower.second == -60.0f,
           "threshold gap respects both ranges", "centre clamped");
    check (widest.first == -80.0f && widest.second == 0.0f, "threshold gap clamps to range", "80 dB maximum");
}

static void stereoLinkChecks()
{
    constexpr double rate = 48000.0;
    constexpr int n = 72000;
    auto in = sine (n, rate, 1000.0, 0.24f);
    in.applyGain (1, 0, n, 0.0125f);
    auto balance = [] (const AudioBuffer<float>& signal)
    {
        const int half = signal.getNumSamples() / 2;
        auto level = [&] (int ch)
        {
            double energy = 0.0;
            for (int i = half; i < signal.getNumSamples(); ++i)
            {
                const double sample = signal.getSample (ch, i);
                energy += sample * sample;
            }
            return 10.0 * std::log10 (energy / half);
        };
        return level (0) - level (1);
    };

    const double inputBalance = balance (in);
    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        auto render = [&] (float link, bool ms)
        {
            OTTerProcessor p;
            setP (p, pid::mode, (float) classic);
            setP (p, pid::engine, (float) engine);
            setP (p, pid::stereolink, link);
            setP (p, pid::ms, ms ? 1.0f : 0.0f);
            p.prepareToPlay (rate, 3072);
            return run (p, in, 3072);
        };
        const auto independent = balance (render (0.0f, false));
        const auto partial = balance (render (50.0f, false));
        const auto shared = balance (render (100.0f, false));
        check (std::abs (shared - inputBalance) < 0.01 && std::abs (independent - shared) > 3.0
                   && partial > independent && partial < shared,
               "Stereo Link changes detector coupling and preserves full-link balance",
               String (independent, 2) + " / " + String (partial, 2) + " / " + String (shared, 2) + " dB L/R");
        const auto msIndependent = render (0.0f, true), msLinkedControl = render (100.0f, true);
        float difference = 0.0f;
        for (int ch = 0; ch < msIndependent.getNumChannels(); ++ch)
            for (int i = 0; i < n; ++i)
                difference = jmax (difference, std::abs (msIndependent.getSample (ch, i) - msLinkedControl.getSample (ch, i)));
        check (difference == 0.0f, "Mid/Side processing stays independent of Stereo Link", String (engine));
    }
}

static void bandControlsChecks()
{
    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        OTTerProcessor bypassed, reference;
        for (auto* p : { &bypassed, &reference })
        {
            setP (*p, pid::engine, (float) engine);
            setP (*p, pid::mode, (float) classic);
            p->prepareToPlay (48000.0, 512);
        }
        for (int b = 0; b < numBands; ++b)
            setP (bypassed, bandId (b, pid::dynBypass), 1.0f);
        neutral (reference);
        if (engine == legacyV1) setP (reference, pid::depth, 100.0f);
        auto input = sine (48000, 48000.0, 440.0, 0.1f);
        run (bypassed, input); run (reference, input);
        auto a = run (bypassed, input), b = run (reference, input);
        float error = 0.0f;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < input.getNumSamples(); ++i)
                error = jmax (error, std::abs (a.getSample (ch, i) - b.getSample (ch, i)));
        check (error < 1.0e-5f, "band dynamics bypass reaches neutral", String (error, 8));
        for (int band = 0; band < numBands; ++band) setP (bypassed, bandId (band, pid::mute), 1.0f);
        auto muted = run (bypassed, input);
        check (muted.getMagnitude (0, 24000, 24000) < 1.0e-7f, "band mute settles to silence", String (engine));
    }
}

static void bandBranchesChecks()
{
    constexpr double rate = 48000.0;
    auto render = [=] (int engine, bool upward, bool bypassParameter)
    {
        OTTerProcessor p;
        setP (p, pid::engine, (float) engine);
        setP (p, pid::mode, (float) classic);
        setP (p, bandId (1, pid::solo), 1.0f);
        if (bypassParameter)
            setP (p, bandId (1, upward ? pid::upBypass : pid::downBypass), 1.0f);
        else
            setP (p, upward ? pid::upward : pid::downward, 0.0f);
        p.prepareToPlay (rate, 256);
        const auto tone = sine (72000, rate, 470.0, upward ? 0.0001f : 0.4f);
        return run (p, tone, 256);
    };
    for (int engine : { (int) ottModel, (int) legacyV1 })
        for (bool upward : { false, true })
        {
            const auto bypassed = render (engine, upward, true);
            const auto globalOff = render (engine, upward, false);
            float worst = 0.0f;
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 36000; i < 72000; ++i)
                    worst = jmax (worst, std::abs (bypassed.getSample (ch, i) - globalOff.getSample (ch, i)));
            check (worst < 1.0e-6f, upward ? "band upward bypass matches branch off" : "band downward bypass matches branch off",
                   String (engine) + ": " + String (worst, 8));
        }

    auto soloOutput = [=] (int soloBand, int muteBand)
    {
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, (float) classic);
        if (soloBand >= 0) setP (p, bandId (soloBand, pid::solo), 1.0f);
        if (muteBand >= 0) setP (p, bandId (muteBand, pid::mute), 1.0f);
        p.prepareToPlay (rate, 256);
        return run (p, noise (24000, 0.08f, 701), 256);
    };
    const auto solo = soloOutput (1, -1);
    const auto otherMuted = soloOutput (1, 0);
    const auto soloMuted = soloOutput (1, 1);
    float difference = 0.0f;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 12000; i < 24000; ++i)
            difference = jmax (difference, std::abs (solo.getSample (ch, i) - otherMuted.getSample (ch, i)));
    check (difference < 1.0e-7f && solo.getMagnitude (0, 12000, 12000) > 0.001f
           && soloMuted.getMagnitude (0, 12000, 12000) < 1.0e-7f,
           "solo and mute combine per band", String (difference, 9));
}

static void parameterOrderChecks()
{
    OTTerProcessor p;
    StringArray ids { "depth", "time", "upward", "downward", "in", "out", "mode", "xlow", "xhigh",
                      "ms", "autogain", "clip", "delta", "engine" };
    for (const auto* band : { "low", "mid", "high" })
        for (const auto* suffix : { "thrdown", "thrup", "downamt", "upamt", "att", "rel", "gain", "solo" })
            ids.add (String (band) + "_" + suffix);
    bool ordered = true;
    for (int i = 0; i < ids.size(); ++i)
        ordered = ordered && p.apvts.getParameter (ids[i]) != nullptr
                          && p.apvts.getParameter (ids[i])->getParameterIndex() == i;
    check (ordered, "v2 parameter IDs and indices preserved", String (ids.size()) + " original controls");

    ids.addArray ({ "guard", "limitUp", "maxUp", "noiseFloor", "noiseRange", "punch",
                    "onset", "recovery", "mix", "phasematch", "autofreeze", "automode",
                    "bypass", "legacydelta", "stereolink" });
    for (const auto* band : { "low", "mid", "high" })
        for (const auto* suffix : { "banddepth", "dynbypass", "upbypass", "downbypass", "mute" })
            ids.add (String (band) + "_" + suffix);
    ids.add ("clipRate");
    const int priorParameterCount = ids.size();
    ids.add ("subamount");
    ids.add ("subfrequency");
    ids.addArray ({ "adaptiveRelease", "low_detector", "mid_detector", "high_detector" });
    for (const auto* band : { "low", "mid", "high" })
        for (const auto* suffix : { "upknee", "downknee", "maxreduction" })
            ids.add (String (band) + "_" + suffix);
    ids.addArray ({ "midtrim", "sidetrim" });
    for (int i = 0; i < ids.size(); ++i)
    {
        const auto* param = p.apvts.getParameter (ids[i]);
        ordered = ordered && param != nullptr && param->getParameterIndex() == i;
    }
    check (ordered && priorParameterCount == 69, "P2 controls follow the existing parameter IDs",
           String (priorParameterCount) + " original controls");
    ids.addArray ({ "externalSidechain", "outputLimitMode", "outputLimitCeiling", "firSlope", "cleanSplit",
                    "dynamicsLookahead", "clipCurve", "adaptiveGuard", "staticFit137", "instances", "firHighGuard" });
    for (int i = 0; i < ids.size(); ++i)
    {
        const auto* param = p.apvts.getParameter (ids[i]);
        ordered = ordered && param != nullptr && param->getParameterIndex() == i;
    }
    check (ordered, "v1.1.1 order preserved and FIR High Guard appended", String (ids.size()) + " controls");
}

static bool bitwiseEqual (const AudioBuffer<float>& a, const AudioBuffer<float>& b, int start = 0)
{
    if (a.getNumChannels() != b.getNumChannels() || a.getNumSamples() != b.getNumSamples())
        return false;
    for (int c = 0; c < a.getNumChannels(); ++c)
        if (std::memcmp (a.getReadPointer (c, start), b.getReadPointer (c, start),
                         (size_t) (a.getNumSamples() - start) * sizeof (float)) != 0)
            return false;
    return true;
}

static void subProtectChecks()
{
    constexpr double rate = 48000.0;
    constexpr int block = 137;
    constexpr int length = 12000;

    {
        OTTerProcessor p;
        const auto value = [&p] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
        const bool initialDefaults = value (pid::subAmount) == 0.0f
                                  && std::abs (value (pid::subFrequency) - 55.0f) < 0.01f;
        setP (p, pid::subAmount, 68.0f);
        setP (p, pid::subFrequency, 82.0f);
        MemoryBlock saved;
        p.getStateInformation (saved);

        auto priorState = p.apvts.copyState();
        priorState.setProperty ("stateVersion", 3, nullptr);
        for (const auto* id : { pid::subAmount, pid::subFrequency })
            priorState.removeChild (priorState.getChildWithProperty ("id", id), nullptr);
        MemoryBlock prior;
        AudioProcessor::copyXmlToBinary (*priorState.createXml(), prior);
        p.setStateInformation (prior.getData(), (int) prior.getSize());
        const bool oldDefaults = value (pid::subAmount) == 0.0f
                              && std::abs (value (pid::subFrequency) - 55.0f) < 0.01f;
        p.setStateInformation (saved.getData(), (int) saved.getSize());
        const bool recalled = std::abs (value (pid::subAmount) - 68.0f) < 0.01f
                           && std::abs (value (pid::subFrequency) - 82.0f) < 0.01f;
        check (initialDefaults && oldDefaults && recalled, "Sub Protect project recall",
               "default off, v3 omission resets values, enabled values persist");
    }

    const auto stereoNoise = noise (length, 0.07f, 5509);
    for (int mode : { (int) classic, (int) linearLite, (int) linearHQ })
    {
        bool disabledExact = true;
        bool neutralExact = true;
        bool activeChangesSample = true;
        bool linkedStereo = true;
        bool finiteRamp = true;
        float maxImageError = 0.0f, maxOffImageError = 0.0f;
        for (int engine : { (int) ottModel, (int) legacyV1 })
        {
            auto configure = [mode, engine] (OTTerProcessor& p, float amount, float frequency)
            {
                setP (p, pid::mode, (float) mode);
                setP (p, pid::engine, (float) engine);
                setP (p, pid::xlow, 150.0f);
                setP (p, pid::subAmount, amount);
                setP (p, pid::subFrequency, frequency);
            };
            {
                OTTerProcessor atMin, atMax;
                configure (atMin, 0.0f, 20.0f);
                configure (atMax, 0.0f, 100.0f);
                atMin.prepareToPlay (rate, block);
                atMax.prepareToPlay (rate, block);
                disabledExact &= bitwiseEqual (run (atMin, stereoNoise, block), run (atMax, stereoNoise, block));
            }
            {
                OTTerProcessor off, on;
                configure (off, 0.0f, 55.0f);
                configure (on, 100.0f, 55.0f);
                for (auto* p : { &off, &on })
                {
                    neutral (*p);
                    if (engine == legacyV1)
                        setP (*p, pid::depth, 100.0f); // Legacy Depth blends dry and wet.
                    setP (*p, bandId (0, pid::gain), -7.0f);
                    p->prepareToPlay (rate, block);
                }
                neutralExact &= bitwiseEqual (run (off, stereoNoise, block), run (on, stereoNoise, block));
            }
            {
                OTTerProcessor off, on;
                configure (off, 0.0f, 55.0f);
                configure (on, 100.0f, 55.0f);
                for (auto* p : { &off, &on })
                {
                    setP (*p, pid::stereolink, 100.0f);
                    p->prepareToPlay (rate, block);
                }
                auto input = sine (length, rate, 36.0, 0.11f);
                input.applyGain (1, 0, length, -0.5f);
                auto protectedOut = run (on, input, block);
                const auto unprotectedOut = run (off, input, block);
                float effect = 0.0f;
                float imageError = 0.0f, offImageError = 0.0f;
                for (int i = length / 2; i < length; ++i)
                {
                    const float left = protectedOut.getSample (0, i);
                    effect = jmax (effect, std::abs (left - unprotectedOut.getSample (0, i)));
                    imageError = jmax (imageError, std::abs (left * 0.5f + protectedOut.getSample (1, i)));
                    offImageError = jmax (offImageError, std::abs (unprotectedOut.getSample (0, i) * 0.5f
                                                                   + unprotectedOut.getSample (1, i)));
                }
                activeChangesSample &= effect > 0.001f;
                maxImageError = jmax (maxImageError, imageError);
                maxOffImageError = jmax (maxOffImageError, offImageError);
                // The stereo-packed FIR has a small preexisting floating-point residual.
                linkedStereo &= imageError < 2.0e-5f && imageError <= offImageError + 2.0e-6f;

                // Sweep both directions at buffer boundaries with a running filter.
                AudioBuffer<float> buffer (stereoNoise);
                MidiBuffer midi;
                for (int offset = 0; offset < length; offset += block)
                {
                    const float sweep = (float) (offset % (block * 20)) / (float) (block * 20);
                    setP (on, pid::subFrequency, 20.0f + 80.0f * sweep);
                    setP (on, pid::subAmount, 100.0f * (1.0f - sweep));
                    const int count = jmin (block, length - offset);
                    AudioBuffer<float> view (buffer.getArrayOfWritePointers(), 2, offset, count);
                    on.processBlock (view, midi);
                    for (int ch = 0; ch < 2; ++ch)
                        for (int i = 0; i < count; ++i)
                            finiteRamp &= std::isfinite (view.getSample (ch, i));
                }
            }
        }
        check (disabledExact && neutralExact && activeChangesSample, "Sub Protect preserves disabled and neutral paths",
               "mode " + String (mode) + ", both engines, active dynamics changes the sub");
        check (linkedStereo && finiteRamp, "Sub Protect preserves linked stereo with automated controls",
               "mode " + String (mode) + ", max residual " + String (maxImageError, 9)
                       + " vs unprotected " + String (maxOffImageError, 9));

        bool aligned = true;
        for (int route = 0; route < 3; ++route)
        {
            OTTerProcessor p;
            setP (p, pid::mode, (float) mode);
            setP (p, pid::subAmount, 100.0f);
            if (route == 0) setP (p, pid::mix, 0.0f);
            if (route == 1) setP (p, pid::bypass, 1.0f);
            if (route == 2) setP (p, pid::clipRate, 2.0f);  // Host bypass also aligns with 4x delay.
            p.prepareToPlay (rate, block);
            const int expectedDelay = (mode == classic ? 0 : (tapsForMode (mode, rate) - 1) / 2)
                                    + (route == 2 ? Clipper::latency : 0);
            aligned &= p.getLatencySamples() == expectedDelay;
            AudioBuffer<float> output (stereoNoise);
            MidiBuffer midi;
            for (int offset = 0; offset < length; offset += block)
            {
                AudioBuffer<float> view (output.getArrayOfWritePointers(), 2, offset, jmin (block, length - offset));
                if (route == 2) p.processBlockBypassed (view, midi);
                else p.processBlock (view, midi);
            }
            for (int ch = 0; ch < 2; ++ch)
                for (int i = expectedDelay; i < length; ++i)
                    aligned &= output.getSample (ch, i) == stereoNoise.getSample (ch, i - expectedDelay);
        }
        check (aligned, "Sub Protect preserves alignment of Original Dry and both bypass paths",
               "mode " + String (mode) + " including host bypass with clip oversampling");
    }
}

static void modelDetectionChecks()
{
    using Detection = ottmodel::ModelDetection;

    auto decay = [] (double rate, double eventSeconds, float adaptive)
    {
        ottmodel::Band band;
        band.prepareDetection (rate);
        ottmodel::Band::Settings settings;
        settings.ca = ottmodel::coef (0.0062, rate);
        settings.cr = ottmodel::coef (0.0309, rate);
        settings.adaptiveAmount = adaptive;
        auto feed = [&] (float sample)
        {
            float left = sample, right = sample, detector = 0.0f, peak = 0.0f;
            band.process (0, &left, &right, 1, settings, detector, peak);
        };
        for (int i = 0; i < (int) (rate * eventSeconds); ++i) feed (0.16f);
        const float target = band.linkedEnv * 0.01f;
        int samples = 0;
        while (band.linkedEnv > target && samples < (int) rate)
        {
            feed (0.0f);
            ++samples;
        }
        return 1000.0 * samples / rate;
    };

    double priorShort = 0.0, priorLong = 0.0;
    for (double rate : { 48000.0, 96000.0 })
    {
        const double fixed = decay (rate, 0.70, 0.0f);
        const double shortEvent = decay (rate, 0.015, 1.0f);
        const double longEvent = decay (rate, 0.70, 1.0f);
        check (shortEvent > 0.0 && shortEvent < 0.75 * fixed && longEvent > 1.75 * fixed
                   && (priorShort == 0.0 || (std::abs (priorShort - shortEvent) < 0.1
                                              && std::abs (priorLong - longEvent) < 0.1)),
               "adaptive release reaches -20 dB sooner after a burst and later after sustained power",
               String (rate, 0) + " Hz, fixed " + String (fixed, 2) + " ms, 15 ms event "
                   + String (shortEvent, 2) + " ms, 700 ms event " + String (longEvent, 2) + " ms");
        priorShort = shortEvent;
        priorLong = longEvent;
    }

    auto lowRipple = [] (float adaptive)
    {
        constexpr double rate = 48000.0;
        ottmodel::Band band;
        band.prepareDetection (rate);
        ottmodel::Band::Settings settings;
        settings.ca = ottmodel::coef (0.0062, rate);
        settings.cr = ottmodel::coef (0.0309, rate);
        settings.adaptiveAmount = adaptive;
        float lowGain = 100.0f, highGain = -100.0f;
        for (int i = 0; i < 48000; ++i)
        {
            const float input = 0.16f * (float) std::sin (i * MathConstants<double>::twoPi * 35.0 / rate);
            float left = input, right = input, detector = 0.0f, peak = 0.0f;
            band.process (0, &left, &right, 1, settings, detector, peak);
            if (i > 36000 && std::abs (input) > 0.04f)
            {
                const float gain = Decibels::gainToDecibels (std::abs (left / input));
                lowGain = std::min (lowGain, gain);
                highGain = std::max (highGain, gain);
            }
        }
        return highGain - lowGain;
    };
    const float fixedRipple = lowRipple (0.0f), adaptiveRipple = lowRipple (1.0f);
    check (fixedRipple > 0.0f && adaptiveRipple < fixedRipple * 0.75f,
           "adaptive release reduces steady 35 Hz gain ripple", String (fixedRipple, 3) + " / "
               + String (adaptiveRipple, 3) + " dB peak to peak (fixed / adaptive)");

    constexpr double rate = 48000.0;
    constexpr int length = 24000;
    const auto input = sine (length, rate, 470.0, 0.14f);
    auto render = [&] (int detector, int settingBand, int engine, float adaptive)
    {
        OTTerProcessor p;
        setP (p, pid::mode, (float) classic);
        setP (p, pid::engine, (float) engine);
        setP (p, bandId (1, pid::solo), 1.0f);
        setP (p, bandId (settingBand, pid::detector), (float) detector);
        setP (p, pid::adaptiveRelease, adaptive);
        p.prepareToPlay (rate, 173);
        return run (p, input, 173);
    };
    const auto modelAudio = render (Detection::model, 1, ottModel, 0.0f);
    const auto peakAudio = render (Detection::peak, 1, ottModel, 0.0f);
    const auto rmsAudio = render (Detection::rms, 1, ottModel, 0.0f);
    const auto hybridAudio = render (Detection::hybrid, 1, ottModel, 0.0f);
    const auto level = [length] (const AudioBuffer<float>& audio) { return rmsDb (audio, length / 2, length / 2); };
    check (level (peakAudio) + 0.05f < level (hybridAudio) && level (hybridAudio) + 0.05f < level (rmsAudio),
           "Peak, Hybrid and RMS produce ordered gains on a steady MID sine",
           "Model " + String (level (modelAudio), 3) + ", Peak " + String (level (peakAudio), 3)
               + ", RMS " + String (level (rmsAudio), 3) + ", Hybrid " + String (level (hybridAudio), 3) + " dBFS");
    check (bitwiseEqual (modelAudio, render (Detection::peak, 0, ottModel, 0.0f))
               && bitwiseEqual (render (Detection::model, 1, legacyV1, 0.0f),
                                render (Detection::hybrid, 1, legacyV1, 100.0f)),
           "detector selection stays per band and the Legacy engine ignores Detection",
           "MID solo, non-soloed detector changes do not affect MID");

    OTTerProcessor p;
    auto oldState = p.apvts.copyState();
    oldState.removeChild (oldState.getChildWithProperty ("id", pid::adaptiveRelease), nullptr);
    for (int b = 0; b < numBands; ++b)
        oldState.removeChild (oldState.getChildWithProperty ("id", bandId (b, pid::detector)), nullptr);
    MemoryBlock prior, saved;
    AudioProcessor::copyXmlToBinary (*oldState.createXml(), prior);
    setP (p, pid::adaptiveRelease, 49.0f);
    const auto midDetector = bandId (1, pid::detector);
    setP (p, midDetector, (float) Detection::hybrid);
    p.getStateInformation (saved);
    p.setStateInformation (prior.getData(), (int) prior.getSize());
    const bool oldDefaults = p.apvts.getRawParameterValue (pid::adaptiveRelease)->load() == 0.0f
                          && p.apvts.getRawParameterValue (midDetector)->load() == (float) Detection::model;
    p.setStateInformation (saved.getData(), (int) saved.getSize());
    check (oldDefaults && std::abs (p.apvts.getRawParameterValue (pid::adaptiveRelease)->load() - 49.0f) < 0.01f
               && p.apvts.getRawParameterValue (midDetector)->load() == (float) Detection::hybrid,
           "Detection automation recalls saved values and defaults omitted parameters", "Model and 0% in older state");
}

static void advancedDynamicsChecks()
{
    const KneeShape knee { 12.0f, 1.0f };
    const auto hinge = [](float x) { return std::max (0.0f, x); };
    auto shape = [&](float x, float gap) { return knee.apply (x, hinge (x), gap); };
    constexpr float step = 0.01f;
    const bool joined = shape (-6.0f, 20.0f) == 0.0f
                     && shape (6.0f, 20.0f) == 6.0f
                     && std::abs (shape (-6.0f + step, 20.0f)) < 0.0001f
                     && std::abs (shape (6.0f - step, 20.0f) - (6.0f - step)) < 0.0001f;
    const bool gap = shape (-2.0f, 4.0f) == 0.0f
                  && shape (2.0f, 4.0f) == 2.0f
                  && shape (-1.0f, 0.0f) == 0.0f
                  && std::abs (shape (0.0f, 4.0f) - 0.5f) < 1.0e-6f;
    check (joined && gap, "custom knees join their edges and fit Threshold Gap", "both slopes and zero-gap hard knee");

    constexpr double rate = 48000.0;
    constexpr int block = 137;
    constexpr int length = 24000;
    const auto input = sine (length, rate, 480.0, 0.26f);
    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        auto render = [&](float limit, float kneeWidth, float sampleGain, bool downward)
        {
            OTTerProcessor p;
            setP (p, pid::mode, (float) classic);
            setP (p, pid::engine, (float) engine);
            setP (p, bandId (1, pid::solo), 1.0f);
            setP (p, pid::upward, downward ? 0.0f : 100.0f);
            setP (p, pid::downward, downward ? 100.0f : 0.0f);
            setP (p, bandId (1, pid::thrUp), -37.5f);
            setP (p, bandId (1, pid::thrDown), -25.5f);
            setP (p, bandId (1, downward ? pid::downKnee : pid::upKnee), kneeWidth);
            setP (p, bandId (1, pid::maxReduction), limit);
            p.prepareToPlay (rate, block);
            auto tone = AudioBuffer<float> (input);
            tone.applyGain (sampleGain);
            run (p, tone, block);
            p.meters.bandDown[1].store (0.0f);
            p.meters.bandUp[1].store (0.0f);
            run (p, tone, block);
            return downward ? p.meters.bandDown[1].load() : p.meters.bandUp[1].load();
        };
        const float native = render (0.0f, 0.0f, 1.0f, true);
        const float capped = render (5.0f, 0.0f, 1.0f, true);
        check (native > 9.0f && std::abs (capped - 5.0f) < 0.1f,
               "per-band maximum downward reduction caps the branch", String (capped, 2) + " dB");
        const float upNative = render (0.0f, 0.0f, 0.075f, false);
        const float upSoft = render (0.0f, 12.0f, 0.075f, false);
        const float downNative = render (0.0f, 0.0f, 0.23f, true);
        const float downSoft = render (0.0f, 12.0f, 0.23f, true);
        check (std::abs (upNative - upSoft) > 0.1f && std::abs (downNative - downSoft) > 0.1f,
               "the upward and downward knees reach both dynamics engines",
               "engine " + String (engine) + ", independent branch probes");
    }

    {
        OTTerProcessor p;
        const String up = bandId (2, pid::upKnee), down = bandId (2, pid::downKnee);
        const String limit = bandId (2, pid::maxReduction);
        auto load = [&](const String& id) { return p.apvts.getRawParameterValue (id)->load(); };
        const auto is = [&](const String& id, float value) { return std::abs (load (id) - value) < 0.01f; };
        auto oldTree = p.apvts.copyState();
        for (const auto& id : { up, down, limit, String (pid::midTrim), String (pid::sideTrim) })
            oldTree.removeChild (oldTree.getChildWithProperty ("id", id), nullptr);
        MemoryBlock oldState;
        AudioProcessor::copyXmlToBinary (*oldTree.createXml(), oldState);
        setP (p, up, 9.0f);
        setP (p, down, 13.0f);
        setP (p, limit, 21.0f);
        setP (p, pid::midTrim, 2.0f);
        setP (p, pid::sideTrim, -4.0f);
        MemoryBlock newState;
        p.getStateInformation (newState);
        p.setStateInformation (oldState.getData(), (int) oldState.getSize());
        const bool restoredDefaults = is (up, 0) && is (down, 0) && is (limit, 0)
                                   && is (pid::midTrim, 0) && is (pid::sideTrim, 0);
        p.setStateInformation (newState.getData(), (int) newState.getSize());
        const bool saved = is (up, 9) && is (down, 13) && is (limit, 21)
                        && is (pid::midTrim, 2) && is (pid::sideTrim, -4);
        check (restoredDefaults && saved, "advanced dynamics and M/S trims survive project recall",
               "older projects keep the native defaults");
    }

    for (int mode : { (int) classic, (int) linearLite, (int) linearHQ })
    {
        auto render = [&](const AudioBuffer<float>& signal, bool ms, float midDb, float sideDb)
        {
            OTTerProcessor p;
            if (signal.getNumChannels() == 1)
            {
                auto layout = p.getBusesLayout();
                layout.getChannelSet (true, 0) = AudioChannelSet::mono();
                layout.getChannelSet (false, 0) = AudioChannelSet::mono();
                if (! p.setBusesLayout (layout))
                    check (false, "mono layout for M/S trim regression", "layout rejected");
            }
            neutral (p);
            setP (p, pid::mode, (float) mode);
            setP (p, pid::ms, ms ? 1.0f : 0.0f);
            setP (p, pid::midTrim, midDb);
            setP (p, pid::sideTrim, sideDb);
            p.prepareToPlay (rate, block);
            return run (p, signal, block);
        };
        auto side = AudioBuffer<float> (input);
        side.applyGain (1, 0, length, -1.0f);
        AudioBuffer<float> mono (1, length);
        mono.copyFrom (0, 0, input, 0, 0, length);
        const auto midUnity = render (input, true, 0, 0);
        const auto sideUnity = render (side, true, 0, 0);
        const auto midTrimmed = render (input, true, 6, -6);
        const auto sideTrimmed = render (side, true, 6, -6);
        const float midError = std::abs (rmsDb (midTrimmed, length / 2, length / 2)
                                       - rmsDb (midUnity, length / 2, length / 2) - 6.0f);
        const float sideError = std::abs (rmsDb (sideTrimmed, length / 2, length / 2)
                                        - rmsDb (sideUnity, length / 2, length / 2) + 6.0f);
        float crosstalk = 0.0f;
        for (int i = length / 2; i < length; ++i)
        {
            crosstalk = jmax (crosstalk, std::abs (midTrimmed.getSample (0, i) - midTrimmed.getSample (1, i)));
            crosstalk = jmax (crosstalk, std::abs (sideTrimmed.getSample (0, i) + sideTrimmed.getSample (1, i)));
        }
        const bool inactive = bitwiseEqual (render (input, false, 6, -6), render (input, false, 0, 0))
                           && bitwiseEqual (render (mono, true, 6, -6), render (mono, false, 0, 0));
        bool reconstructed = bitwiseEqual (midUnity, render (input, false, 0, 0))
                          && bitwiseEqual (sideUnity, render (side, false, 0, 0));
        // Different zero signs in the decode are harmless. Confirm a numeric
        // null when all samples do not match at the bit level.
        if (! reconstructed)
        {
            const auto dryMid = render (input, false, 0, 0);
            const auto drySide = render (side, false, 0, 0);
            reconstructed = nullDb (dryMid, midUnity, 0) < -130.0f
                         && nullDb (drySide, sideUnity, 0) < -130.0f;
        }
        check (midError < 0.001f && sideError < 0.001f && crosstalk < 1.0e-6f && inactive && reconstructed,
               "M/S trims preserve unity and affect only stereo M/S", "mode " + String (mode) + ", pure Mid and Side");
    }
}

static void externalSidechainChecks()
{
    constexpr int n = 24000;
    constexpr double rate = 48000.0;
    constexpr int block = 137;
    enum Key { disabledKey, quietKey, midKey, lowKey, lateKey, sideOnly };

    struct Result { AudioBuffer<float> main; int delay; bool layoutAndReadOnly; };
    auto render = [=] (int mode, bool mono, int keyChannels, bool enabled, Key key, bool bypass = false)
    {
        OTTerProcessor p;
        auto layout = p.getBusesLayout();
        const auto main = mono ? AudioChannelSet::mono() : AudioChannelSet::stereo();
        layout.inputBuses.set (0, main);
        layout.outputBuses.set (0, main);
        layout.inputBuses.set (1, keyChannels == 2 ? AudioChannelSet::stereo()
                                                : keyChannels == 1 ? AudioChannelSet::mono() : AudioChannelSet::disabled());
        bool valid = p.setBusesLayout (layout);
        setP (p, pid::mode, (float) mode);
        setP (p, pid::externalSidechain, enabled ? 1.0f : 0.0f);
        setP (p, pid::upward, 0.0f);
        setP (p, bandId (1, pid::solo), 1.0f);
        if (bypass) setP (p, pid::clipRate, 2.0f);
        p.prepareToPlay (rate, block);

        const int channels = main.size();
        const auto carrier = sine (n, rate, 470.0, key == sideOnly ? 0.0f : 0.085f);
        const auto aux = sine (n, rate, key == lowKey ? 22.0 : 470.0,
                               key == disabledKey || key == quietKey ? 0.0f : 0.8f);
        AudioBuffer<float> io (channels + keyChannels, n);
        for (int c = 0; c < channels; ++c) io.copyFrom (c, 0, carrier, c, 0, n);
        for (int c = 0; c < keyChannels; ++c)
        {
            io.copyFrom (channels + c, 0, aux, c, 0, n);
            if (key == lateKey) io.clear (channels + c, 0, n / 2);
        }
        MidiBuffer midi;
        for (int i = 0; i < n; i += block)
        {
            AudioBuffer<float> view (io.getArrayOfWritePointers(), io.getNumChannels(), i, jmin (block, n - i));
            if (bypass) p.processBlockBypassed (view, midi);
            else p.processBlock (view, midi);
        }

        for (int c = 0; c < keyChannels; ++c)
            for (int i = 0; i < n; ++i)
                valid &= io.getSample (channels + c, i) == (key == lateKey && i < n / 2 ? 0.0f : aux.getSample (c, i));
        if (bypass)
            for (int c = 0; c < channels; ++c)
                for (int i = p.getLatencySamples(); i < n; ++i)
                    valid &= io.getSample (c, i) == carrier.getSample (c, i - p.getLatencySamples());

        Result result { AudioBuffer<float> (channels, n), p.getLatencySamples(), valid };
        for (int c = 0; c < channels; ++c) result.main.copyFrom (c, 0, io, c, 0, n);
        return result;
    };

    for (bool mono : { false, true })
    {
        const auto baseline = render (classic, mono, 0, false, disabledKey);
        const auto missing = render (classic, mono, 0, true, disabledKey);
        const auto switchedOff = render (classic, mono, mono ? 1 : 2, false, midKey);
        const auto keyed = render (classic, mono, mono ? 1 : 2, true, midKey);
        const auto low = render (classic, mono, mono ? 1 : 2, true, lowKey);
        const auto auxAlone = render (classic, mono, mono ? 1 : 2, true, sideOnly);
        const float down = rmsDb (low.main, n / 2, n / 2) - rmsDb (keyed.main, n / 2, n / 2);
        check (baseline.layoutAndReadOnly && missing.layoutAndReadOnly && switchedOff.layoutAndReadOnly
                   && keyed.layoutAndReadOnly && low.layoutAndReadOnly && auxAlone.layoutAndReadOnly
                   && bitwiseEqual (baseline.main, missing.main) && bitwiseEqual (baseline.main, switchedOff.main)
                   && down > 10.0f && auxAlone.main.getMagnitude (0, n) == 0.0f,
               "external sidechain changes only the selected detector",
               String (mono ? "mono" : "stereo") + ", MID-frequency key reduces " + String (down, 2)
                   + " dB versus LOW-frequency key, aux input untouched");
    }

    for (int mode : { classic, linearLite, linearHQ })
    {
        const auto quiet = render (mode, true, 2, true, quietKey);
        const auto late = render (mode, true, 2, true, lateKey);
        const auto bypass = render (mode, true, 2, true, midKey, true);
        int first = n / 2;
        while (first < n && std::abs (quiet.main.getSample (0, first) - late.main.getSample (0, first)) < 1.0e-6f)
            ++first;
        const int expected = mode == classic ? 0 : (tapsForMode (mode, rate) - 1) / 2;
        check (quiet.layoutAndReadOnly && late.layoutAndReadOnly && bypass.layoutAndReadOnly
                   && late.delay == expected && bypass.delay == expected + Clipper::latency
                   && first >= n / 2 + expected && first < n / 2 + expected + 256,
               "key delay follows the main FIR delay and host bypass still returns the main input",
               String (mode) + ", expected delay " + String (expected) + ", detected gain onset "
                   + String (first - n / 2) + " samples");
    }
}

static void firHighGuardChecks()
{
    constexpr firprobe::Pair mixed { 997, -18, -70 }, isolated { 0, -18, -70 }, shoulder { 2000, -18, -70 };
    constexpr int block = 137;
    const auto render = [=] (const AudioBuffer<float>& input, int rate, int mode, bool guard,
                            int engine = ottModel, bool ahead = false, bool external = false)
    {
        OTTerProcessor p;
        if (external)
        {
            auto layout = p.getBusesLayout();
            layout.inputBuses.set (1, AudioChannelSet::stereo());
            if (! p.setBusesLayout (layout)) return AudioBuffer<float>();
            setP (p, pid::externalSidechain, 1.0f);
        }
        setP (p, pid::mode, (float) mode);
        setP (p, pid::engine, (float) engine);
        setP (p, pid::firHighGuard, guard ? 1.0f : 0.0f);
        setP (p, pid::dynamicsLookahead, ahead ? 1.0f : 0.0f);
        p.prepareToPlay (rate, block);
        return run (p, input, block);
    };

    for (int rate : { 44100, 48000, 96000 })
    {
        const auto input = firprobe::signal (rate, mixed);
        const auto reference = render (input, rate, classic, false);
        const double classicGain = firprobe::gain (reference, rate, mixed);
        check (bitwiseEqual (reference, render (input, rate, classic, true)),
               "FIR High Guard leaves Classic bit-exact", String (rate));
        for (int mode : { linearHQ, linearLite })
        {
            const auto context = String (mode == linearHQ ? "HQ " : "Lite ") + String (rate);
            const auto old = render (input, rate, mode, false);
            const auto fixed = render (input, rate, mode, true);
            const double before = firprobe::gain (old, rate, mixed);
            const double after = firprobe::gain (fixed, rate, mixed);
            check (before > 32.5 && before < 33.6 && std::abs (after - classicGain) < 0.5
                       && after > 17.5 && after < 19.0,
                   "FIR HIGH avoids excess lift at 7073 Hz " + context,
                   String (before, 3) + " to " + String (after, 3) + " dB, Classic " + String (classicGain, 3));

            const auto only = firprobe::signal (rate, isolated);
            const auto quiet = firprobe::gain (render (only, rate, mode, true), rate, isolated);
            const auto original = firprobe::gain (render (only, rate, mode, false), rate, isolated);
            check (quiet > 32 && std::abs (quiet - original) < 0.02,
                   "Isolated quiet HIGH retains its lift " + context, String (quiet, 3) + " dB");
            if (rate != 48000) continue;

            const auto shoulderSignal = firprobe::signal (rate, shoulder);
            const auto nearGain = firprobe::gain (render (shoulderSignal, rate, mode, true), rate, shoulder);
            const auto ahead = firprobe::gain (render (input, rate, mode, true, ottModel, true), rate, mixed);
            check (std::abs (ahead - after) < 0.05 && nearGain > 3 && nearGain < 5,
                   "FIR guard tracks upper MID and precedes lookahead " + context,
                   String (nearGain, 2) + " dB at 2 kHz, " + String (ahead, 2) + " dB with lookahead");
            check (bitwiseEqual (render (input, rate, mode, false, legacyV1),
                                 render (input, rate, mode, true, legacyV1)),
                   "Legacy engine ignores FIR High Guard " + context, "bit-exact");

            AudioBuffer<float> keyed (4, input.getNumSamples());
            for (int c = 0; c < 2; ++c)
            {
                keyed.copyFrom (c, 0, input, c, 0, input.getNumSamples());
                keyed.copyFrom (c + 2, 0, only, c, 0, input.getNumSamples());
            }
            const auto aux = render (keyed, rate, mode, true, ottModel, true, true);
            check (aux.getNumChannels() == 4 && bitwiseEqual (aux, render (keyed, rate, mode, false, ottModel, true, true))
                       && firprobe::gain (aux, rate, mixed) > 32,
                   "External key replaces guarded detector " + context, "lookahead on, bit-exact");

            auto stereo = input;
            stereo.copyFrom (1, 0, only, 1, 0, only.getNumSamples());
            OTTerProcessor independent;
            setP (independent, pid::mode, (float) mode);
            setP (independent, pid::stereolink, 0.0f);
            independent.prepareToPlay (rate, block);
            const auto unlinked = run (independent, stereo, block);
            check (std::abs (firprobe::gain (unlinked, rate, mixed) - after) < 0.1
                       && std::abs (firprobe::gain (unlinked, rate, isolated, 1) - quiet) < 0.1,
                   "FIR guard respects independent stereo detectors " + context, "MID only on the left");

            auto stacked = [&] (int count, bool upward)
            {
                OTTerProcessor stack;
                setP (stack, pid::mode, (float) mode);
                setP (stack, pid::instances, (float) count);
                if (! upward) setP (stack, pid::upward, 0.0f);
                stack.prepareToPlay (rate, block);
                return firprobe::gain (run (stack, shoulderSignal, block), rate, shoulder);
            };
            const auto twice = stacked (2, true), four = stacked (4, true);
            check (twice > nearGain && twice < 16 && four > twice && four < 37,
                   "Every stacked stage follows its own MID input " + context,
                   String (twice, 2) + " dB at two, " + String (four, 2) + " dB at four");
            const auto downward = stacked (1, false);
            check (std::abs (downward - nearGain) < 0.02,
                   "Guarded HIGH also detects downward compression with Upward off " + context,
                   String (downward, 2) + " dB");

            OTTerProcessor live;
            setP (live, pid::mode, (float) mode);
            live.prepareToPlay (rate, block);
            run (live, input, block);
            setP (live, pid::firHighGuard, 0.0f);
            const auto switchedOff = firprobe::gain (run (live, input, block), rate, mixed);
            setP (live, pid::firHighGuard, 1.0f);
            const auto switchedOn = firprobe::gain (run (live, input, block), rate, mixed);
            check (std::abs (switchedOff - before) < 0.05 && std::abs (switchedOn - after) < 0.05,
                   "FIR guard switches and settles during playback " + context,
                   String (switchedOff, 2) + " / " + String (switchedOn, 2) + " dB");
            setP (live, pid::xhigh, 5000.0f);
            live.rebuildCrossoverNow();
            const auto moved = firprobe::gain (run (live, input, block), rate, mixed);
            setP (live, pid::xhigh, 2500.0f);
            live.rebuildCrossoverNow();
            const auto back = firprobe::gain (run (live, input, block), rate, mixed);
            check (moved > 31.0 && std::abs (back - after) < 0.05,
                   "FIR guard follows both live bank handoffs " + context,
                   String (moved, 2) + " dB at 5 kHz, " + String (back, 2) + " dB back at 2.5 kHz");
        }
    }

    OTTerProcessor p;
    const auto enabled = [&] { return p.apvts.getRawParameterValue (pid::firHighGuard)->load() > 0.5f; };
    const bool fresh = enabled() && p.apvts.getParameter (pid::firHighGuard)->getParameterIndex()
                                   == p.apvts.getParameter (pid::instances)->getParameterIndex() + 1;
    auto old = p.apvts.copyState();
    old.setProperty ("stateVersion", 3, nullptr);
    old.removeChild (old.getChildWithProperty ("id", pid::firHighGuard), nullptr);
    old.appendChild (ValueTree ("COMPARE_SLOT", { { "index", 1 } }), nullptr);
    MemoryBlock snapshot;
    AudioProcessor::copyXmlToBinary (*old.createXml(), snapshot);
    p.setStateInformation (snapshot.getData(), (int) snapshot.getSize());
    const auto slot = p.apvts.copyState().getChildWithName ("COMPARE_SLOT");
    const auto param = slot.getChildWithProperty ("id", pid::firHighGuard);
    const bool migrated = ! enabled() && param.isValid() && (float) param.getProperty ("value", 1.0f) == 0;
    p.getStateInformation (snapshot);
    p.applyPreset (0);
    const bool init = enabled();
    p.setStateInformation (snapshot.getData(), (int) snapshot.getSize());
    const bool retained = ! enabled();
    setP (p, pid::firHighGuard, 1.0f);
    p.getStateInformation (snapshot);
    setP (p, pid::firHighGuard, 0.0f);
    p.setStateInformation (snapshot.getData(), (int) snapshot.getSize());
    check (fresh && migrated && init && retained && enabled(), "FIR High Guard project and A/B recall",
           "appended parameter, new/Init on, v3 and inactive slot off, both v4 settings recalled");
}

static void instancesChecks()
{
    constexpr double rate = 48000.0;
    {
        OTTerProcessor p;
        auto* prm = p.apvts.getParameter (pid::instances);
        const float initial = p.apvts.getRawParameterValue (pid::instances)->load();
        setP (p, pid::instances, 8.0f);
        MemoryBlock saved;
        p.getStateInformation (saved);
        OTTerProcessor q;
        q.setStateInformation (saved.getData(), (int) saved.getSize());
        const float recalled = q.apvts.getRawParameterValue (pid::instances)->load();
        q.applyPreset (0);
        const float afterPreset = q.apvts.getRawParameterValue (pid::instances)->load();
        check (prm != nullptr && std::abs (initial - 1.0f) < 0.001f && std::abs (recalled - 8.0f) < 0.001f
                   && std::abs (afterPreset - 1.0f) < 0.001f,
               "instances defaults to one, saves and resets with Init",
               String (initial) + " / " + String (recalled) + " / " + String (afterPreset));
    }

    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        const auto measure = [engine, rate] (int instances, float amplitude)
        {
            OTTerProcessor p;
            setP (p, pid::mode, (float) classic);
            setP (p, pid::engine, (float) engine);
            setP (p, pid::instances, (float) instances);
            p.prepareToPlay (rate, 256);
            const auto out = run (p, sine (24000, rate, 470.0, amplitude), 256);
            return rmsDb (out, 12000, 12000);
        };
        const float quiet1 = measure (1, 0.001f);
        const float quiet4 = measure (4, 0.001f);
        const float quiet8 = measure (8, 0.001f);
        const float loud1 = measure (1, 0.5f);
        const float loud4 = measure (4, 0.5f);
        const float spread1 = std::abs (quiet1 - loud1), spread4 = std::abs (quiet4 - loud4);
        check (quiet4 > quiet1 + 4.0f && std::abs (quiet8 - quiet4) < 0.5f && std::isfinite (quiet8)
                   && std::isfinite (loud4) && loud4 < 3.0f && spread4 < spread1 - 2.0f,
               "serial instances compound gain on quiet input and reduce level spread",
               String ("engine ") + String (engine) + ": quiet " + String (quiet1, 1) + " -> " + String (quiet4, 1)
                   + " -> " + String (quiet8, 1) + " dB, loud " + String (loud1, 1) + " -> " + String (loud4, 1)
                   + " dB, spread " + String (spread1, 1) + " -> " + String (spread4, 1) + " dB");
    }

    {
        OTTerProcessor p;
        std::unique_ptr<AudioProcessorEditor> ed (p.createEditor());
        auto* page = dynamic_cast<ComboBox*> (findControl (*ed, "advancedPage"));
        bool found = false;
        if (page != nullptr)
            for (int i = 1; i <= page->getNumItems(); ++i)
                found = found || page->getItemText (i) == "Instances";
        check (found, "Nerd Zone page list includes Instances",
               page != nullptr ? String (page->getNumItems()) + " entries" : String ("page selector missing"));
    }
}

static void peakReadoutChecks()
{
    OTTerProcessor p;
    setP (p, pid::mode, classic);
    neutral (p);
    setP (p, bandId (1, pid::gain), 18.0f);
    p.prepareToPlay (48000, 512);
    run (p, sine (48000, 48000, 470, 0.02f));
    const auto separation = p.meters.bandOut[1].load() - p.meters.bandDet[1].load();
    check (separation > 17.0f && p.meters.bandUp[1].load() == 0 && p.meters.bandDown[1].load() == 0,
           "band trim separates output and detector without creating dynamics activity",
           String (separation, 2) + " dB");
}

static void thresholdAutomationChecks()
{
    struct Listener : AudioProcessorParameter::Listener
    {
        void parameterValueChanged (int, float) override { ++writes; }
        void parameterGestureChanged (int, bool starts) override { ++(starts ? begins : ends); }
        int writes = 0, begins = 0, ends = 0;
    } upEvents, downEvents;

    OTTerProcessor p;
    const auto upId = bandId (0, pid::thrUp), downId = bandId (0, pid::thrDown);
    auto* up = p.apvts.getParameter (upId);
    auto* down = p.apvts.getParameter (downId);
    // Independent host automation can leave the raw upward threshold above Down.
    setP (p, upId, -20.0f);
    setP (p, downId, -35.0f);
    ui::Thresholds panel (p.apvts);
    auto* downEditor = dynamic_cast<Slider*> (panel.findChildWithID (downId));
    auto* gapEditor = dynamic_cast<Slider*> (panel.findChildWithID (bandId (0, "gap")));
    if (downEditor == nullptr || gapEditor == nullptr)
    {
        check (false, "threshold controls publish host gestures", "missing Down or Gap slider");
        return;
    }

    up->addListener (&upEvents);
    down->addListener (&downEvents);
    downEditor->onDragStart();
    downEditor->setValue (-28.0, sendNotificationSync);
    downEditor->onDragEnd();
    const float rawUp = p.apvts.getRawParameterValue (upId)->load();
    const float rawDown = p.apvts.getRawParameterValue (downId)->load();
    const bool independent = upEvents.writes == 0 && upEvents.begins == 0 && upEvents.ends == 0
                          && downEvents.writes == 1 && downEvents.begins == 1 && downEvents.ends == 1
                          && std::abs (rawUp + 20.0f) < 0.01f && std::abs (rawDown + 28.0f) < 0.01f;

    gapEditor->setValue (10.0, sendNotificationSync);
    const bool paired = upEvents.writes == 1 && upEvents.begins == 1 && upEvents.ends == 1
                     && downEvents.writes == 2 && downEvents.begins == 2 && downEvents.ends == 2;
    up->removeListener (&upEvents);
    down->removeListener (&downEvents);
    check (independent && paired, "individual thresholds and gap publish the right automation lanes",
           "Down writes only Down; Gap writes both");
}

static void autoGainMutedChecks()
{
    constexpr double rate = 48000.0;
    // Dry power is above the input gate, but 24 dB attenuation puts wet below it.
    const auto tone = sine (72000, rate, 380.0, 0.00022f);
    for (int mode : { (int) autoAdaptive, (int) autoLearn })
    {
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, (float) linearLite);
        setP (p, pid::autoGain, 1.0f);
        setP (p, pid::automode, (float) mode);
        for (int b = 0; b < numBands; ++b)
        {
            setP (p, bandId (b, pid::gain), -24.0f);
            setP (p, bandId (b, pid::mute), 1.0f);
        }
        p.prepareToPlay (rate, 512);
        run (p, tone);
        const float muted = p.meters.autoGainDb.load();
        for (int b = 0; b < numBands; ++b)
            setP (p, bandId (b, pid::mute), 0.0f);
        run (p, tone);
        const float attenuated = p.meters.autoGainDb.load();
        check (std::abs (muted) < 0.01f && attenuated > 23.8f,
               "Auto Gain skips muted output and measures very quiet output",
               String (muted, 2) + " / " + String (attenuated, 2) + " dB, mode " + String (mode));
    }
}

static void oversamplingChecks()
{
    constexpr int n = 8192;
    constexpr double rate = 48000;
    double baseline[3] {};
    for (int choice = 0; choice < 4; ++choice)
    {
        Clipper clip;
        clip.prepare();
        const int delay = choice == 0 ? 0 : Clipper::latency;
        bool exact = true;
        for (int i = 0; i < 128; ++i)
            exact &= clip.process (0, i == 0 ? 0.25f : 0, choice, true) == (i == delay ? 0.25f : 0);
        check (exact, "clip rate impulse delay and unity", String (Clipper::factor (choice)) + "x");

        for (int bin : { 171, 853, 1707 })
        {
            // Periodic at the host sample rate. Filter tails settle during the first period.
            auto tone = sine (n, rate, rate * bin / n, 1.2f);
            std::vector<float> spectrum (2 * n, 0);
            float peak = 0;
            clip.reset();
            for (int cycle = 0; cycle < 2; ++cycle)
                for (int i = 0; i < n; ++i)
                {
                    const float y = clip.process (0, tone.getSample (0, i), choice, true);
                    spectrum[(size_t) i] = y;
                    peak = jmax (peak, std::abs (y));
                }
            dsp::FFT fft (13);
            fft.performRealOnlyForwardTransform (spectrum.data());
            auto energy = [&] (int k)
            {
                const double a = spectrum[(size_t) (2 * k)], b = spectrum[(size_t) (2 * k + 1)];
                return a * a + b * b;
            };
            double unwanted = 0;
            for (int k = 1; k < n / 2; ++k)
                if (k % bin != 0 || (k / bin) % 2 == 0) unwanted += energy (k);
            const double alias = 10 * std::log10 (unwanted / energy (bin));
            auto& at1x = baseline[bin == 171 ? 0 : bin == 853 ? 1 : 2];
            if (choice == 0) at1x = alias;
            else check (alias < at1x - 3.0, "oversampled clipping reduces folded energy",
                        String (at1x - alias, 2) + " dB");
            check (peak <= 1 && energy (bin) > 0.15 * n * n && std::isfinite (alias),
                   "clip alias " + String (Clipper::factor (choice)) + "x at " + String (rate * bin / n, 2) + " Hz",
                   String (alias, 2) + " dBc, peak " + String (peak, 4));
        }

        for (int mode : { (int) classic, (int) linearLite, (int) linearHQ })
        {
            OTTerProcessor p;
            neutral (p);
            setP (p, pid::mode, (float) mode);
            setP (p, pid::clipRate, (float) choice);
            setP (p, pid::clip, 1);
            p.prepareToPlay (rate, 137);
            AudioBuffer<float> impulse (2, n);
            impulse.clear();
            impulse.setSample (0, 0, 0.25f);
            const auto result = run (p, impulse, 137);
            const int expected = delay + (mode == classic ? 0 : (tapsForMode (mode, rate) - 1) / 2);
            int peak = 0;
            for (int i = 1; i < n; ++i)
                if (std::abs (result.getSample (0, i)) > std::abs (result.getSample (0, peak))) peak = i;
            setP (p, pid::bypass, 1);
            run (p, impulse, 137);
            const auto bypassed = run (p, impulse, 137);
            check (p.getLatencySamples() == expected && peak == expected && bypassed.getSample (0, expected) == 0.25f,
                   "clip rate alignment", String (mode) + " / " + String (choice) + " / " + String (expected));
        }

        // Confirm delay compensation across the entire signal path on non-periodic audio.
        for (double sr : { 44100.0, 96000.0, 192000.0 })
        {
            OTTerProcessor p;
            neutral (p);
            setP (p, pid::mode, classic);
            setP (p, pid::clipRate, (float) choice);
            setP (p, pid::mix, 0);
            p.prepareToPlay (sr, 191);
            const auto x = noise (12000, 0.03f, 707);
            const auto dry = run (p, x, 191);
            bool original = p.getLatencySamples() == delay;
            for (int i = delay; i < x.getNumSamples(); ++i)
                for (int ch = 0; ch < 2; ++ch)
                    original &= dry.getSample (ch, i) == x.getSample (ch, i - delay);
            setP (p, pid::mix, 100);
            setP (p, pid::delta, 1);
            setP (p, pid::clip, 1);
            const auto delta = run (p, x, 191);
            const float error = delta.getMagnitude (6000, 6000);
            check (original && error < 1.0e-5f, "oversampled Mix and Delta alignment",
                   String (sr) + " Hz, " + String (choice) + ", " + String (error, 8));
        }

        auto tone = sine (n, rate, 1000, 1.2f);
        double total = 0;
        const auto start = std::chrono::steady_clock::now();
        for (int repeat = 0; repeat < 32; ++repeat)
            for (int i = 0; i < n; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    total += std::abs (clip.process (ch, tone.getSample (ch, i), choice, true));
        const double seconds = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        check (total > 0, "clip timing " + String (Clipper::factor (choice)) + "x",
               String (seconds * 1.0e9 / (32 * n), 1) + " ns per stereo frame");
    }
}

namespace vsott { int run (const StringArray& args); int validateBuiltVst (const String& path); }

using CrossoverResponse = std::array<std::complex<double>, numBands + 1>;

static CrossoverResponse classicTransfer (double omega, double rate, double low, double high)
{
    auto split = [omega, rate] (double cutoff)
    {
        const std::complex<double> s { 0.0, std::tan (omega / 2.0) / std::tan (kPi * cutoff / rate) };
        const auto s2 = s * s;
        const auto butterworth = 1.0 + std::sqrt (2.0) * s + s2;
        const auto lowpass = 1.0 / (butterworth * butterworth);
        return std::array<std::complex<double>, 2> { lowpass, s2 * s2 * lowpass };
    };
    const auto first = split (low);
    const auto second = split (high);
    const auto secondAllpass = second[0] + second[1];
    return { first[0] * secondAllpass, first[1] * second[0], first[1] * second[1],
             (first[0] + first[1]) * secondAllpass };
}

static void crossoverChecks()
{
    constexpr int block = 480;
    constexpr float amplitude = 0.25f;
    constexpr int sum = numBands;
    constexpr double radToDeg = 180.0 / kPi;
    constexpr std::array<const char*, 3> modeNames { "HQ", "Lite", "Classic" };
    constexpr std::array<const char*, numBands + 1> responseNames { "L", "M", "H", "sum" };
    constexpr std::array<std::array<float, 2>, 3> positions {{
        { 88.3f, 2500.0f }, { 125.0f, 420.0f }, { 450.0f, 8000.0f }
    }};

    auto dB = [] (double gain) { return 20.0 * std::log10 (std::max (gain, 1.0e-10)); };

    for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
    for (const auto& position : positions)
    for (int mode : { (int) linearHQ, (int) linearLite, (int) classic })
    {
        const bool fir = mode != classic;
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, (float) mode);
        setP (p, pid::xlow, position[0]);
        setP (p, pid::xhigh, position[1]);
        p.prepareToPlay (rate, block);
        const int latency = p.getLatencySamples();
        const double low = p.apvts.getRawParameterValue (pid::xlow)->load();
        const double high = p.apvts.getRawParameterValue (pid::xhigh)->load();

        // Capture every solo and the unsoloed sum independently. The leading block
        // gives processBlock time to select the mode before the impulse arrives.
        const int tail = (int) std::ceil (rate * 0.12);
        AudioBuffer<float> in (2, block + tail);
        in.clear();
        in.setSample (0, block, amplitude);
        in.setSample (1, block, -amplitude);
        std::array<AudioBuffer<float>, numBands + 1> outputs;
        for (int response = 0; response <= sum; ++response)
        {
            for (int band = 0; band < numBands; ++band)
                setP (p, bandId (band, pid::solo), response == band ? 1.0f : 0.0f);
            outputs[(size_t) response] = run (p, in, block);
        }

        double addError = 0.0, impulseError = 0.0;
        bool finite = true;
        for (int channel = 0; channel < 2; ++channel)
            for (int n = 0; n < in.getNumSamples(); ++n)
            {
                double recombined = 0.0;
                for (int b = 0; b < numBands; ++b)
                {
                    const double v = outputs[(size_t) b].getSample (channel, n) / amplitude;
                    finite = finite && std::isfinite (v);
                    recombined += v;
                }
                const double actual = outputs[sum].getSample (channel, n) / amplitude;
                finite = finite && std::isfinite (actual);
                addError = std::max (addError, std::abs (actual - recombined));
                if (fir)
                {
                    const double ideal = n == block + latency ? (channel == 0 ? 1.0 : -1.0) : 0.0;
                    impulseError = std::max (impulseError, std::abs (actual - ideal));
                }
            }

        std::array<const float*, numBands + 1> impulse {};
        for (int b = 0; b <= sum; ++b)
            impulse[(size_t) b] = outputs[(size_t) b].getReadPointer (0, block);

        double sumRipple = 0.0, referenceError = 0.0, phaseError = 0.0, delayError = 0.0;
        double minDelay = std::numeric_limits<double>::infinity(), maxDelay = -minDelay;
        bool handoff = true;
        String edges;

        auto measure = [&] (double hz, int edge)
        {
            const double omega = 2.0 * kPi * hz / rate;
            const auto step = std::polar (1.0, -omega);
            std::complex<double> phasor { 1.0, 0.0 };
            CrossoverResponse response {}, moment {};
            for (int n = 0; n < tail; ++n)
            {
                for (int b = 0; b <= sum; ++b)
                {
                    const auto term = phasor * (impulse[(size_t) b][n] / (double) amplitude);
                    response[(size_t) b] += term;
                    moment[(size_t) b] += n * 1.0 * term;
                }
                phasor *= step;
            }

            const auto expected = fir ? CrossoverResponse {} : classicTransfer (omega, rate, low, high);
            const double delta = 2.0 * kPi * 0.05 / rate;
            const auto before = fir ? CrossoverResponse {} : classicTransfer (omega - delta, rate, low, high);
            const auto after = fir ? CrossoverResponse {} : classicTransfer (omega + delta, rate, low, high);
            if (edge >= 0)
                edges << "; " << String (hz, 1) << " Hz [";
            for (size_t b = 0; b < response.size(); ++b)
            {
                const auto actual = response[b];
                const double gain = std::abs (actual);
                if (! fir)
                    referenceError = std::max (referenceError, std::abs (actual - expected[b]));
                if (gain < 0.0316228) // Phase and group delay are meaningful above -30 dB.
                    continue;

                // H'(omega) = -j times the first moment of h[n]. This yields group
                // delay at the exact probe frequency without unwrapping FFT bins.
                const double delay = std::real (moment[b] / actual);
                const auto phaseRef = fir ? std::polar (1.0, -omega * latency) : expected[b];
                const double delayRef = fir ? latency : -std::arg (after[b] * std::conj (before[b])) / (2.0 * delta);
                phaseError = std::max (phaseError, std::abs (std::arg (actual * std::conj (phaseRef))) * radToDeg);
                delayError = std::max (delayError, std::abs (delay - delayRef));
                if (b == sum)
                {
                    minDelay = std::min (minDelay, delay);
                    maxDelay = std::max (maxDelay, delay);
                }
                if (edge >= 0)
                    edges << responseNames[b] << " " << String (dB (gain), 2) << " dB/"
                          << String (std::arg (actual) * radToDeg, 1) << " deg/"
                          << String (1000.0 * delay / rate, 3) << " ms ";
            }

            if (edge >= 0)
            {
                const auto i = (size_t) edge;
                if (fir)
                    handoff = handoff && std::abs (std::abs (response[i]) - 0.5) < 0.07
                                      && std::abs (std::abs (response[i + 1]) - 0.5) < 0.07
                                      && std::abs (response[edge == 0 ? 2 : 0]) < 0.001;
                edges << "]";
            }
            sumRipple = std::max (sumRipple, std::abs (dB (std::abs (response[sum]))));
            return response;
        };

        const double top = std::min (20000.0, rate * 0.45);
        for (int point = 0; point <= 60; ++point)
            measure (20.0 * std::pow (top / 20.0, point / 60.0), -1);
        measure (low, 0);
        measure (high, 1);
        if (fir)
        {
            const auto lowBand = measure (20.0, -1);
            const auto midBand = measure (std::sqrt (low * high), -1);
            const auto highBand = measure (top, -1);
            handoff = handoff && std::abs (lowBand[0]) > 0.9
                              && std::abs (midBand[1]) > 0.95
                              && std::abs (highBand[2]) > 0.99;
        }

        const bool shape = fir ? (handoff && impulseError < 1.0e-5) : (referenceError < 1.0e-4);
        const int expectedLatency = fir ? (tapsForMode (mode, rate) - 1) / 2 : 0;
        String detail;
        detail << "sum ripple " << String (sumRipple, 6) << " dB, sum delay "
               << String (1000.0 * minDelay / rate, 4) << " to " << String (1000.0 * maxDelay / rate, 4)
               << " ms, solo sum residual " << String (dB (addError), 1) << " dB rel. impulse, "
               << (fir ? "aligned dry residual " : "LR4 complex residual ")
               << String (dB (fir ? impulseError : referenceError), 1) << " dB, max phase/delay error "
               << String (phaseError, 5) << " deg/" << String (delayError, 5) << " samples" << edges;
        check (finite && shape && latency == expectedLatency && addError < 1.0e-6
                      && sumRipple < 0.001 && phaseError < 0.1 && delayError < 0.15,
               String ("crossover ") + modeNames[(size_t) mode] + " @ " + String (rate, 0) + " Hz", detail);
    }
}

// The host-side harness times processBlock. Preparation, input copying, timing
// analysis and output take place outside the measured interval.
struct CallbackStats
{
    double mean = 0.0, p95 = 0.0, p99 = 0.0, maximum = 0.0;
    int overBudget = 0;
};

static CallbackStats callbackStats (std::vector<double>& elapsed, double budget)
{
    jassert (! elapsed.empty());
    std::sort (elapsed.begin(), elapsed.end());
    const auto count = elapsed.size();
    auto nearestRank = [&] (double percentile)
    {
        return elapsed[(size_t) std::ceil (percentile * (double) count) - 1];
    };

    return { std::accumulate (elapsed.begin(), elapsed.end(), 0.0) / (double) count,
             nearestRank (0.95), nearestRank (0.99), elapsed.back(),
             (int) (elapsed.end() - std::upper_bound (elapsed.begin(), elapsed.end(), budget)) };
}

static void benchmarkStatisticsCheck()
{
    std::vector<double> samples (100);
    std::iota (samples.begin(), samples.end(), 1.0);
    std::reverse (samples.begin(), samples.end());
    const auto result = callbackStats (samples, 95.0);
    check (result.mean == 50.5 && result.p95 == 95.0 && result.p99 == 99.0
           && result.maximum == 100.0 && result.overBudget == 5,
           "benchmark statistics use nearest rank and a strict deadline", "synthetic callback timings");
}

static String benchmarkCompiler()
{
#if defined (__clang__)
    return String ("Clang ") + __clang_version__;
#elif defined (_MSC_FULL_VER)
    return String ("MSVC ") + String (_MSC_FULL_VER);
#elif defined (__GNUC__)
    return String ("GCC ") + __VERSION__;
#else
    return "unknown";
#endif
}

struct BenchmarkCase
{
    const char* name;
    int mode;
    const char* parameter = nullptr;
    float value = 0.0f;
};

static int runBenchmark (bool multi = false, bool protectedProfile = false,
                         const BenchmarkCase* single = nullptr,
                         int singleRate = 48000, int singleBlock = 256, int singleInstances = 1)
{
    using Clock = std::chrono::steady_clock;
    using Microseconds = std::chrono::duration<double, std::micro>;

    auto statsObject = [] (std::vector<double>& times, double budget)
    {
        const auto stats = callbackStats (times, budget);
        var row (new DynamicObject());
        auto& object = *row.getDynamicObject();
        object.setProperty ("callbacks", (int) times.size());
        object.setProperty ("mean_us", stats.mean);
        object.setProperty ("p95_us", stats.p95);
        object.setProperty ("p99_us", stats.p99);
        object.setProperty ("max_us", stats.maximum);
        if (std::isfinite (budget))
        {
            object.setProperty ("budget_us", budget);
            object.setProperty ("over_budget", stats.overBudget);
        }
        return row;
    };

    Array<var> results;
   #if JUCE_WINDOWS
    PROCESS_MEMORY_COUNTERS_EX before {};
    PROCESS_MEMORY_COUNTERS_EX after {};
    const auto readMemory = [] (PROCESS_MEMORY_COUNTERS_EX& counters)
    {
        return K32GetProcessMemoryInfo (GetCurrentProcess(),
                                        reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&counters),
                                        sizeof (counters)) != 0;
    };
    bool memoryCaptured = false;
   #endif
    constexpr int transitionRepeats = 12;
    auto measure = [&] (int rate, int block, int mode, const char* scenario,
                        int clipFactor = 0, int instanceCount = 1)
    {
        // One second of deterministic stereo material, rounded to full blocks.
        // Steady-state capture spans at least one traversal of the sample loop.
        const bool quiet = std::strcmp (scenario, "silence") == 0;
        const bool live = std::strcmp (scenario, "fir_transition") == 0;
        const int inputBlocks = (rate + block - 1) / block;
        const int transitionFrames = mode == classic ? 0
            : tapsForMode (mode, (double) rate) - 1 + (int) std::floor (rate * 0.05);
        const int transitionBlocks = live ? (transitionFrames + block - 1) / block : 0;
        const int repetitions = live ? transitionRepeats : 1;
        const int captureBlocks = live ? transitionBlocks : jmax (512, inputBlocks);
        jassert (! live || instanceCount == 1);

       #if JUCE_WINDOWS
        if (single != nullptr) memoryCaptured = readMemory (before);
       #endif
        struct Instance
        {
            Instance (int block, int offset) : buffer (2, block), inputBlock (offset) {}
            OTTerProcessor processor;
            AudioBuffer<float> buffer;
            MidiBuffer midi;
            int inputBlock;
        };
        std::vector<std::unique_ptr<Instance>> instances;
        instances.reserve ((size_t) instanceCount);
        for (int index = 0; index < instanceCount; ++index)
        {
            auto instance = std::make_unique<Instance> (block, index * inputBlocks / instanceCount);
            auto& p = instance->processor;
            setP (p, pid::mode, (float) mode);
            if (clipFactor > 0)
            {
                setP (p, pid::clip, 1.0f);
                setP (p, pid::clipRate, (float) clipFactor - 1.0f);
                setP (p, pid::outGain, 18.0f);
            }
            if (protectedProfile)
            {
                setP (p, pid::guard, 1.0f);
                setP (p, pid::punch, 50.0f);
                setP (p, pid::subAmount, 60.0f);
                setP (p, pid::adaptiveRelease, 60.0f);
            }
            if (single != nullptr && single->parameter != nullptr)
                setP (p, single->parameter, single->value);
            p.prepareToPlay ((double) rate, block);
            instances.push_back (std::move (instance));
        }
        auto& first = instances.front()->processor;
        AudioBuffer<float> input (2, inputBlocks * block);
        std::vector<double> callbackTimes ((size_t) repetitions * (size_t) captureBlocks);
        std::vector<double> rebuildTimes ((size_t) (live ? repetitions : 0));
        input.clear();
        if (! quiet)
        {
            Random random (771901);
            for (int i = 0; i < input.getNumSamples(); ++i)
            {
                const double t = (double) i / rate;
                const double beat = t - std::floor (t * 4.0) * 0.25;
                const auto kick = 0.32 * std::sin (2.0 * kPi * (55.0 * beat + 1.4 * (1.0 - std::exp (-72.0 * beat))))
                                * std::exp (-beat * 25.0);
                for (int channel = 0; channel < 2; ++channel)
                {
                    const double stereo = channel == 0 ? 1.0 : 0.82;
                    const double mid = 0.09 * std::sin (2.0 * kPi * 432.0 * t + channel * 0.36);
                    const double high = (0.045 + 0.02 * std::cos (2.0 * kPi * 8.0 * t))
                                      * (2.0 * random.nextFloat() - 1.0);
                    input.setSample (channel, i, (float) (stereo * kick + mid + high));
                }
            }
        }

        auto fillBlocks = [&]
        {
            for (const auto& instance : instances)
            {
                for (int channel = 0; channel < 2; ++channel)
                    instance->buffer.copyFrom (channel, 0, input, channel, instance->inputBlock * block, block);
                if (++instance->inputBlock == inputBlocks)
                    instance->inputBlock = 0;
            }
        };
        auto processBlocks = [&]
        {
            for (const auto& instance : instances)
                instance->processor.processBlock (instance->buffer, instance->midi);
        };

        // Prime every instance's histories before timing the group per block.
        for (int i = 0; i < inputBlocks; ++i)
        {
            fillBlocks();
            processBlocks();
        }

        for (int repeat = 0; repeat < repetitions; ++repeat)
        {
            if (live)
            {
                // Both FIR banks prepare on the harness's control thread. Time
                // only the preparation call here, before the next audio block
                // consumes the published bank with a live input history.
                setP (first, pid::xlow, repeat % 2 == 0 ? 135.0f : 88.3f);
                const auto start = Clock::now();
                first.rebuildCrossoverNow();
                rebuildTimes[(size_t) repeat] = Microseconds (Clock::now() - start).count();
            }

            for (int index = 0; index < captureBlocks; ++index)
            {
                fillBlocks();
                const auto start = Clock::now();
                processBlocks();
                const auto end = Clock::now();
                callbackTimes[(size_t) repeat * (size_t) captureBlocks + (size_t) index]
                    = Microseconds (end - start).count();
            }
        }

       #if JUCE_WINDOWS
        if (single != nullptr) memoryCaptured = readMemory (after) && memoryCaptured;
       #endif
        const double budget = 1.0e6 * block / rate;
        auto row = statsObject (callbackTimes, budget);
        auto& object = *row.getDynamicObject();
        object.setProperty ("case", scenario);
        object.setProperty ("mode", mode == classic ? "Classic" : mode == linearLite ? "Lite" : "HQ");
        object.setProperty ("sample_rate_hz", rate);
        object.setProperty ("block_samples", block);
        object.setProperty ("channels", 2);
        object.setProperty ("instances", instanceCount);
        if (multi)
        {
            object.setProperty ("p99_budget_pct", 100.0 * (double) object.getProperty ("p99_us") / budget);
            object.setProperty ("max_budget_pct", 100.0 * (double) object.getProperty ("max_us") / budget);
        }
        object.setProperty ("clip_factor", clipFactor == 0 ? 1 : (1 << (clipFactor - 1)));
        object.setProperty ("clip_enabled", clipFactor > 0);
        object.setProperty ("latency_samples", first.getLatencySamples());
        if (live)
        {
            object.setProperty ("transitions", repetitions);
            object.setProperty ("callbacks_per_transition", captureBlocks);
            auto control = statsObject (rebuildTimes, std::numeric_limits<double>::infinity());
            auto* controlObject = control.getDynamicObject();
            controlObject->setProperty ("count", (int) rebuildTimes.size());
            controlObject->removeProperty ("callbacks");
            object.setProperty ("control_rebuild", control);
        }
        results.add (std::move (row));
    };

    if (single != nullptr)
    {
        measure (singleRate, singleBlock, single->mode, single->name, 0, singleInstances);
       #if JUCE_WINDOWS
        if (! memoryCaptured)
        {
            std::cerr << "Could not read Windows process memory counters.\n";
            return 1;
        }
       #endif
    }
    else if (multi)
    {
        for (int rate : { 48000, 96000 })
            for (int block : { 64, 256 })
                for (int mode : { (int) classic, (int) linearLite, (int) linearHQ })
                    for (int instances : { 1, 4, 8 })
                        measure (rate, block, mode, "programme", 0, instances);
    }
    else
    {
        for (int rate : { 48000, 96000 })
            for (int block : { 64, 256, 1024 })
                for (int mode : { (int) classic, (int) linearLite, (int) linearHQ })
                {
                    measure (rate, block, mode, "silence");
                    measure (rate, block, mode, "programme");
                    if (mode != classic)
                        measure (rate, block, mode, "fir_transition");
                }

        for (int factorChoice = 1; factorChoice <= 4; ++factorChoice)
            measure (48000, 256, classic, "clip", factorChoice);
    }

    var report (new DynamicObject());
    auto& object = *report.getDynamicObject();
    object.setProperty ("schema", 1);
    object.setProperty ("os", SystemStats::getOperatingSystemName());
    object.setProperty ("cpu_model", SystemStats::getCpuModel());
    object.setProperty ("logical_cpus", SystemStats::getNumCpus());
    object.setProperty ("physical_cores", SystemStats::getNumPhysicalCpus());
    object.setProperty ("compiler", benchmarkCompiler());
#if JUCE_DEBUG
    object.setProperty ("debug", true);
#else
    object.setProperty ("debug", false);
#endif
    object.setProperty ("fixtures", "synthetic stereo kick, sine and noise");
   #if JUCE_WINDOWS
    if (single != nullptr)
    {
        auto* memory = new DynamicObject();
        memory->setProperty ("private_before_bytes", (int64) before.PrivateUsage);
        memory->setProperty ("private_after_bytes", (int64) after.PrivateUsage);
        memory->setProperty ("working_set_before_bytes", (int64) before.WorkingSetSize);
        memory->setProperty ("working_set_after_bytes", (int64) after.WorkingSetSize);
        memory->setProperty ("peak_working_set_bytes", (int64) after.PeakWorkingSetSize);
        object.setProperty ("memory", var (memory));
    }
   #endif
    if (multi)
    {
        object.setProperty ("schedule", "sequential instances on one thread per audio block");
        object.setProperty ("input_offsets", "staggered evenly over the source loop");
        object.setProperty ("profile", protectedProfile ? "protected" : "default");
        if (protectedProfile)
        {
            var profile (new DynamicObject());
            profile.getDynamicObject()->setProperty ("noise_guard", true);
            profile.getDynamicObject()->setProperty ("punch_pct", 50);
            profile.getDynamicObject()->setProperty ("sub_protect_pct", 60);
            profile.getDynamicObject()->setProperty ("adaptive_release_pct", 60);
            object.setProperty ("profile_parameters", profile);
        }
    }
    object.setProperty ("timestamp", Time::getCurrentTime().toISO8601 (true));
    object.setProperty ("results", std::move (results));
    std::cout << JSON::toString (report, false, 6) << '\n';
    return 0;
}

#include "SubProtectReport.h"

static void auditionChecks()
{
    auto awaitChange = [] (OTTerProcessor& p)
    {
        for (int i = 0; i < 10 && p.auditionChangePending(); ++i)
            MessageManager::getInstance()->runDispatchLoopUntil (55);
        return ! p.auditionChangePending();
    };

    {
        OTTerProcessor p;
        auto getDepth = [](OTTerProcessor& processor) { return processor.apvts.getRawParameterValue (pid::depth)->load(); };
        setP (p, pid::depth, 34);
        p.selectComparison (1);
        bool good = awaitChange (p) && p.currentComparison() == 1 && getDepth (p) == 34;
        setP (p, pid::depth, 76);
        p.selectComparison (0);
        good &= awaitChange (p) && p.currentComparison() == 0 && getDepth (p) == 34;
        MemoryBlock saved;
        p.getStateInformation (saved);
        OTTerProcessor restored;
        restored.setStateInformation (saved.getData(), (int) saved.getSize());
        restored.selectComparison (1);
        good &= awaitChange (restored) && restored.currentComparison() == 1 && getDepth (restored) == 76;
        restored.copyComparison (0);
        good &= awaitChange (restored) && getDepth (restored) == 34;
        restored.undoComparison (false);
        good &= awaitChange (restored) && getDepth (restored) == 76;
        restored.undoComparison (true);
        good &= awaitChange (restored) && getDepth (restored) == 34;
        check (good, "A/B selection, copy, undo, redo and recall", "independent slot values survive project reload");

        setP (p, pid::depth, 50);
        p.selectComparison (1);
        p.getStateInformation (saved);
        p.setStateInformation (saved.getData(), (int) saved.getSize());
        check (awaitChange (p) && p.currentComparison() == 0 && getDepth (p) == 50,
               "Project recall cancels an older queued A/B change", "active slot and gain state remain current");
    }

    {
        constexpr int rate = 48000, block = 480;
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, classic);
        setP (p, pid::outGain, -6);
        p.selectComparison (1);
        const bool idleReady = awaitChange (p);
        setP (p, pid::outGain, 6);
        p.prepareToPlay (rate, block);
        const auto tone = sine (block, rate, 500.0, 0.12f);
        AudioBuffer<float> buffer (2, block);
        MidiBuffer midi;
        bool drySeen = false;
        float last = 0.0f, maxStep = 0.0f;
        // The edit is applied by a 20 Hz timer on the message thread. CI hosts
        // can deliver those ticks late, so keep rendering until the hold ends.
        for (int i = 0; i < 53 || (i < 93 && p.auditionChangePending()); ++i)
        {
            if (i == 3) p.selectComparison (0);
            buffer.makeCopyOf (tone, true);
            p.processBlock (buffer, midi);
            bool exactDry = i > 3 && p.auditionChangePending();
            for (int n = 0; n < block; ++n)
            {
                const auto sample = buffer.getSample (0, n);
                exactDry &= sample == tone.getSample (0, n);
                if (i > 0) maxStep = jmax (maxStep, std::abs (sample - last));
                last = sample;
            }
            drySeen |= exactDry;
            MessageManager::getInstance()->runDispatchLoopUntil (10);
        }
        const bool settled = ! p.auditionChangePending();
        // The parameter snaps to its 0.1 dB interval. Fused multiply-add on
        // arm64 can leave that snap one float ulp away from the exact value.
        const float restoredGain = p.apvts.getRawParameterValue (pid::outGain)->load();
        const bool selected = p.currentComparison() == 0 && std::abs (restoredGain + 6.0f) < 0.01f;
        check (idleReady && drySeen && settled && maxStep < 0.024f && selected,
               "A/B playback uses a continuous ramp through aligned dry",
               String (maxStep, 6) + " maximum adjacent sample step, gain " + String (restoredGain, 4)
                   + " dB, ready " + String ((int) idleReady) + ", dry " + String ((int) drySeen)
                   + ", settled " + String ((int) settled) + ", selected " + String ((int) selected));
    }

    {
        constexpr int rate = 48000, count = 96000;
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, classic);
        setP (p, pid::outGain, 8);
        p.prepareToPlay (rate, 256);
        p.setAuditionMatch (true);
        const auto input = sine (count, rate, 1000, 0.08f);
        const auto output = run (p, input, 256);
        const float delta = rmsDb (output, count / 2, count / 2) - rmsDb (input, count / 2, count / 2);
        check (std::abs (delta) < 0.10f && std::abs (p.getAuditionGainDb() + 8.0f) < 0.05f,
               "Comparison gain match measures output trim", String (delta, 4) + " dB residual");
    }
}

static void characterChecks()
{
    OTTerProcessor p;
    auto value = [&p] (const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
    setP (p, pid::mode, classic);
    setP (p, pid::mix, 42);
    setP (p, pid::clipRate, 2);
    p.applyCharacter (1);
    const bool clean = value (pid::guard) == 1 && value (pid::maxUp) == 12 && value (pid::mode) == classic
                    && value (pid::mix) == 42 && value (pid::clipRate) == 2;
    p.applyCharacter (2);
    const bool punch = value (pid::guard) == 0 && value (pid::punch) == 60 && value (pid::subAmount) == 25;
    p.applyCharacter (3);
    const bool cooked = value (pid::depth) == 100 && value (pid::subAmount) == 0;
    p.applyCharacter (0);
    check (clean && punch && cooked && value (pid::punch) == 0 && value (pid::subAmount) == 0
               && value (pid::mode) == classic && value (pid::mix) == 42 && value (pid::clipRate) == 2,
           "Character starting points restore dynamics and preserve routing",
           "four configurations, Classic disables extras");
}

static void diagnosticTapChecks()
{
    OTTerProcessor p;
    neutral (p);
    setP (p, pid::mode, classic);
    setP (p, pid::outGain, -6);
    p.prepareToPlay (48000, 127);
    const auto input = sine (32000, 48000, 500.0, 0.25f);
    const auto processed = run (p, input, 32000);
    const auto inPeak = p.meters.in.exchange (-120.0f);
    const auto outPeak = p.meters.out.exchange (-120.0f);
    check (p.preparedSampleRate.load() == 48000 && p.lastHostBlock.load() == 32000 && std::abs (inPeak + 12.0412f) < 0.01f
               && std::abs (outPeak - Decibels::gainToDecibels (processed.getMagnitude (0, 32000))) < 0.01f,
           "Lab peak taps and host callback size reflect actual processing",
           String (inPeak, 3) + " dBFS input, " + String (outPeak, 3) + " dBFS output");
}

static void outputLimiterChecks()
{
    using Limit = otter::OutputLimiter;
    {
        Limit limiter;
        limiter.prepare (48000.0);
        const int delay = Limit::delaySamples (48000.0);
        bool accurate = true;
        float beforePeak = 1.0f;
        for (int i = 0; i < delay * 5; ++i)
        {
            const float x = i == delay * 2 ? 2.0f : 0.25f;
            const auto out = limiter.process ({ x, x * 0.5f, x, x * 0.5f, 0.0f, 0.0f, true, false },
                                              0.5f, Limit::lookahead);
            if (i < delay) accurate &= out.monitorL == 0.0f;
            if (i >= delay) accurate &= std::abs (out.monitorL) <= 0.500001f
                                      && std::abs (out.monitorR - 0.5f * out.monitorL) < 1.0e-6f;
            if (i == delay * 3 - 1) beforePeak = out.monitorL;
            if (i == delay * 3) accurate &= std::abs (out.monitorL - 0.5f) < 1.0e-6f;
        }
        check (accurate && beforePeak < 0.08f && beforePeak > 0.06f,
               "lookahead limiter anticipates an isolated peak and preserves stereo balance",
               "previous sample " + String (beforePeak, 6) + ", expected near 0.0625");
    }

    constexpr int size = 18000;
    bool aligned = true, ceilings = true;
    float maxDeltaError = 0.0f;
    for (double rate : { 48000.0, 96000.0 })
        for (int mode : { (int) classic, (int) linearLite, (int) linearHQ })
            for (int clipRate : { 0, 1 })
            {
                const int delay = (mode == classic ? 0 : (tapsForMode (mode, rate) - 1) / 2)
                                + (clipRate > 0 ? Clipper::latency : 0) + Limit::delaySamples (rate);
                const auto input = sine (size, rate, 1000.0, 0.7f);
                auto render = [&] (int limiter, int path)
                {
                    OTTerProcessor p;
                    neutral (p);
                    setP (p, pid::outGain, 8.0f);
                    setP (p, pid::mode, (float) mode);
                    setP (p, pid::clipRate, (float) clipRate);
                    setP (p, pid::clip, clipRate > 0 ? 1.0f : 0.0f);
                    setP (p, pid::outputLimitMode, (float) limiter);
                    setP (p, pid::outputLimitCeiling, -6.0f);
                    setP (p, pid::mix, path == 1 ? 0.0f : path == 4 || path == 5 ? 78.0f : 100.0f);
                    setP (p, pid::bypass, path == 2 ? 1.0f : 0.0f);
                    setP (p, pid::delta, path == 4 ? 1.0f : 0.0f);
                    p.prepareToPlay (rate, 137);
                    aligned &= p.getLatencySamples() == delay - (limiter == Limit::lookahead ? 0 : Limit::delaySamples (rate));
                    if (path != 3) return run (p, input, 137);
                    AudioBuffer<float> out (input);
                    MidiBuffer midi;
                    for (int i = 0; i < size; i += 137)
                    {
                        AudioBuffer<float> view (out.getArrayOfWritePointers(), 2, i, jmin (137, size - i));
                        p.processBlockBypassed (view, midi);
                    }
                    return out;
                };
                const auto limited = render (Limit::lookahead, 0);
                const auto instant = render (Limit::instant, 0);
                const float ceiling = Decibels::decibelsToGain (-6.0f);
                for (auto* audio : { &limited, &instant })
                {
                    const float peak = audio->getMagnitude (0, size);
                    ceilings &= peak <= ceiling + 1.0e-6f && peak >= 0.9f * ceiling;
                }
                for (int path : { 1, 2, 3 })
                {
                    const auto dry = render (Limit::lookahead, path);
                    for (int i = 0; i < size; ++i)
                        aligned &= dry.getSample (0, i) == (i < delay ? 0.0f : input.getSample (0, i - delay));
                }
                const auto delta = render (Limit::lookahead, 4);
                const auto mixed = render (Limit::lookahead, 5);
                // The linear modes' neutral reference is the original.
                if (mode != classic)
                    for (int i = delay + 4096; i < size; ++i)
                        maxDeltaError = jmax (maxDeltaError, std::abs (delta.getSample (0, i)
                            - (mixed.getSample (0, i) - input.getSample (0, i - delay))));
            }
    check (ceilings, "output limiter enforces sample ceiling in Instant and Lookahead",
           "-6 dBFS across crossover and clip latency modes");
    check (aligned, "limiter lookahead preserves original dry and both bypass paths",
           "48 and 96 kHz across Classic, Lite, HQ and 1x/2x Clip");
    check (maxDeltaError < 2.0e-6f, "limiter contribution is present in Mix-weighted Delta",
           "maximum difference " + String (maxDeltaError, 9));

    OTTerProcessor saved, loaded;
    setP (saved, pid::outputLimitMode, (float) Limit::lookahead);
    setP (saved, pid::outputLimitCeiling, -4.5f);
    MemoryBlock state;
    saved.getStateInformation (state);
    loaded.setStateInformation (state.getData(), (int) state.getSize());
    const float savedCeiling = loaded.apvts.getRawParameterValue (pid::outputLimitCeiling)->load();
    check (loaded.apvts.getRawParameterValue (pid::outputLimitMode)->load() == (float) Limit::lookahead
               && std::abs (savedCeiling + 4.5f) < 0.01f,
           "limiter state survives project recall", "Lookahead at -4.5 dBFS");
}

static void firSlopeChecks()
{
    constexpr int block = 137;
    constexpr float impulseGain = 0.25f;
    constexpr float lowEdge = 220.0f, highEdge = 2500.0f;
    const auto configure = [&](OTTerProcessor& p, int mode, int profile)
    {
        neutral (p);
        setP (p, pid::mode, (float) mode);
        setP (p, pid::firSlope, (float) profile);
        setP (p, pid::xlow, lowEdge);
        setP (p, pid::xhigh, highEdge);
    };

    for (double rate : { 48000.0, 96000.0 })
        for (int mode : { (int) linearLite, (int) linearHQ })
        {
            const int taps = tapsForMode (mode, rate), delay = (taps - 1) / 2;
            AudioBuffer<float> impulse (2, taps + block);
            impulse.clear();
            impulse.setSample (0, 0, impulseGain);
            impulse.setSample (1, 0, -impulseGain);
            bool aligned = true;
            float reconstructionError = 0.0f, symmetryError = 0.0f, defaultError = 0.0f;
            double widths[2][3] {}, stopDb[2][3] {};
            for (int profile = 0; profile < 3; ++profile)
            {
                OTTerProcessor sum;
                configure (sum, mode, profile);
                sum.prepareToPlay (rate, block);
                aligned &= sum.getLatencySamples() == delay;
                auto full = run (sum, impulse, block);
                for (int i = 0; i < impulse.getNumSamples(); ++i)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const float expected = i == delay ? impulse.getSample (ch, 0) : 0.0f;
                        reconstructionError = jmax (reconstructionError, std::abs (full.getSample (ch, i) - expected));
                    }

                for (int edge = 0; edge < 2; ++edge)
                {
                    OTTerProcessor solo;
                    configure (solo, mode, profile);
                    setP (solo, bandId (edge == 0 ? 0 : 2, pid::solo), 1.0f);
                    solo.prepareToPlay (rate, block);
                    const auto output = run (solo, impulse, block);
                    const float cutoff = edge == 0 ? lowEdge : highEdge;
                    const auto* kernel = output.getReadPointer (0);
                    const auto lowPass = [&](double frequency)
                    {
                        const double theta = 2.0 * kPi * frequency / rate;
                        double response = 0.0;
                        for (int i = 0; i < taps; ++i)
                            response += (double) kernel[i] * std::cos (theta * (double) (i - delay));
                        response /= impulseGain;
                        return edge == 0 ? response : 1.0 - response;
                    };
                    const auto crossing = [&](double amplitude)
                    {
                        double lo = cutoff - 180.0, hi = cutoff + 180.0;
                        for (int step = 0; step < 15; ++step)
                        {
                            const double mid = 0.5 * (lo + hi);
                            if (lowPass (mid) > amplitude) lo = mid;
                            else hi = mid;
                        }
                        return 0.5 * (lo + hi);
                    };
                    widths[edge][profile] = crossing (0.1) - crossing (0.9);
                    const double stopMagnitude = std::abs (lowPass (cutoff + 4.0 * rate / taps));
                    stopDb[edge][profile] = 20.0 * std::log10 (std::max (stopMagnitude, 1.0e-12));
                    for (int i = 0; i < delay; ++i)
                        symmetryError = jmax (symmetryError, std::abs (kernel[i] - kernel[2 * delay - i]));

                    if (profile == 0)
                    {
                        const auto expected = designLowpass (rate, cutoff, taps);
                        for (int i = 0; i < taps; ++i)
                        {
                            const float target = edge == 0 ? expected[(size_t) i]
                                : (i == delay ? 1.0f : 0.0f) - expected[(size_t) i];
                            defaultError = jmax (defaultError, std::abs (kernel[i] / impulseGain - target));
                        }
                    }
                }
            }
            const auto context = String (mode == linearLite ? "Lite " : "HQ ") + String (rate / 1000.0, 0) + " kHz";
            for (int edge = 0; edge < 2; ++edge)
            {
                const auto* width = widths[edge];
                const auto* stop = stopDb[edge];
                check (width[1] > 0.0 && width[1] < width[0] * 0.9 && width[2] > width[0] * 1.08,
                       "FIR transition widths " + context + (edge == 0 ? " LOW" : " HIGH"),
                       "narrow/original/wide " + String (width[1], 2) + "/" + String (width[0], 2) + "/"
                         + String (width[2], 2) + " Hz, stop probe " + String (stop[1], 1) + "/"
                         + String (stop[0], 1) + "/" + String (stop[2], 1) + " dB");
            }
            check (aligned && reconstructionError < 2.0e-7f && symmetryError < 2.0e-7f && defaultError < 2.0e-6f,
                   "FIR profiles preserve latency and linear-phase reconstruction " + context,
                   "all profiles active, original kernel compared with prior coefficients");
        }

    {
        constexpr double rate = 48000.0;
        const auto input = sine (24000, rate, lowEdge + 17.0, 0.12f);
        auto setup = [&](OTTerProcessor& p, int shape)
        {
            configure (p, linearHQ, shape);
            setP (p, bandId (0, pid::solo), 1.0f);
            p.prepareToPlay (rate, block);
        };
        OTTerProcessor live, fresh;
        setup (live, 0);
        setup (fresh, 2);
        const auto before = run (live, input, block);
        setP (live, pid::firSlope, 2.0f);
        live.rebuildCrossoverNow();
        const auto after = run (live, input, block);
        const auto wide = run (fresh, input, block);
        const float changed = rmsDb (after, 12000, 12000) - rmsDb (before, 12000, 12000);
        float error = 0.0f;
        // The retiring bank has faded out by the settled observation window.
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 12000; i < 24000; ++i)
                error = jmax (error, std::abs (after.getSample (ch, i) - wide.getSample (ch, i)));
        check (changed > 1.0f && error < 3.0e-6f && live.getLatencySamples() == fresh.getLatencySamples(),
               "live FIR transition selection publishes a new bank", String (changed, 2) + " dB at crossover shoulder");
    }

    {
        constexpr double rate = 48000.0;
        const auto input = noise (12000, 0.1f, 982);
        auto render = [&](int shape)
        {
            OTTerProcessor p;
            configure (p, classic, shape);
            p.prepareToPlay (rate, block);
            return run (p, input, block);
        };
        check (bitwiseEqual (render (1), render (2)),
               "FIR transition choice leaves Classic crossover unchanged", "bit-exact output");
    }
}

static void cleanSplitChecks()
{
    constexpr int block = 137;
    float nullError = 0.0f;
    bool noAddedLatency = true;
    for (double rate : { 44100.0, 48000.0, 96000.0 })
        for (bool midSide : { false, true })
        {
            OTTerProcessor p;
            neutral (p);
            setP (p, pid::mode, (float) classic);
            setP (p, pid::ms, midSide ? 1.0f : 0.0f);
            setP (p, pid::cleanSplit, 1.0f);
            p.prepareToPlay (rate, block);
            noAddedLatency &= p.getLatencySamples() == 0;
            const auto input = noise (12000, 0.12f, 924);
            const auto output = run (p, input, block);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < input.getNumSamples(); ++i)
                    nullError = jmax (nullError, std::abs (output.getSample (ch, i) - input.getSample (ch, i)));
        }
    check (noAddedLatency && nullError < 2.0e-7f,
           "neutral Clean split reconstructs stereo and M/S at zero latency",
           "44.1/48/96 kHz, max difference " + String (nullError, 9));

    constexpr double rate = 48000.0;
    const auto soloLevel = [&](int band, double frequency)
    {
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, (float) classic);
        setP (p, pid::cleanSplit, 1.0f);
        setP (p, bandId (band, pid::solo), 1.0f);
        p.prepareToPlay (rate, block);
        const auto input = sine (19200, rate, frequency, 0.2f);
        return rmsDb (run (p, input, block), 9600, 9600) - rmsDb (input, 9600, 9600);
    };
    const float low = soloLevel (0, 30), mid = soloLevel (1, 470), high = soloLevel (2, 9000);
    check (low > -1.0f && mid > -1.0f && high > -1.0f
               && low - soloLevel (1, 30) > 8.0f && mid - soloLevel (0, 470) > 10.0f
               && high - soloLevel (1, 9000) > 10.0f,
           "Clean retains band separation",
           "main-band response " + String (low, 2) + "/" + String (mid, 2) + "/" + String (high, 2) + " dB");

    bool aligned = true;
    float maxDelta = 0.0f, maxStep = 0.0f;
    for (int clipRate : { 0, 2 })
    {
        OTTerProcessor delta, normal;
        for (auto* p : { &delta, &normal })
        {
            neutral (*p);
            setP (*p, pid::mode, (float) classic);
            setP (*p, pid::clipRate, (float) clipRate);
            setP (*p, pid::outputLimitMode, (float) OutputLimiter::lookahead);
            setP (*p, pid::mix, 64.0f);
            setP (*p, pid::phasematch, 1.0f);
            setP (*p, pid::delta, p == &delta ? 1.0f : 0.0f);
            p->prepareToPlay (rate, block);
            aligned &= p->getLatencySamples() == OutputLimiter::delaySamples (rate)
                         + (clipRate > 0 ? Clipper::latency : 0);
        }
        constexpr int length = block * 96;
        auto input = sine (length, rate, 220.0, 0.1f);
        auto dry = AudioBuffer<float> (input), difference = AudioBuffer<float> (input);
        MidiBuffer midi;
        for (int offset = 0; offset < length; offset += block)
        {
            const int index = offset / block;
            for (auto* p : { &normal, &delta })
            {
                if (index == 20 || index == 65)
                    setP (*p, pid::cleanSplit, index == 20 ? 1.0f : 0.0f);
                // Sweep the two complementary filters only when fully Clean.
                if (index >= 40 && index < 49)
                {
                    setP (*p, pid::xlow, (float) (88 + (index - 39) * 24));
                    setP (*p, pid::xhigh, (float) (2500 + (index - 39) * 240));
                }
                auto& destination = p == &delta ? difference : dry;
                AudioBuffer<float> view (destination.getArrayOfWritePointers(), 2, offset, block);
                p->processBlock (view, midi);
            }
        }
        // Check the blend where crossover coefficients are fixed. During the
        // Clean-only sweep, the complementary split should also null.
        maxDelta = jmax (maxDelta, difference.getMagnitude (0, length));
        for (int i = block * 10; i < length; ++i)
            maxStep = jmax (maxStep, std::abs (dry.getSample (0, i) - dry.getSample (0, i - 1)));
    }
    check (aligned && maxDelta < 2.0e-6f && maxStep < 0.012f,
           "Clean toggles smoothly and keeps Mix and Delta aligned",
           "1x/4x clip and limiter delay, max Delta " + String (maxDelta, 9)
               + ", max sample step " + String (maxStep, 6));

    OTTerProcessor p;
    auto old = p.apvts.copyState();
    old.removeChild (old.getChildWithProperty ("id", pid::cleanSplit), nullptr);
    MemoryBlock prior, saved;
    AudioProcessor::copyXmlToBinary (*old.createXml(), prior);
    setP (p, pid::cleanSplit, 1.0f);
    p.getStateInformation (saved);
    p.setStateInformation (prior.getData(), (int) prior.getSize());
    const bool reset = p.apvts.getRawParameterValue (pid::cleanSplit)->load() == 0.0f;
    p.setStateInformation (saved.getData(), (int) saved.getSize());
    check (reset && p.apvts.getRawParameterValue (pid::cleanSplit)->load() == 1.0f,
           "Clean preference preserves project compatibility", "missing switch defaults to Classic");
}

static void dynamicsLookaheadChecks()
{
    constexpr int rate = 48000, block = 137, length = 12000, onset = 4800, delay = 144;
    constexpr int measurement = 144;
    auto burst = sine (length, rate, 1000, 0.6f);
    burst.clear (0, onset);

    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        OTTerProcessor fixed, advance;
        for (auto* p : { &fixed, &advance })
        {
            setP (*p, pid::mode, classic);
            setP (*p, pid::engine, (float) engine);
            setP (*p, pid::upward, 0);
            setP (*p, bandId (1, pid::solo), 1);
            setP (*p, bandId (1, pid::thrDown), -40);
            setP (*p, bandId (1, pid::attack), 3);
            setP (*p, pid::dynamicsLookahead, p == &advance ? 1.0f : 0.0f);
            p->prepareToPlay (rate, block);
        }
        const auto uncompressedOnset = run (fixed, burst, block);
        const auto anticipatedOnset = run (advance, burst, block);
        const auto reduction = rmsDb (uncompressedOnset, onset, measurement)
                               - rmsDb (anticipatedOnset, onset + delay, measurement);
        check (fixed.getLatencySamples() == 0 && advance.getLatencySamples() == delay
                   && anticipatedOnset.getMagnitude (0, onset + delay) == 0.0f && reduction > 0.5f,
               "dynamics lookahead anticipates a tone burst in both engines",
               String (engine) + ", " + String (reduction, 2) + " dB lower first 3 ms");
    }

    const auto impulse = [&]
    {
        AudioBuffer<float> x (2, length);
        x.clear();
        x.setSample (0, onset, 0.0625f);
        x.setSample (1, onset, -0.125f);
        return x;
    }();
    constexpr int expectedDelay = 2047 + 32 + 144 + delay;
    bool aligned = true;
    for (int route = 0; route < 4; ++route)
    {
        OTTerProcessor p;
        setP (p, pid::mode, linearHQ);
        setP (p, pid::clipRate, 1);
        setP (p, pid::outputLimitMode, (float) OutputLimiter::lookahead);
        setP (p, pid::dynamicsLookahead, 1);
        if (route == 0) setP (p, pid::mix, 0);
        if (route == 1) setP (p, pid::bypass, 1);
        if (route == 3)
        {
            neutral (p);
            setP (p, pid::delta, 1);
        }
        p.prepareToPlay (rate, block);
        AudioBuffer<float> output (impulse);
        MidiBuffer midi;
        for (int pos = 0; pos < length; pos += block)
        {
            AudioBuffer<float> view (output.getArrayOfWritePointers(), 2, pos, jmin (block, length - pos));
            if (route == 2) p.processBlockBypassed (view, midi);
            else p.processBlock (view, midi);
        }
        aligned &= p.getLatencySamples() == expectedDelay;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < length; ++i)
            {
                const float expected = i == onset + expectedDelay ? impulse.getSample (ch, onset) : 0.0f;
                aligned &= route == 3 ? std::abs (output.getSample (ch, i)) < 1.0e-5f
                                      : output.getSample (ch, i) == expected;
            }
    }
    check (aligned, "dynamics lookahead composes latency across routes",
           String (expectedDelay) + " samples for Mix 0%, both bypass paths and neutral Delta");
}

static void clipCurveChecks()
{
    using otter::Clipper;
    const auto x = sine (24000, 48000, 700.0, 0.75f);
    auto render = [&x] (int curve, bool active)
    {
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, classic);
        setP (p, pid::clip, active ? 1.0f : 0.0f);
        setP (p, pid::clipCurve, (float) curve);
        setP (p, pid::outGain, 4);
        p.prepareToPlay (48000, 256);
        return run (p, x);
    };
    const auto off = render (0, false);
    check (bitwiseEqual (off, render (1, false)) && bitwiseEqual (off, render (2, false)),
           "Clip curve selection is inert while Clip is off", "whole processor");
    const auto soft = render (0, true), hard = render (1, true), saturation = render (2, true);
    check (hard.getMagnitude (0, 24000) == 1.0f
               && soft.getMagnitude (0, 24000) <= 1.0f && saturation.getMagnitude (0, 24000) < 0.95f
               && ! bitwiseEqual (hard, soft) && ! bitwiseEqual (soft, saturation),
           "Soft, Hard and Saturation clip curves have distinct bounded responses", "driven 700 Hz");
}

static void adaptiveGuardChecks()
{
    Protection guard;
    guard.prepare (48000);
    guard.guard.setCurrentAndTargetValue (1);
    guard.floorDb.setCurrentAndTargetValue (-80);
    guard.rangeDb.setCurrentAndTargetValue (15);
    guard.capDb.setCurrentAndTargetValue (30);
    guard.adaptiveGuard.setCurrentAndTargetValue (1);
    float off = guard.lift (12, -75);
    for (int i = 0; i < 200; ++i) guard.observeFloor (-30, 480);
    const bool programUnchanged = guard.learnedOffset == 0;
    for (int i = 0; i < 500; ++i) guard.observeFloor (-75, 480);
    const float on = guard.lift (12, -75);
    const float learned = guard.learnedOffset;
    for (int i = 0; i < 300; ++i) guard.observeFloor (-120, 480);
    const bool silenceHolds = guard.learnedOffset == learned;
    guard.adaptiveGuard.setCurrentAndTargetValue (0);
    guard.observeFloor (-75, 480);
    check (programUnchanged && silenceHolds && on == 0 && learned > 7.5f
               && guard.lift (12, -75) == off,
           "Adaptive Noise Guard follows sustained quiet noise only",
           String (learned, 3) + " dB floor rise, " + String (off, 3) + " dB to " + String (on, 3) + " dB boost");
}

static void staticFit137Checks()
{
    using namespace otter;
    constexpr double rate = 48000.0;
    constexpr int frames = 48000, block = 128;
    const auto input = sine (frames, rate, 470.0, Decibels::decibelsToGain (-75.0f));
    auto render = [&] (int engine, bool fit, bool depthZero)
    {
        OTTerProcessor p;
        setP (p, pid::mode, (float) classic);
        setP (p, pid::engine, (float) engine);
        setP (p, pid::staticFit137, fit ? 1.0f : 0.0f);
        setP (p, pid::depth, depthZero ? 0.0f : 100.0f);
        setP (p, bandId (1, pid::solo), 1.0f);
        p.prepareToPlay (rate, block);
        return run (p, input, block);
    };
    const auto base = render (ottModel, false, false), fitted = render (ottModel, true, false);
    const auto change = rmsDb (fitted, frames / 2, frames / 2) - rmsDb (base, frames / 2, frames / 2);
    check (change < -0.18f && change > -0.65f
               && bitwiseEqual (render (ottModel, false, true), render (ottModel, true, true))
               && bitwiseEqual (render (legacyV1, false, false), render (legacyV1, true, false)),
           "OTT 1.37 static fit is opt-in and strength dependent", String (change, 3) + " dB change at -75 dBFS");
}

#if defined(_WIN32) && defined(_MSC_VER) && defined(_DEBUG)
namespace
{
struct HeapCalls
{
    int allocations = 0, reallocations = 0, frees = 0;
    bool empty() const noexcept { return allocations == 0 && reallocations == 0 && frees == 0; }
    String describe() const
    {
        return String (allocations) + " allocations, " + String (reallocations)
             + " reallocations, " + String (frees) + " frees";
    }
};

thread_local HeapCalls* measuringHeap = nullptr;
std::atomic<_CRT_ALLOC_HOOK> previousHeapHook { nullptr };

int __cdecl countHeapCall (int kind, void* block, size_t size, int use, long request,
                            const unsigned char* file, int line)
{
    if (auto* calls = measuringHeap)
    {
        if (kind == _HOOK_ALLOC) ++calls->allocations;
        if (kind == _HOOK_REALLOC) ++calls->reallocations;
        if (kind == _HOOK_FREE) ++calls->frees;
    }
    if (auto hook = previousHeapHook.load (std::memory_order_relaxed))
        return hook (kind, block, size, use, request, file, line);
    return 1;
}

struct HeapHook
{
    HeapHook()
    {
        previousHeapHook.store (_CrtGetAllocHook(), std::memory_order_relaxed);
        _CrtSetAllocHook (&countHeapCall);
    }
    ~HeapHook() { _CrtSetAllocHook (previousHeapHook.load (std::memory_order_relaxed)); }
};

template <typename Callback>
HeapCalls countHeapCalls (Callback&& callback)
{
    HeapCalls calls;
    const ScopedValueSetter<HeapCalls*> scope (measuringHeap, &calls);
    callback();
    return calls;
}
}

static int heapChecks()
{
    const HeapHook hook;
    // Volatile function pointers keep the positive controls observable even if
    // the test configuration enables optimisation with the Debug CRT.
    const auto cCalls = countHeapCalls ([]
    {
        auto* volatile allocate = &std::malloc;
        auto* volatile resize = &std::realloc;
        auto* volatile release = &std::free;
        if (auto* memory = allocate (32))
        {
            if (auto* resized = resize (memory, 2048)) memory = resized;
            release (memory);
        }
    });
    const auto cppCalls = countHeapCalls ([]
    {
        void* (*volatile allocate) (size_t) = &::operator new;
        void (*volatile release) (void*) noexcept = &::operator delete;
        release (allocate (64));
    });
    check (cCalls.allocations > 0 && cCalls.reallocations > 0 && cCalls.frees > 0,
           "instrumentation detects malloc/realloc/free", cCalls.describe());
    check (cppCalls.allocations > 0 && cppCalls.frees > 0,
           "instrumentation detects new/delete", cppCalls.describe());
    if (failures != 0) return 1;

    constexpr int preparedBlock = 257;
    constexpr double rate = 48000.0;
    for (int mode : { (int) linearHQ, (int) linearLite, (int) classic })
    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        OTTerProcessor p;
        const auto channels = engine == ottModel ? AudioChannelSet::stereo() : AudioChannelSet::mono();
        auto layout = p.getBusesLayout();
        layout.inputBuses.set (0, channels);
        layout.outputBuses.set (0, channels);
        layout.inputBuses.set (1, mode == linearLite ? AudioChannelSet::disabled() : channels);
        const auto label = String ("mode ") + String (mode) + ", engine " + String (engine);
        if (! p.setBusesLayout (layout))
        {
            check (false, "heap-check layout accepted", label);
            continue;
        }

        setP (p, pid::mode, (float) mode);
        setP (p, pid::engine, (float) engine);
        setP (p, pid::externalSidechain, 1.0f);
        setP (p, pid::clip, 1.0f);
        setP (p, pid::clipRate, 3.0f);
        setP (p, pid::outputLimitMode, (float) OutputLimiter::lookahead);
        setP (p, pid::dynamicsLookahead, 1.0f);
        setP (p, pid::cleanSplit, 1.0f);
        setP (p, pid::guard, 1.0f);
        setP (p, pid::punch, 50.0f);
        setP (p, pid::autoGain, 1.0f);
        p.prepareToPlay (rate, preparedBlock);

        const int bufferChannels = p.getTotalNumInputChannels();
        const auto signal = noise (8193, 0.1f, 27);
        MidiBuffer midi;
        auto testBlock = [&] (int frames, bool bypassed, const char* stage)
        {
            AudioBuffer<float> block (bufferChannels, frames);
            for (int ch = 0; ch < bufferChannels; ++ch) block.copyFrom (ch, 0, signal, ch % 2, 0, frames);
            const auto calls = countHeapCalls ([&]
            {
                if (bypassed) p.processBlockBypassed (block, midi);
                else p.processBlock (block, midi);
            });
            check (calls.empty(), String ("Debug CRT heap during ") + stage, label + ", " + calls.describe());
        };

        testBlock (1, false, "first callback");
        testBlock (113, false, "non-power-of-two callback");
        testBlock (4097, false, "oversized callback");
        if (mode != classic)
        {
            setP (p, pid::xlow, 155.0f);
            const auto design = countHeapCalls ([&] { p.rebuildCrossoverNow(); });
            check (design.allocations > 0, "offline FIR preparation exercises the Debug CRT hook", label);
            // 8193 frames span 4094 samples of HQ warmup and the 50 ms fade at 48 kHz.
            testBlock (8193, false, "live FIR bank transition");
            if (engine == ottModel)
            {
                setP (p, pid::instances, (float) maxInstances);
                setP (p, pid::firHighGuard, 0.0f);
                testBlock (1024, false, "20-stage FIR guard fade out");
                setP (p, pid::firHighGuard, 1.0f);
                testBlock (1024, false, "20-stage FIR guard fade in");
            }
        }
        setP (p, pid::mode, (float) (mode == classic ? linearHQ : classic));
        setP (p, pid::clipRate, 0.0f);
        setP (p, pid::dynamicsLookahead, 0.0f);
        p.updateReportedLatency();
        testBlock (257, false, "mode and latency-path change");
        testBlock (1025, true, "host bypass callback");
    }

    std::cout << (failures == 0 ? "ALL PASSED" : String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
#endif

int main (int argc, char** argv)
{
    ScopedJuceInitialiser_GUI init;
    if (argc == 2 && String (argv[1]) == "--heap-check")
    {
#if defined(_WIN32) && defined(_MSC_VER) && defined(_DEBUG)
        return heapChecks();
#else
        std::cerr << "--heap-check requires a Windows MSVC Debug build." << std::endl;
        return 2;
#endif
    }
    if (argc == 2 && String (argv[1]) == "--fir-slopes")
    {
        firSlopeChecks();
        std::cout << (failures == 0 ? "ALL PASSED" : String (failures) + " FAILED") << std::endl;
        return failures == 0 ? 0 : 1;
    }
    if (argc >= 2 && String (argv[1]) == "--sub-report")
        return subProtectReport (argc > 2 ? String (argv[2]) : String());

    if (argc >= 2 && String (argv[1]) == "--bench-case")
    {
        const BenchmarkCase cases[] {
            { "classic", classic }, { "lite", linearLite }, { "hq", linearHQ },
            { "clean", classic, pid::cleanSplit, 1.0f }, { "ms", classic, pid::ms, 1.0f },
            { "guard", classic, pid::guard, 1.0f }, { "punch", classic, pid::punch, 50.0f },
            { "adaptive", classic, pid::adaptiveRelease, 60.0f },
        };
        if (argc == 6)
        {
            const String rate (argv[3]), block (argv[4]), count (argv[5]);
            if ((rate == "48000" || rate == "96000")
                && (block == "64" || block == "256" || block == "1024")
                && (count == "1" || count == "4" || count == "8"))
                for (const auto& testCase : cases)
                    if (String (argv[2]) == testCase.name)
                        return runBenchmark (false, false, &testCase,
                                             rate.getIntValue(), block.getIntValue(), count.getIntValue());
        }
        std::cerr << "Usage: OTTerTests --bench-case <classic|lite|hq|clean|ms|guard|punch|adaptive>"
                     " <48000|96000> <64|256|1024> <1|4|8>\n";
        return 2;
    }
    if (argc == 2 && String (argv[1]) == "--bench")
        return runBenchmark();
    if (argc >= 2 && String (argv[1]) == "--bench-multi")
    {
        if (argc == 2)
            return runBenchmark (true);
        if (argc == 3 && String (argv[2]) == "--protected")
            return runBenchmark (true, true);
        std::cerr << "Usage: OTTerTests --bench-multi [--protected]\n";
        return 2;
    }

    if (argc >= 5 && String (argv[1]) == "--svg")
    {
        StringArray a;
        for (int i = 2; i < argc; ++i) a.add (argv[i]);
        return renderSvgs (a);
    }
    if (argc >= 3 && String (argv[1]) == "--shot")
    {
        bool nerd = false, hover = false;
        String updateTag;
        float sc = 0.0f;
        int page = 1;
        for (int i = 3; i < argc; ++i)
        {
            if (String (argv[i]) == "--page" && i + 1 < argc) page = String (argv[++i]).getIntValue();
            if (String (argv[i]) == "--nerd") nerd = true;
            if (String (argv[i]) == "--update" && i + 1 < argc) updateTag = argv[++i];
            if (String (argv[i]) == "--hover") hover = true;
            if (String (argv[i]) == "--scale" && i + 1 < argc) sc = String (argv[++i]).getFloatValue();
        }
        return screenshot (argv[2], nerd, sc, page, updateTag, hover);
    }
    if (argc == 2 && String (argv[1]) == "--check-release")
    {
        ReleaseCheck::checkOnce();
        const auto start = Time::getMillisecondCounterHiRes();
        while (ReleaseCheck::getResult().state == ReleaseCheck::State::checking
               && Time::getMillisecondCounterHiRes() - start < 10000.0)
            MessageManager::getInstance()->runDispatchLoopUntil (30);
        const auto result = ReleaseCheck::getResult();
        if (result.state == ReleaseCheck::State::noPublicRelease)
            std::cout << "No public release on GitHub." << std::endl;
        else if (result.state == ReleaseCheck::State::updateAvailable || result.state == ReleaseCheck::State::upToDate)
            std::cout << "Latest stable version " << result.version << std::endl;
        else
        {
            std::cerr << "Release check unavailable." << std::endl;
            return 1;
        }
        return 0;
    }
    if (argc == 3 && String (argv[1]) == "--validate-vst")
        return vsott::validateBuiltVst (argv[2]);
    if (argc >= 4 && String (argv[1]) == "--vs-ott")
    {
        StringArray arguments;
        for (int i = 2; i < argc; ++i) arguments.add (argv[i]);
        return vsott::run (arguments);
    }

    if (argc == 2 && String (argv[1]) == "--crossover")
    {
        crossoverChecks();
        std::cout << (failures == 0 ? "ALL PASSED" : String (failures) + " FAILED") << std::endl;
        return failures == 0 ? 0 : 1;
    }

    const double sr = 48000.0;
    const int len = (int) sr * 2;

    OTTerProcessor p;
    p.prepareToPlay (sr, 512);

    std::cout << "OTTer DSP checks @ 48 kHz" << std::endl;

    // Meter contributions are measured from the gain computer used by audio.
    {
        ottmodel::Band::Settings s;
        s.ups = 1.0f; s.dns = 1.0f; s.makeupDb = 0.0f;
        float level, up = 0.0f, down = 0.0f;
        const float applied = ottmodel::Band::gainDb (0, 1.0e-8f, s, level, &up, &down);
        check (up > 0.0f && std::abs (applied - (up - down)) < 0.001f,
               "model upward meter follows applied gain", String (up));
        up = down = 0.0f;
        const float loud = ottmodel::Band::gainDb (0, 1.0f, s, level, &up, &down);
        check (down > 0.0f && std::abs (loud - (up - down)) < 0.001f,
               "model downward meter includes gain floor", String (down));
        s.ups = s.dns = 0.0f; up = down = 0.0f;
        ottmodel::Band::gainDb (0, 1.0e-8f, s, level, &up, &down);
        check (up == 0.0f && down == 0.0f, "disabled model branches meter zero", String (up + down));
    }

    // 1. Neutral settings null against the delayed input -----------------------
    for (int mode : { (int) linearHQ, (int) linearLite })
    for (int engine : { (int) ottModel, (int) legacyV1 })
    {
        resetAll (p);
        neutral (p);
        setP (p, pid::engine, (float) engine);
        if (engine == legacyV1) setP (p, pid::depth, 100.0f); // 1.0: up/down 0 alone is neutral
        setP (p, pid::mode, (float) mode);
        p.updateReportedLatency();
        warmUp (p);
        const int lat = p.getLatencySamples();
        const auto in = noise (len, 0.1f);
        const auto out = run (p, in);
        const float err = nullDb (in, out, lat);
        check (lat == (tapsForMode (mode, sr) - 1) / 2, String ("latency reported, mode ") + String (mode), String (lat) + " samples");
        check (err < -100.0f, String ("neutral null test, mode ") + String (mode) + (engine == legacyV1 ? ", legacy" : ", model"),
               String (err, 1) + " dB");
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

    // 9. Latency: the reported latency is the real one, per mode and sample rate,
    //    with a block size that is not a power of two.
    {
        String detail;
        bool ok = true;
        for (double rate : { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 })
            for (int mode : { (int) linearHQ, (int) linearLite, (int) classic })
            {
                OTTerProcessor q;
                q.prepareToPlay (rate, 480);
                resetAll (q);
                setP (q, pid::depth, 100.0f); // dynamics on: the gain must not move the peak
                setP (q, pid::mode, (float) mode);
                q.updateReportedLatency();
                warmUp (q);
                const int n = (int) rate, at = n / 4;
                AudioBuffer<float> in (2, n);
                in.clear();
                in.setSample (0, at, 0.01f); in.setSample (1, at, 0.01f);
                const auto out = run (q, in, 480);
                int peak = 0;
                for (int i = 0; i < n; ++i)
                    if (std::abs (out.getSample (0, i)) > std::abs (out.getSample (0, peak))) peak = i;
                const int measured = peak - at, reported = q.getLatencySamples();
                // Classic is minimum phase: its impulse peak sits within a few samples of 0
                const bool good = mode == classic ? (reported == 0 && measured >= 0 && measured < 8) : measured == reported;
                if (! good) { ok = false; detail << "FAIL " << rate << " Hz mode " << mode << ": measured " << measured << " reported " << reported << "; "; }
                else if (rate == 48000.0 || rate == 192000.0) detail << (int) (rate / 1000) << "k/m" << mode << " " << measured << "; ";
            }
        check (ok, "measured latency = reported (6 rates x 3 modes, block 480)", detail);
    }

    // 8. Scalable window: resizing scales the whole UI, the scale is saved and restored.
    {
        OTTerProcessor q;
        q.prepareToPlay (sr, 512);
        int w2 = 0, h2 = 0, w0 = 0, h0 = 0;
        {
            std::unique_ptr<AudioProcessorEditor> ed (q.createEditor());
            w0 = ed->getWidth(); h0 = ed->getHeight();
            ed->setSize (w0 * 2, h0 * 2);
        }
        MemoryBlock mb;
        q.getStateInformation (mb);
        OTTerProcessor r;
        r.setStateInformation (mb.getData(), (int) mb.getSize());
        {
            std::unique_ptr<AudioProcessorEditor> ed (r.createEditor());
            w2 = ed->getWidth(); h2 = ed->getHeight();
        }
        check (w0 > 0 && h0 > 0 && w2 == 2 * w0 && h2 == 2 * h0, "UI scale is saved and restored", String (w2) + " x " + String (h2));
    }

    releaseChecks();
    crossoverChecks();
    // Compare hostile input against its sanitised equivalent, including an oversized host block.
    {
        bool ok = true;
        constexpr int length = 10009;
        for (int mode : { (int) linearHQ, (int) classic })
            for (int channels : { 1, 2 })
            {
                OTTerProcessor actual, reference;
                for (auto* p : { &actual, &reference })
                {
                    p->setPlayConfigDetails (channels, channels, sr, 32768);
                    setP (*p, pid::mode, (float) mode);
                    setP (*p, pid::autoGain, 1.0f);
                    p->prepareToPlay (sr, 32768);
                }

                AudioBuffer<float> hostile (channels, length), clean (channels, length);
                for (int c = 0; c < channels; ++c)
                {
                    for (int i = 0; i < length; ++i)
                        hostile.setSample (c, i, 0.01f * std::sin (0.1f * (c + 1) * i));
                    hostile.setSample (c, 1, 0.0f);
                    hostile.setSample (c, 20, 0.0f);
                    hostile.setSample (c, 37, 1.0e8f);
                }
                clean.makeCopyOf (hostile);
                hostile.setSample (0, 1, std::numeric_limits<float>::quiet_NaN());
                hostile.setSample (0, 20, -std::numeric_limits<float>::infinity());
                hostile.setSample (0, 37, std::numeric_limits<float>::max());

                MidiBuffer midi;
                actual.processBlock (hostile, midi);
                reference.processBlock (clean, midi);
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < length; ++i)
                        ok = ok && std::isfinite (hostile.getSample (c, i))
                                && hostile.getSample (c, i) == clean.getSample (c, i);
            }
        check (ok, "oversized blocks and malformed samples", "mono/stereo, HQ/Classic");
    }

    // While an update is in flight, the next request can use the next returned bank.
    {
        OTTerProcessor p;
        neutral (p);
        setP (p, pid::mode, (float) linearHQ);
        setP (p, bandId (0, pid::solo), 1.0f);
        p.prepareToPlay (sr, 257);
        const auto tone = sine (12000, sr, 240.0, 0.05f);
        auto peakAtEnd = [] (const AudioBuffer<float>& out)
        {
            return out.getMagnitude (0, out.getNumSamples() - 1500, 1500);
        };
        const float initial = peakAtEnd (run (p, tone, 257));
        setP (p, pid::xlow, 500.0f);
        p.rebuildCrossoverNow();
        setP (p, pid::xlow, 180.0f);
        p.rebuildCrossoverNow();
        const float first = peakAtEnd (run (p, tone, 257));
        p.rebuildCrossoverNow();
        const float latest = peakAtEnd (run (p, tone, 257));
        check (initial < 0.002f && first > 0.045f && latest < 0.002f,
               "live FIR bank handoff follows cutoff automation", String (initial, 5) + " / "
                   + String (first, 5) + " / " + String (latest, 5));
    }

    modelChecks();
    oversamplingChecks();
    outputLimiterChecks();
    dynamicsLookaheadChecks();
    cleanSplitChecks();
    autoGainMutedChecks();
    thresholdAutomationChecks();
    peakReadoutChecks();
    parameterOrderChecks();
    subProtectChecks();
    modelDetectionChecks();
    externalSidechainChecks();
    instancesChecks();
    firHighGuardChecks();
    bandBranchesChecks();
    bandControlsChecks();
    stereoLinkChecks();
    thresholdChecks();
    advancedDynamicsChecks();
    persistenceChecks();
    bypassAndDeltaChecks();
    autoGainChecks();
    mixChecks();
    punchChecks();
    guardChecks();
    firChecks();
    firSlopeChecks();
    meterChecks();
    benchmarkStatisticsCheck();
    staticFit137Checks();
    adaptiveGuardChecks();
    clipCurveChecks();
    diagnosticTapChecks();
    characterChecks();
    auditionChecks();
    checkSubIsolation();

    std::cout << (failures == 0 ? "ALL PASSED" : String (failures) + " FAILED") << std::endl;
    return failures == 0 ? 0 : 1;
}
