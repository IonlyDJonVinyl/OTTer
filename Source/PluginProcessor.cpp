#include "PluginProcessor.h"
#include "PluginEditor.h"

using namespace juce;

static_assert (std::atomic<int>::is_always_lock_free
               && std::atomic<float>::is_always_lock_free
               && std::atomic<bool>::is_always_lock_free);

static float sanitiseSample (float x) noexcept
{
    // Keep headroom for cascaded gain and mean-square detection on malformed buffers.
    constexpr float maxSample = 1.0e8f;
    return std::isfinite (x) ? jlimit (-maxSample, maxSample, x) : 0.0f;
}

namespace otter
{
int tapsForMode (int mode, double sampleRate)
{
    if (mode == classic) return 0;
    const int base = (mode == linearHQ) ? 4095 : 1023;
    int n = (int) std::lround (base * sampleRate / 48000.0);
    n = jmax (63, n);
    if ((n & 1) == 0) ++n;
    return n;
}

float timePercent (float t)
{
    t = jlimit (0.0f, 100.0f, t);
    return t <= 50.0f ? 2.0f * t : 100.0f * std::pow (10.0f, (t - 50.0f) / 50.0f);
}

float timeParamFromPercent (float pct)
{
    pct = jlimit (0.0f, 1000.0f, pct);
    return pct <= 100.0f ? 0.5f * pct : 50.0f + 50.0f * std::log10 (pct / 100.0f);
}

// Defaults are the OTT model's values (thresholds in dB of the band's mean square,
// attack, and release at Time 100 %); band gains 0 dB because the model has its own makeup.
struct BandDefaults { float thrDown, thrUp, att, rel, gain; };
static const BandDefaults bandDefaults[numBands] = {
    { -38.9f, -46.0f, 6.2f, 30.9f, 0.0f },   // low
    { -34.8f, -46.6f, 6.0f, 30.9f, 0.0f },   // mid
    { -41.7f, -47.4f, 9.7f, 10.4f, 0.0f },   // high
};
} // namespace otter

//==============================================================================
AudioProcessorValueTreeState::ParameterLayout OTTerProcessor::createLayout()
{
    using namespace otter;
    AudioProcessorValueTreeState::ParameterLayout layout;

    auto pct = [] (const String& id, const String& name, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                   NormalisableRange<float> (0.0f, 100.0f, 0.1f), def,
                   AudioParameterFloatAttributes().withLabel ("%"));
    };
    auto dB = [] (const String& id, const String& name, float lo, float hi, float def)
    {
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name,
                   NormalisableRange<float> (lo, hi, 0.1f), def,
                   AudioParameterFloatAttributes().withLabel ("dB"));
    };
    auto skewed = [] (const String& id, const String& name, float lo, float hi, float centre,
                      float def, const String& unit)
    {
        NormalisableRange<float> r (lo, hi);
        r.setSkewForCentre (centre);
        return std::make_unique<AudioParameterFloat> (ParameterID { id, 1 }, name, r, def,
                   AudioParameterFloatAttributes().withLabel (unit));
    };

    layout.add (pct (pid::depth, "Depth", 100.0f));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::time, 1 }, "Time",
                    NormalisableRange<float> (0.0f, 100.0f, 0.1f), 50.0f,
                    AudioParameterFloatAttributes()
                        .withStringFromValueFunction ([] (float v, int) { return String (timePercent (v), 0) + " %"; })
                        .withValueFromStringFunction ([] (const String& s) { return timeParamFromPercent (s.getFloatValue()); })));
    layout.add (pct (pid::upward, "Upward", 100.0f));
    layout.add (pct (pid::downward, "Downward", 100.0f));
    layout.add (dB (pid::inGain, "In Gain", -24.0f, 24.0f, 0.0f));
    layout.add (dB (pid::outGain, "Out Gain", -24.0f, 24.0f, 0.0f));

    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::mode, 1 }, "Crossover Mode",
                    StringArray { "Linear Phase HQ", "Linear Phase Lite", "Classic (0 latency)" }, 0));
    layout.add (skewed (pid::xlow, "Crossover Low", 20.0f, 1000.0f, 150.0f, 88.3f, "Hz"));
    layout.add (skewed (pid::xhigh, "Crossover High", 300.0f, 16000.0f, 2500.0f, 2500.0f, "Hz"));

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::ms, 1 }, "Mid/Side", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::autoGain, 1 }, "Auto Gain", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::clip, 1 }, "Clipper", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::delta, 1 }, "Delta", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::engine, 2 }, "Dynamics Engine",
                    StringArray { "OTT Model", "Legacy (v1.0)" }, 0));

    for (int b = 0; b < numBands; ++b)
    {
        const auto& d = bandDefaults[b];
        const String n (bandNames[b]);
        layout.add (dB (bandId (b, pid::thrDown), n + " Down Thresh", -60.0f, 0.0f, d.thrDown));
        layout.add (dB (bandId (b, pid::thrUp), n + " Up Thresh", -80.0f, 0.0f, d.thrUp));
        layout.add (pct (bandId (b, pid::downAmt), n + " Down Amount", 100.0f));
        layout.add (pct (bandId (b, pid::upAmt), n + " Up Amount", 100.0f));
        layout.add (skewed (bandId (b, pid::attack), n + " Attack", 0.1f, 200.0f, 10.0f, d.att, "ms"));
        layout.add (skewed (bandId (b, pid::release), n + " Release", 5.0f, 2000.0f, 150.0f, d.rel, "ms"));
        layout.add (dB (bandId (b, pid::gain), n + " Gain", -24.0f, 24.0f, d.gain));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, pid::solo), 1 }, n + " Solo", false));
    }

    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::guard, 3 }, "Noise Guard", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::limitUp, 3 }, "Limit Upward Gain", false));
    layout.add (dB (pid::maxUp, "Maximum Upward Gain", 0.0f, 60.0f, 18.0f));
    layout.add (dB (pid::noiseFloor, "Noise Floor", -120.0f, -30.0f, -80.0f));
    layout.add (dB (pid::noiseRange, "Noise Transition", 1.0f, 36.0f, 12.0f));
    layout.add (pct (pid::punch, "Punch Protect", 0.0f));
    layout.add (dB (pid::onset, "Punch Sensitivity", 3.0f, 18.0f, 8.0f));
    layout.add (skewed (pid::recovery, "Punch Recovery", 5.0f, 250.0f, 50.0f, 35.0f, "ms"));
    layout.add (pct (pid::mix, "Mix", 100.0f));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::phasematch, 3 }, "Phase-Matched Dry", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::autofreeze, 3 }, "Freeze Auto Gain", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::automode, 3 },
                    "Auto Gain Mode", StringArray { "Adaptive", "Learn", "Learned" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::bypass, 3 }, "Internal Bypass", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::legacydelta, 3 }, "Legacy Delta Reference", false));
    layout.add (pct (pid::stereolink, "Stereo Link", 100.0f));
    // Append additions so the original host parameter order is stable too.
    for (int b = 0; b < numBands; ++b)
    {
        const String n (bandNames[b]);
        layout.add (pct (bandId (b, pid::bandDepth), n + " Depth", 100.0f));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, pid::dynBypass), 3 }, n + " Dynamics Bypass", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, pid::upBypass), 3 }, n + " Up Bypass", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, pid::downBypass), 3 }, n + " Down Bypass", false));
        layout.add (std::make_unique<AudioParameterBool> (ParameterID { bandId (b, pid::mute), 3 }, n + " Mute", false));
    }
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::clipRate, 3 },
                    "Clip Oversampling", StringArray { "1x", "2x", "4x", "8x" }, 0));
    layout.add (pct (pid::subAmount, "Sub Protect", 0.0f));
    layout.add (skewed (pid::subFrequency, "Sub Protect Frequency", 20.0f, 100.0f, 55.0f, 55.0f, "Hz"));
    layout.add (pct (pid::adaptiveRelease, "Adaptive Release", 0.0f));
    for (int b = 0; b < numBands; ++b)
        layout.add (std::make_unique<AudioParameterChoice> (ParameterID { bandId (b, pid::detector), 3 },
                        String (bandNames[b]) + " Detector", StringArray { "Model", "Peak", "RMS", "Hybrid" }, 0));
    for (int b = 0; b < numBands; ++b)
    {
        const String n (bandNames[b]);
        layout.add (dB (bandId (b, pid::upKnee), n + " Upward Knee", 0.0f, 18.0f, 0.0f));
        layout.add (dB (bandId (b, pid::downKnee), n + " Downward Knee", 0.0f, 18.0f, 0.0f));
        layout.add (dB (bandId (b, pid::maxReduction), n + " Max Downward Reduction", 0.0f, 60.0f, 0.0f));
    }
    layout.add (dB (pid::midTrim, "Mid Trim", -12.0f, 12.0f, 0.0f));
    layout.add (dB (pid::sideTrim, "Side Trim", -12.0f, 12.0f, 0.0f));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::externalSidechain, 3 },
                    "External Sidechain", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::outputLimitMode, 3 },
                    "Output Limiter", StringArray { "Off", "Instant", "3 ms Lookahead" }, OutputLimiter::off));
    layout.add (dB (pid::outputLimitCeiling, "Limiter Ceiling", -12.0f, 0.0f, -1.0f));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::firSlope, 4 },
                    "FIR Transition", StringArray { "Original", "Narrow", "Wide" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::cleanSplit, 4 }, "Clean Split", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::dynamicsLookahead, 3 },
                    "Dynamics Lookahead", false));
    layout.add (std::make_unique<AudioParameterChoice> (ParameterID { pid::clipCurve, 3 },
                    "Clip Curve", StringArray { "Soft", "Hard", "Saturation" }, 0));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::adaptiveGuard, 3 }, "Adaptive Noise Guard", false));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::staticFit137, 3 },
                                                     "OTT 1.37 Static Fit", false));
    layout.add (std::make_unique<AudioParameterFloat> (ParameterID { pid::instances, 1 }, "Instances",
                    NormalisableRange<float> (1.0f, 20.0f, 1.0f), 1.0f));
    layout.add (std::make_unique<AudioParameterBool> (ParameterID { pid::firHighGuard, 5 },
                                                     "FIR High Guard", true));
    return layout;
}

//==============================================================================
OTTerProcessor::OTTerProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", AudioChannelSet::stereo(), false)
                          .withOutput ("Output", AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "OTTer", createLayout())
{
    using namespace otter;

    pDepth = apvts.getRawParameterValue (pid::depth);
    pTime  = apvts.getRawParameterValue (pid::time);
    pUp    = apvts.getRawParameterValue (pid::upward);
    pDown  = apvts.getRawParameterValue (pid::downward);
    pIn    = apvts.getRawParameterValue (pid::inGain);
    pOut   = apvts.getRawParameterValue (pid::outGain);
    pMode  = apvts.getRawParameterValue (pid::mode);
    pXLow  = apvts.getRawParameterValue (pid::xlow);
    pXHigh = apvts.getRawParameterValue (pid::xhigh);
    pMS    = apvts.getRawParameterValue (pid::ms);
    pAuto  = apvts.getRawParameterValue (pid::autoGain);
    pClip  = apvts.getRawParameterValue (pid::clip);
    pDelta = apvts.getRawParameterValue (pid::delta);
    pGuard = apvts.getRawParameterValue (pid::guard);
    pAdaptiveGuard = apvts.getRawParameterValue (pid::adaptiveGuard);
    pLimitUp = apvts.getRawParameterValue (pid::limitUp);
    pMaxUp = apvts.getRawParameterValue (pid::maxUp);
    pNoiseFloor = apvts.getRawParameterValue (pid::noiseFloor);
    pNoiseRange = apvts.getRawParameterValue (pid::noiseRange);
    pPunch = apvts.getRawParameterValue (pid::punch);
    pOnset = apvts.getRawParameterValue (pid::onset);
    pRecovery = apvts.getRawParameterValue (pid::recovery);
    pMix = apvts.getRawParameterValue (pid::mix);
    pPhasematch = apvts.getRawParameterValue (pid::phasematch);
    pAutofreeze = apvts.getRawParameterValue (pid::autofreeze);
    pAutomode = apvts.getRawParameterValue (pid::automode);
    pBypass = apvts.getRawParameterValue (pid::bypass);
    pLegacydelta = apvts.getRawParameterValue (pid::legacydelta);
    pStereolink = apvts.getRawParameterValue (pid::stereolink);
    pClipRate = apvts.getRawParameterValue (pid::clipRate);
    pClipCurve = apvts.getRawParameterValue (pid::clipCurve);
    pDynamicsLookahead = apvts.getRawParameterValue (pid::dynamicsLookahead);
    pCleanSplit = apvts.getRawParameterValue (pid::cleanSplit);
    pFirSlope = apvts.getRawParameterValue (pid::firSlope);
    pOutputLimitMode = apvts.getRawParameterValue (pid::outputLimitMode);
    pOutputLimitCeiling = apvts.getRawParameterValue (pid::outputLimitCeiling);
    pAdaptiveRelease = apvts.getRawParameterValue (pid::adaptiveRelease);
    pStaticFit137 = apvts.getRawParameterValue (pid::staticFit137);
    pInstances = apvts.getRawParameterValue (pid::instances);
    pFirHighGuard = apvts.getRawParameterValue (pid::firHighGuard);
    pSubAmount = apvts.getRawParameterValue (pid::subAmount);
    pSubFrequency = apvts.getRawParameterValue (pid::subFrequency);
    pEngine = apvts.getRawParameterValue (pid::engine);
    pExternalSidechain = apvts.getRawParameterValue (pid::externalSidechain);
    pMidTrim = apvts.getRawParameterValue (pid::midTrim);
    pSideTrim = apvts.getRawParameterValue (pid::sideTrim);
    for (int b = 0; b < numBands; ++b)
        shapeParams[b] = { apvts.getRawParameterValue (bandId (b, pid::upKnee)),
                           apvts.getRawParameterValue (bandId (b, pid::downKnee)),
                           apvts.getRawParameterValue (bandId (b, pid::maxReduction)) };

    for (int b = 0; b < numBands; ++b)
    {
        auto& p = bandP[b];
        p.thrDown = apvts.getRawParameterValue (bandId (b, pid::thrDown));
        p.thrUp   = apvts.getRawParameterValue (bandId (b, pid::thrUp));
        p.downAmt = apvts.getRawParameterValue (bandId (b, pid::downAmt));
        p.upAmt   = apvts.getRawParameterValue (bandId (b, pid::upAmt));
        p.attack  = apvts.getRawParameterValue (bandId (b, pid::attack));
        p.release = apvts.getRawParameterValue (bandId (b, pid::release));
        p.gain    = apvts.getRawParameterValue (bandId (b, pid::gain));
        p.solo    = apvts.getRawParameterValue (bandId (b, pid::solo));
        p.depth = apvts.getRawParameterValue (bandId (b, pid::bandDepth));
        p.detector = apvts.getRawParameterValue (bandId (b, pid::detector));
        p.dynBypass = apvts.getRawParameterValue (bandId (b, pid::dynBypass));
        p.upBypass = apvts.getRawParameterValue (bandId (b, pid::upBypass));
        p.downBypass = apvts.getRawParameterValue (bandId (b, pid::downBypass));
        p.mute = apvts.getRawParameterValue (bandId (b, pid::mute));
    }

    ap2.setType (dsp::LinkwitzRileyFilterType::allpass);
    dryAp1.setType (dsp::LinkwitzRileyFilterType::allpass);
    dryAp2.setType (dsp::LinkwitzRileyFilterType::allpass);
    updateReportedLatency();
    gestureValues.resize ((size_t) getParameters().size());
    openGestures.resize (gestureValues.size(), false);
    for (auto* p : getParameters()) p->addListener (this);
    startTimerHz (20);
}

OTTerProcessor::~OTTerProcessor()
{
    stopTimer();
    for (auto* p : getParameters()) p->removeListener (this);
}

bool OTTerProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto out = layouts.getMainOutputChannelSet();
    if (out != AudioChannelSet::mono() && out != AudioChannelSet::stereo())
        return false;
    const auto key = layouts.getChannelSet (true, 1);
    return layouts.getMainInputChannelSet() == out
        && (key.isDisabled() || key == AudioChannelSet::mono() || key == AudioChannelSet::stereo());
}

//==============================================================================
void OTTerProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    using namespace otter;
    {
        // The host serialises prepareToPlay with processBlock. The timer may still run.
        const ScopedLock sl (designLock);
        sr = sampleRate;
        maxBlock = jlimit (16, 4096, samplesPerBlock);
        pendingFirBank.store (-1, std::memory_order_relaxed);
        activeFirBank = 0;
        retiringFirBank = -1;

        getCrossoverFreqs (loadedF1, loadedF2);
        loadedFirSlope = jlimit (0, 2, (int) pFirSlope->load());
        prepareFirBank (activeFirBank, loadedF1, loadedF2, loadedFirSlope);
        freeFirBank.store (1, std::memory_order_release);
    }

    firTransition.reset (sr, 0.05);
    firOldLow.setSize (2, maxBlock);
    firOldHigh.setSize (2, maxBlock);
    firBankMix.resize ((size_t) maxBlock);
    firGuardMix.reset (sr, 0.02);
    const dsp::ProcessSpec spec { sr, (uint32) maxBlock, 2 };
    lr1.prepare (spec);
    lr2.prepare (spec);
    ap2.prepare (spec);
    dryAp1.prepare (spec);
    dryAp2.prepare (spec);
    float cleanLow, cleanHigh;
    getCrossoverFreqs (cleanLow, cleanHigh);
    cleanCrossover.prepare (sr, cleanLow, cleanHigh);
    cleanRamp.reset (sr, 0.05);
    cleanRamp.setCurrentAndTargetValue (0.0f);
    const int dynamicsDelay = jmax (1, roundToInt (0.003 * sr));
    cleanBlendDelay.prepare (Clipper::latency + dynamicsDelay);
    cleanBlendForDry.resize ((size_t) maxBlock);

    const int maxDelay = (tapsForMode (linearHQ, sr) - 1) / 2 + 1;
    dryDelay.prepare (maxDelay + dynamicsDelay);
    wetDelay.prepare (maxDelay);
    externalSidechain.prepare (spec, maxDelay,
                               getChannelCountOfBus (true, 1) != 0 && pExternalSidechain->load() > 0.5f
                               && (int) pEngine->load() == ottModel);
    rawDelay.prepare (maxDelay + Clipper::latency + dynamicsDelay);
    for (int b = 0; b < numBands; ++b)
    {
        dynamicsDelays[b].prepare (dynamicsDelay);
        dynamicsDelays[b].setDelay (dynamicsDelay);
        lookaheadDetector[b].setSize (2, maxBlock);
    }
    dynamicsLookaheadActive = false;
    clipper.prepare();
    hardClipBlend.reset (sr, 0.02);
    saturationBlend.reset (sr, 0.02);
    hardClipBlend.setCurrentAndTargetValue (pClipCurve->load() == 1.0f ? 1.0f : 0.0f);
    saturationBlend.setCurrentAndTargetValue (pClipCurve->load() == 2.0f ? 1.0f : 0.0f);
    outputLimiter.prepare (sr);
    lastClipRate = lastLimitMode = -1;
    rawBuf.setSize (2, maxBlock);
    stereoLinkBuffer.resize ((size_t) maxBlock);
    stereoLinkSm.reset (sr, 0.02);
    stereoLinkSm.setCurrentAndTargetValue (pStereolink->load() * 0.01f);
    for (int b = 0; b < numBands; ++b)
    {
        const auto& params = shapeParams[b];
        bandShapes[b].prepare (sr, params.up->load(), params.down->load(), params.limit->load());
    }
    midTrimRamp.reset (sr, 0.02);
    sideTrimRamp.reset (sr, 0.02);
    midTrimRamp.setCurrentAndTargetValue (Decibels::decibelsToGain (pMidTrim->load()));
    sideTrimRamp.setCurrentAndTargetValue (Decibels::decibelsToGain (pSideTrim->load()));

    bypassSm.reset (sr, 0.02);
    preparedSampleRate.store ((float) sampleRate, std::memory_order_relaxed);
    lastHostBlock.store (0, std::memory_order_relaxed);
    prepareAudition();
    bypassSm.setCurrentAndTargetValue (0.0f);
    mixSm.reset (sr, 0.02);
    mixSm.setCurrentAndTargetValue (pMix->load() * 0.01f);
    phaseMatchSm.reset (sr, 0.02);
    phaseMatchSm.setCurrentAndTargetValue (pPhasematch->load() > 0.5f ? 1.0f : 0.0f);

    dryBuf.setSize (2, maxBlock);
    wetBuf.setSize (2, maxBlock);
    for (auto& b : bandBuf) b.setSize (2, maxBlock);
    for (auto& row : protection)
        for (auto& v : row) v.prepare (sr);
    updateProtection (true);
    for (auto& v : subProtect)
        v.prepare (sr, pSubAmount->load() * 0.01f, pSubFrequency->load());
    for (auto& row : comps)
        for (auto& c : row) c.reset();
    for (auto& row : modelBands)
        for (auto& c : row)
        {
            c.prepareDetection (sr);
            c.reset();
        }
    for (auto& m : modelSm)
        for (auto* v : { &m.tu, &m.td, &m.up, &m.down, &m.gainDb })
            v->reset (sr, 0.02);
    for (auto* v : { &modelDepth, &modelUp, &modelDown, &modelFit })
        v->reset (sr, 0.02);
    snapModelSmoothers();
    bool anySoloAtStart = false;
    for (auto& p : bandP) anySoloAtStart = anySoloAtStart || p.solo->load() > 0.5f;
    for (int b = 0; b < numBands; ++b)
    {
        auto& sm = bandControl[b]; auto& p = bandP[b];
        for (auto* v : { &sm.depth, &sm.dynamic, &sm.up, &sm.down }) v->reset (sr, 0.02);
        sm.audible.reset (sr, 0.002);
        sm.depth.setCurrentAndTargetValue (p.depth->load() * 0.01f);
        sm.dynamic.setCurrentAndTargetValue (p.dynBypass->load() > 0.5f ? 0.0f : 1.0f);
        sm.up.setCurrentAndTargetValue (p.upBypass->load() > 0.5f ? 0.0f : 1.0f);
        sm.down.setCurrentAndTargetValue (p.downBypass->load() > 0.5f ? 0.0f : 1.0f);
        sm.audible.setCurrentAndTargetValue (p.mute->load() <= 0.5f && (! anySoloAtStart || p.solo->load() > 0.5f) ? 1.0f : 0.0f);
    }
    lastEngine = -1;

    inSm.reset (sr, 0.02);    inSm.setCurrentAndTargetValue (Decibels::decibelsToGain (pIn->load()));
    outSm.reset (sr, 0.02);   outSm.setCurrentAndTargetValue (Decibels::decibelsToGain (pOut->load()));
    depthSm.reset (sr, 0.02); depthSm.setCurrentAndTargetValue (pDepth->load() * 0.01f);
    autoSm.reset (sr, 0.3);
    const int autoMode = (int) pAutomode->load();
    const bool autoOn = pAuto->load() > 0.5f && ! (pDelta->load() > 0.5f && pLegacydelta->load() > 0.5f);
    const float savedDb = autoMode != autoAdaptive ? learnedAutoGainDb.load()
                         : pAutofreeze->load() > 0.5f ? adaptiveAutoGainDb.load() : 0.0f;
    autoSm.setCurrentAndTargetValue (Decibels::decibelsToGain (autoOn ? savedDb : 0.0f));

    autoCoef = (float) std::exp (-1.0 / sr); // ~1 s RMS window
    msDry = msOut = 0.0f;
    learnDryEnergy = learnWetEnergy = 0.0;
    lastAutoMode = autoAdaptive;
    lastMode = -1;
    updateReportedLatency();
}

void OTTerProcessor::updateProtection (bool snap)
{
    auto set = [snap] (SmoothedValue<float>& ramp, float value)
    {
        if (snap) ramp.setCurrentAndTargetValue (value);
        else ramp.setTargetValue (value);
    };
    const float punch = pPunch->load() * 0.01f;
    const float onsetThreshold = std::pow (10.0f, pOnset->load() * 0.1f);
    const float recovery = otter::ottmodel::coef (0.001 * pRecovery->load(), sr);
    const float adaptiveGuard = pGuard->load() > 0.5f ? pAdaptiveGuard->load() : 0.0f;
    const float guard = pGuard->load();
    const float floorDb = pNoiseFloor->load();
    const float rangeDb = pNoiseRange->load();
    const float capDb = pLimitUp->load() > 0.5f ? pMaxUp->load() : 60.0f;
    for (auto& row : protection)
        for (auto& v : row)
        {
            set (v.punch, punch);
            v.threshold = onsetThreshold;
            v.release = recovery;
            set (v.adaptiveGuard, adaptiveGuard);
            set (v.guard, guard);
            set (v.floorDb, floorDb);
            set (v.rangeDb, rangeDb);
            set (v.capDb, capDb);
        }
}

void OTTerProcessor::snapModelSmoothers()
{
    using namespace otter;
    modelDepth.setCurrentAndTargetValue (pDepth->load() * 0.01f);
    modelFit.setCurrentAndTargetValue (pStaticFit137->load());
    modelUp.setCurrentAndTargetValue (pUp->load() * 0.01f);
    modelDown.setCurrentAndTargetValue (pDown->load() * 0.01f);
    for (int b = 0; b < numBands; ++b)
    {
        auto& p = bandP[b];
        auto& m = modelSm[b];
        m.tu.setCurrentAndTargetValue (p.thrUp->load());
        m.td.setCurrentAndTargetValue (p.thrDown->load());
        m.up.setCurrentAndTargetValue (p.upAmt->load() * 0.01f);
        m.down.setCurrentAndTargetValue (p.downAmt->load() * 0.01f);
        m.gainDb.setCurrentAndTargetValue (p.gain->load());
    }
}

// The OTT model's band processing. Parameters are smoothed and applied in steps of
// 32 samples (0.7 ms at 48 kHz); the envelope and gain run per sample.
void OTTerProcessor::processModelBands (float* band[otter::numBands][2], int n, bool msMode, const float* stereoLinks,
                                        float detDb[otter::numBands][otter::maxInstances], float* outPk, float* upMeter, float* downMeter)
{
    using namespace otter;
    namespace om = otter::ottmodel;

    modelDepth.setTargetValue (pDepth->load() * 0.01f);
    modelFit.setTargetValue (pStaticFit137->load());
    modelUp.setTargetValue (pUp->load() * 0.01f);
    modelDown.setTargetValue (pDown->load() * 0.01f);
    const int instances = jlimit (1, maxInstances, (int) std::lround (pInstances->load()));

    const float tp = timePercent (pTime->load());
    const float adaptiveAmount = pAdaptiveRelease->load() * 0.01f;
    om::Band::Settings s[numBands];
    for (int b = 0; b < numBands; ++b)
    {
        auto& p = bandP[b];
        auto& m = modelSm[b];
        m.tu.setTargetValue (p.thrUp->load());
        m.td.setTargetValue (p.thrDown->load());
        m.up.setTargetValue (p.upAmt->load() * 0.01f);
        m.down.setTargetValue (p.downAmt->load() * 0.01f);
        m.gainDb.setTargetValue (p.gain->load());

        const double att = jmax (1.0e-5, p.attack->load() * 0.001);
        const double rel = jmax (1.0e-4, p.release->load() * 0.001 * om::releaseFactor (b, tp));
        s[b].ca = om::coef (att, sr);
        s[b].cr = om::coef (rel, sr);
        s[b].detectorMode = static_cast<om::ModelDetection::Mode> ((int) p.detector->load());
        s[b].adaptiveAmount = adaptiveAmount;
        s[b].linked = ! msMode;
        for (int inst = 0; inst < maxInstances; ++inst)
            detDb[b][inst] = -200.0f;
        outPk[b] = 0.0f;
        upMeter[b] = downMeter[b] = 0.0f;
    }

    const bool guard = firGuardMix.getTargetValue() > 0.0f || firGuardMix.isSmoothing();
    auto& currentKey = firBanks[activeFirBank].midToHighKey;
    auto* oldKey = retiringFirBank >= 0 ? &firBanks[retiringFirBank].midToHighKey : nullptr;
    for (int off = 0; off < n; off += modelStep)
    {
        const int m = jmin (modelStep, n - off);
        float guardAmount[modelStep];
        if (guard)
            for (int i = 0; i < m; ++i) guardAmount[i] = firGuardMix.getNextValue();
        const float d = jmax (0.0f, modelDepth.skip (m));
        const float fit = modelFit.skip (m);
        const float up = modelUp.skip (m), down = modelDown.skip (m);

        for (int b = 0; b < numBands; ++b)
        {
            auto& ms = modelSm[b];
            s[b].td = ms.td.skip (m);
            s[b].tu = jmin (ms.tu.skip (m), s[b].td);
            s[b].shape = bandShapes[b].skip (m);
            auto& control = bandControl[b];
            const float bandD = d * control.depth.skip (m) * control.dynamic.skip (m);
            const float upOn = control.up.skip (m), downOn = control.down.skip (m);
            s[b].ups = bandD * up * ms.up.skip (m) * upOn;
            s[b].dns = jmin (1.0f, om::downShape (b, bandD) * om::downStrength (down * ms.down.skip (m))) * downOn;
            if (fit > 0.0f)
            {
                // Static measurements at nominal Time. Leave the 1.3.1 constants as the baseline.
                constexpr float upwardSlopeCorrection[] { -0.008010f, -0.018747f, -0.007332f };
                constexpr float upwardKneeOffset[] { -0.334755f, 0.091600f, -0.338130f };
                s[b].tu = jmin (s[b].tu + fit * upwardKneeOffset[b], s[b].td);
                s[b].ups *= 1.0f + fit * upwardSlopeCorrection[b];
                if (b == 1) s[b].dns *= 1.0f - fit * 0.010510f;
            }
            s[b].makeupDb = om::makeupShape (b, bandD) * om::bands[b].mk;
            s[b].gain = om::Band::dbToGain (ms.gainDb.skip (m));

            s[b].coupling = msMode ? nullptr : stereoLinks + off;
            if (sidechainPreparedThisChunk)
            {
                s[b].sideLeft = externalSidechain.getBand (b, 0, off);
                s[b].sideRight = externalSidechain.getBand (b, 1, off);
                s[b].sideBlend = externalSidechain.getBlend (off);
            }

            // Serial instances: every stage owns its envelope, protection and
            // sub-protect state and processes the previous stage's band output.
            for (int inst = 0; inst < instances; ++inst)
            {
                s[b].protection = &protection[b][inst];
                s[b].subProtect = b == 0 && subProtectActive ? &subProtect[inst] : nullptr;
                const bool ahead = inst == 0 && dynamicsLookaheadActive;
                s[b].lookaheadL = ahead ? lookaheadDetector[b].getReadPointer (0, off) : nullptr;
                s[b].lookaheadR = ahead ? lookaheadDetector[b].getReadPointer (1, off) : nullptr;
                if (guard && b != 0)
                {
                    // MID runs before HIGH. Capture the MID input to each serial
                    // stage, so a hot original cannot keep driving every stage.
                    // Only the detector gets LR4-weighted power. The FIR audio
                    // and the external sidechain remain separate.
                    for (int c = 0; c < 2; ++c)
                    {
                        const auto* in = ahead ? lookaheadDetector[b].getReadPointer (c, off) : band[b][c] + off;
                        auto* key = highKeyPower[inst][c];
                        if (b == 1)
                        {
                            const int channel = inst * 2 + c;
                            for (int i = 0; i < m; ++i)
                            {
                                const float top = currentKey.processSample (channel, in[i]);
                                float power = top * top;
                                if (oldKey != nullptr)
                                {
                                    const float old = oldKey->processSample (channel, in[i]);
                                    const float mix = firBankMix[(size_t) (off + i)];
                                    power = (1.0f - mix) * old * old + mix * power;
                                }
                                key[i] = guardAmount[i] * power;
                            }
                        }
                        else
                        {
                            // The model squares the key before stereo linking.
                            for (int i = 0; i < m; ++i)
                                key[i] = std::sqrt (in[i] * in[i] + key[i]);
                        }
                    }
                    if (b == 2)
                    {
                        s[b].lookaheadL = highKeyPower[inst][0];
                        s[b].lookaheadR = highKeyPower[inst][1];
                    }
                }
                float det, pk;
                modelBands[b][inst].process (b, band[b][0] + off, band[b][1] + off, m, s[b], det, pk, &upMeter[b], &downMeter[b]);
                detDb[b][inst] = jmax (detDb[b][inst], det);
                outPk[b] = jmax (outPk[b], pk);
            }
        }
    }
}

void OTTerProcessor::getCrossoverFreqs (float& f1, float& f2) const
{
    f2 = jlimit (200.0f, (float) (sr * 0.45), pXHigh->load());
    f1 = jlimit (20.0f, f2 / 1.5f, pXLow->load());
}

void OTTerProcessor::prepareFirBank (int bank, float f1, float f2, int slope)
{
    using namespace otter;
    auto& key = firBanks[bank].midToHighKey;
    key.prepare ({ sr, (uint32) maxBlock, 2 * maxInstances });
    key.setType (dsp::LinkwitzRileyFilterType::highpass);
    key.setCutoffFrequency (f2);
    // At fixed tap count, Kaiser beta trades transition width for
    // stopband rejection. The original beta and tap counts are unchanged.
    constexpr double beta[] { 8.0, 4.5, 11.0 };
    for (int m = 0; m < 2; ++m)
    {
        const int N = tapsForMode (m, sr);
        const int M = (N - 1) / 2;
        const auto lp1 = designLowpass (sr, f1, N, beta[slope]);
        const auto lp2 = designLowpass (sr, f2, N, beta[slope]);

        AudioBuffer<float> lo (1, N), hi (1, N);
        for (int n = 0; n < N; ++n)
        {
            lo.setSample (0, n, lp1[(size_t) n]);
            hi.setSample (0, n, -lp2[(size_t) n] + (n == M ? 1.0f : 0.0f));
        }

        firBanks[bank].low[m].prepare (lo);
        firBanks[bank].high[m].prepare (hi);
    }
}

void OTTerProcessor::rebuildCrossoverNow()
{
    const ScopedLock sl (designLock);
    float f1, f2;
    getCrossoverFreqs (f1, f2);
    const int slope = jlimit (0, 2, (int) pFirSlope->load());
    if (slope == loadedFirSlope && std::abs (f1 - loadedF1) <= 0.05f && std::abs (f2 - loadedF2) <= 0.05f)
        return;

    const int bank = freeFirBank.exchange (-1, std::memory_order_acquire);
    if (bank < 0)
        return; // The next timer tick will try the latest settings.

    prepareFirBank (bank, f1, f2, slope);
    loadedF1 = f1;
    loadedF2 = f2;
    loadedFirSlope = slope;
    pendingFirBank.store (bank, std::memory_order_release);
}

void OTTerProcessor::finishFirTransition() noexcept
{
    freeFirBank.store (retiringFirBank, std::memory_order_release);
    retiringFirBank = -1;
}

void OTTerProcessor::updateReportedLatency()
{
    const ScopedLock sl (designLock);
    const int mode = jlimit (0, 2, (int) pMode->load());
    const int rate = jlimit (0, 3, (int) pClipRate->load());
    const int limiting = jlimit (0, 2, (int) pOutputLimitMode->load());
    const bool ahead = pDynamicsLookahead->load() > 0.5f;
    const int lat = (mode == otter::classic ? 0 : (otter::tapsForMode (mode, sr) - 1) / 2)
                  + (rate > 0 ? otter::Clipper::latency : 0)
                  + (limiting == otter::OutputLimiter::lookahead ? otter::OutputLimiter::delaySamples (sr) : 0)
                  + (ahead ? jmax (1, roundToInt (0.003 * sr)) : 0);
    if (lat != getLatencySamples())
        setLatencySamples (lat);
    activeOutputConfig.store (rate | (limiting << 2) | (ahead ? 16 : 0), std::memory_order_release);
}

void OTTerProcessor::timerCallback()
{
    serviceAudition();
    rebuildCrossoverNow();
    updateReportedLatency();
}

void OTTerProcessor::setParam (const String& id, float v)
{
    if (auto* p = apvts.getParameter (id))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
}

StringArray OTTerProcessor::getPresetNames()
{
    return { "Init (OTT-ish)", "Absolutely Cooked", "Subtle Otter", "Glue Bus",
             "Hi-hat Sizzle", "Bass Enforcer", "What Does It Even Do? (Delta)",
             "Clean Bus", "Punchy Drums", "Cooked Parallel" };
}

void OTTerProcessor::applyPreset (int index)
{
    using namespace otter;
    currentPreset = index;
    adaptiveAutoGainDb.store (0.0f);
    resetAutoGain = true; // old loudness ratio means nothing for new settings

    for (auto* p : getParameters())
        if (auto* rp = dynamic_cast<RangedAudioParameter*> (p))
        {
            rp->beginChangeGesture();
            rp->setValueNotifyingHost (rp->getDefaultValue());
            rp->endChangeGesture();
        }

    auto allBands = [this] (const char* suffix, float v)
    {
        for (int b = 0; b < numBands; ++b) setParam (bandId (b, suffix), v);
    };

    switch (index)
    {
        case 1: // Absolutely Cooked
            setParam (pid::time, 35.0f);
            setParam (pid::clip, 1.0f);
            allBands (pid::thrDown, -42.0f);
            allBands (pid::thrUp, -42.0f);
            allBands (pid::gain, 6.0f);
            break;
        case 2: // Subtle Otter
            setParam (pid::depth, 30.0f);
            setParam (pid::upward, 60.0f);
            setParam (pid::autoGain, 1.0f);
            setParam (pid::outGain, -3.0f);
            break;
        case 3: // Glue Bus
            setParam (pid::depth, 25.0f);
            setParam (pid::upward, 30.0f);
            setParam (pid::time, 70.0f);
            setParam (pid::autoGain, 1.0f);
            break;
        case 4: // Hi-hat Sizzle
            setParam (pid::depth, 60.0f);
            setParam (bandId (0, pid::downAmt), 30.0f);
            setParam (bandId (0, pid::upAmt), 0.0f);
            setParam (bandId (1, pid::upAmt), 40.0f);
            setParam (bandId (2, pid::thrUp), -50.0f);
            setParam (bandId (2, pid::gain), 2.0f);
            setParam (pid::outGain, -4.0f);
            break;
        case 5: // Bass Enforcer
            setParam (pid::depth, 70.0f);
            setParam (pid::xlow, 120.0f);
            setParam (pid::clip, 1.0f);
            setParam (bandId (0, pid::gain), 5.0f);
            setParam (bandId (2, pid::upAmt), 20.0f);
            break;
        case 6: // Delta
            setParam (pid::delta, 1.0f);
            break;
        case 7:
            applyCharacter (1);
            setParam (pid::autoGain, 1.0f);
            break;
        case 8:
            applyCharacter (2);
            setParam (pid::outGain, -3.0f);
            break;
        case 9:
            applyCharacter (3);
            setParam (pid::mix, 45.0f);
            setParam (pid::clip, 1.0f);
            setParam (pid::outGain, -3.0f);
            break;
        default:
            break;
    }
}

void OTTerProcessor::applyCharacter (int index)
{
    using namespace otter;
    if (index < 0 || index > 3) return;
    auto restore = [this] (const String& id)
    {
        if (auto* p = apvts.getParameter (id))
            setParam (id, p->convertFrom0to1 (p->getDefaultValue()));
    };
    for (const auto* id : { pid::engine, pid::depth, pid::time, pid::upward, pid::downward,
                            pid::guard, pid::limitUp, pid::maxUp, pid::noiseFloor, pid::noiseRange,
                            pid::punch, pid::onset, pid::recovery, pid::adaptiveRelease, pid::staticFit137, pid::subAmount,
                            pid::subFrequency, pid::stereolink })
        restore (id);
    for (int band = 0; band < numBands; ++band)
        for (const auto* field : { pid::thrDown, pid::thrUp, pid::downAmt, pid::upAmt,
                                   pid::attack, pid::release, pid::bandDepth, pid::gain,
                                   pid::dynBypass, pid::upBypass, pid::downBypass, pid::detector,
                                   pid::upKnee, pid::downKnee, pid::maxReduction })
            restore (bandId (band, field));

    switch (index)
    {
        case 1:
            setParam (pid::depth, 34.0f);
            setParam (pid::upward, 55.0f);
            setParam (pid::downward, 55.0f);
            setParam (pid::guard, 1.0f);
            setParam (pid::limitUp, 1.0f);
            setParam (pid::maxUp, 12.0f);
            break;
        case 2:
            setParam (pid::depth, 64.0f);
            setParam (pid::upward, 40.0f);
            setParam (pid::punch, 60.0f);
            setParam (pid::subAmount, 25.0f);
            break;
        case 3:
            setParam (pid::time, timeParamFromPercent (65.0f));
            for (int band = 0; band < numBands; ++band)
            {
                setParam (bandId (band, pid::thrUp), -39.0f);
                setParam (bandId (band, pid::thrDown), -39.0f);
            }
            break;
        default:
            break;
    }
}

void OTTerProcessor::requestCharacter (int index)
{
    queueAuditionChange ([this, index]
    {
        if (otterMode) setOtterMode (false);
        const auto before = apvts.copyState();
        parameterUndo.beginNewTransaction ("Apply character");
        applyCharacter (index);
        recordParameterChanges (before);
        (void) apvts.copyState();
        parameterUndo.beginNewTransaction();
    });
}

void OTTerProcessor::setOtterMode (bool on)
{
    if (on == otterMode) return;
    otterMode = on;
    resetAutoGain = true;

    if (on)
    {
        getStateInformation (preOtterState);
        const int keep = currentPreset;
        applyPreset (1);
        currentPreset = keep;
    }
    else if (preOtterState.getSize() != 0)
    {
        setStateInformation (preOtterState.getData(), (int) preOtterState.getSize());
        preOtterState.reset();
    }
}

//==============================================================================
void OTTerProcessor::processBlock (AudioBuffer<float>& buffer, MidiBuffer&)
{
    processAudio (buffer, false);
}

void OTTerProcessor::processBlockBypassed (AudioBuffer<float>& buffer, MidiBuffer&)
{
    processAudio (buffer, true);
}

void OTTerProcessor::processAudio (AudioBuffer<float>& buffer, bool hostBypassed)
{
    ScopedNoDenormals noDenormals;
    // JUCE packs input buses in order. Aux channels are read-only and can sit
    // directly after a mono main channel, even in a two-channel buffer.
    const int mainChannels = jmin (getMainBusNumInputChannels(), buffer.getNumChannels());
    const int sideChannels = jmin (getChannelCountOfBus (true, 1), buffer.getNumChannels() - mainChannels);
    const float* sideLeft = sideChannels > 0 ? buffer.getReadPointer (mainChannels) : nullptr;
    const float* sideRight = sideChannels > 1 ? buffer.getReadPointer (mainChannels + 1) : nullptr;

    const int total = buffer.getNumSamples();
    lastHostBlock.store (total, std::memory_order_relaxed);
    for (int start = 0; start < total;)
    {
        const int count = jmin (maxBlock, total - start);
        processChunk (buffer, start, count, hostBypassed, mainChannels,
                      sideLeft != nullptr ? sideLeft + start : nullptr,
                      sideRight != nullptr ? sideRight + start : nullptr);
        start += count;
        auditionClock.fetch_add (count, std::memory_order_relaxed);
    }
}

static float blendAudio (float dry, float wet, float mix) noexcept
{
    if (mix <= 0.0f) return dry;
    if (mix >= 1.0f) return wet;
    return (1.0f - mix) * dry + mix * wet;
}

static void storeMax (std::atomic<float>& a, float v)
{
    // One writer. A concurrent UI exchange can only lower this value.
    auto previous = a.load (std::memory_order_relaxed);
    if (v > previous && ! a.compare_exchange_strong (previous, v, std::memory_order_relaxed))
        a.store (v, std::memory_order_relaxed);
}

void OTTerProcessor::processChunk (AudioBuffer<float>& buffer, int start, int n, bool hostBypassed,
                                   int numCh, const float* sideLeft, const float* sideRight)
{
    using namespace otter;
    if (numCh == 0) return;

    float* io[2] = { buffer.getWritePointer (0, start),
                     numCh > 1 ? buffer.getWritePointer (1, start) : nullptr };

    // --- mode switch -------------------------------------------------------
    const int mode = jlimit (0, 2, (int) pMode->load());
    const bool holdDry = forceAuditionDry.load (std::memory_order_acquire);
    const float bypass = hostBypassed || pBypass->load() > 0.5f || holdDry ? 1.0f : 0.0f;
    if (lastMode < 0)
        bypassSm.setCurrentAndTargetValue (bypass);
    else
        bypassSm.setTargetValue (bypass);
    const bool modeChanged = mode != lastMode;
    if (modeChanged && retiringFirBank >= 0)
        finishFirTransition();

    if (retiringFirBank < 0)
    {
        const int next = pendingFirBank.exchange (-1, std::memory_order_acquire);
        if (next >= 0)
        {
            retiringFirBank = activeFirBank;
            activeFirBank = next;
            if (modeChanged || mode == classic)
                finishFirTransition();
            else
            {
                // Fill the new FIR history before fading away the old response.
                firWarmup = tapsForMode (mode, sr) - 1;
                firTransition.setCurrentAndTargetValue (0.0f);
                firTransition.setTargetValue (1.0f);
            }
        }
    }

    if (modeChanged)
    {
        for (auto& v : subProtect) v.reset();
        lastMode = mode;
        if (mode != classic)
        {
            firBanks[activeFirBank].low[mode].reset();
            firBanks[activeFirBank].high[mode].reset();
            firBanks[activeFirBank].midToHighKey.reset();
        }
        lr1.reset(); lr2.reset(); ap2.reset();
        dryAp1.reset(); dryAp2.reset();
        cleanCrossover.reset();
        cleanRamp.setCurrentAndTargetValue (pCleanSplit->load() > 0.5f ? 1.0f : 0.0f);
        const int D = mode == classic ? 0 : (tapsForMode (mode, sr) - 1) / 2;
        dryDelay.reset(); wetDelay.reset();
        dryDelay.setDelay (D); wetDelay.setDelay (D);
        externalSidechain.reset (D);
        rawDelay.reset();
    }

    // Only switch rate once the control thread has updated host compensation.
    const int outputConfig = activeOutputConfig.load (std::memory_order_acquire);
    const int clipRate = outputConfig & 3;
    const auto limitMode = (OutputLimiter::Mode) ((outputConfig >> 2) & 3);
    const bool ahead = (outputConfig & 16) != 0;
    const bool aheadChanged = ahead != dynamicsLookaheadActive;
    if (modeChanged || clipRate != lastClipRate || limitMode != lastLimitMode || aheadChanged)
    {
        outputLimiter.reset();
        lastLimitMode = limitMode;
    }
    const float limitCeiling = limitMode != OutputLimiter::off
                             ? Decibels::decibelsToGain (pOutputLimitCeiling->load()) : 1.0f;
    if (modeChanged || aheadChanged)
    {
        for (auto& delay : dynamicsDelays) delay.reset();
        dryDelay.reset();
        rawDelay.reset();
        dynamicsLookaheadActive = ahead;
    }
    const int aheadSamples = ahead ? dynamicsDelays[0].getDelay() : 0;
    if (modeChanged || clipRate != lastClipRate || aheadChanged)
    {
        if (modeChanged || lastClipRate <= 0 || clipRate == 0 || aheadChanged) clipper.reset();
        // Keep the FIR wet crossover delay separate from dynamics lookahead.
        dryDelay.setDelay (wetDelay.getDelay() + aheadSamples);
        rawDelay.setDelay (dryDelay.getDelay() + (clipRate > 0 ? Clipper::latency : 0));
        cleanBlendDelay.reset();
        cleanBlendDelay.setDelay ((clipRate > 0 ? Clipper::latency : 0) + aheadSamples);
        lastClipRate = clipRate;
    }

    const bool msMode = pMS->load() > 0.5f && numCh == 2;

    if (resetAutoGain.exchange (false))
    {
        msDry = msOut = 0.0f;
        learnDryEnergy = learnWetEnergy = 0.0;
    }

    float* raw[2] = { rawBuf.getWritePointer (0), rawBuf.getWritePointer (1) };
    float* dry[2] = { dryBuf.getWritePointer (0), dryBuf.getWritePointer (1) };
    float* wet[2] = { wetBuf.getWritePointer (0), wetBuf.getWritePointer (1) };
    float* band[numBands][2];
    for (int b = 0; b < numBands; ++b)
        for (int c = 0; c < 2; ++c)
            band[b][c] = bandBuf[b].getWritePointer (c);

    // --- input gain, dry path, M/S encode --------------------------------
    inSm.setTargetValue (Decibels::decibelsToGain (pIn->load()));
    float inPk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        const float g = inSm.getNextValue();
        const float rawL = sanitiseSample (io[0][i]);
        const float rawR = numCh > 1 ? sanitiseSample (io[1][i]) : rawL;
        const float l = rawL * g;
        const float r = rawR * g;
        inPk = jmax (inPk, std::abs (l), std::abs (r));

        if (msMode) { wet[0][i] = 0.5f * (l + r); wet[1][i] = 0.5f * (l - r); }
        else        { wet[0][i] = l;              wet[1][i] = r; }

        raw[0][i] = rawDelay.process (0, rawL);
        raw[1][i] = rawDelay.process (1, rawR);
        dry[0][i] = dryDelay.process (0, l);
        dry[1][i] = dryDelay.process (1, r);
    }

    // --- crossover ---------------------------------------------------------
    if (mode == classic)
    {
        float f1, f2;
        getCrossoverFreqs (f1, f2);
        lr1.setCutoffFrequency (f1);
        lr2.setCutoffFrequency (f2);
        ap2.setCutoffFrequency (f2);
        dryAp1.setCutoffFrequency (f1);
        dryAp2.setCutoffFrequency (f2);

        cleanCrossover.setCutoffs (f1, f2);
        cleanCrossover.setMidSide (msMode);
        cleanRamp.setTargetValue (pCleanSplit->load() > 0.5f ? 1.0f : 0.0f);
        for (int i = 0; i < n; ++i)
        {
            cleanCrossover.advance();
            const float blend = cleanRamp.getNextValue();
            cleanBlendForDry[(size_t) i] = cleanBlendDelay.getDelay() > 0 ? cleanBlendDelay.process (0, blend) : blend;
            for (int c = 0; c < 2; ++c)
            {
                const float input = wet[c][i];
                float lo, hi, mid, top;
                lr1.processSample (c, input, lo, hi);
                const float classicLow = ap2.processSample (c, lo);
                lr2.processSample (c, hi, mid, top);
                const auto clean = cleanCrossover.process (c, input);
                band[0][c][i] = blendAudio (classicLow, clean.low, blend);
                band[1][c][i] = blendAudio (mid, clean.mid, blend);
                band[2][c][i] = blendAudio (top, clean.high, blend);
            }
        }
    }
    else
    {
        auto& current = firBanks[activeFirBank];
        current.low[mode].process (wetBuf, bandBuf[0], n);
        current.high[mode].process (wetBuf, bandBuf[2], n);

        if (retiringFirBank >= 0)
        {
            auto& previous = firBanks[retiringFirBank];
            previous.low[mode].process (wetBuf, firOldLow, n);
            previous.high[mode].process (wetBuf, firOldHigh, n);
            const float* oldLo[] { firOldLow.getReadPointer (0), firOldLow.getReadPointer (1) };
            const float* oldHi[] { firOldHigh.getReadPointer (0), firOldHigh.getReadPointer (1) };

            const int warmup = jmin (firWarmup, n);
            firWarmup -= warmup;
            for (int i = 0; i < n; ++i)
            {
                const float mix = i < warmup ? 0.0f : firTransition.getNextValue();
                firBankMix[(size_t) i] = mix;
                for (int c = 0; c < 2; ++c)
                {
                    band[0][c][i] = oldLo[c][i] + mix * (band[0][c][i] - oldLo[c][i]);
                    band[2][c][i] = oldHi[c][i] + mix * (band[2][c][i] - oldHi[c][i]);
                }
            }
        }

        // MID is the exact complement, so the three bands always sum to the delayed input.
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
                band[1][c][i] = wetDelay.process (c, wet[c][i]) - band[0][c][i] - band[2][c][i];
    }

    if (ahead)
    {
        // Keep the current crossover output for detection, while the actual
        // signal, including any Sub Protect contribution, uses delayed audio.
        for (int b = 0; b < numBands; ++b)
            for (int c = 0; c < 2; ++c)
            {
                auto* detector = lookaheadDetector[b].getWritePointer (c);
                for (int i = 0; i < n; ++i)
                {
                    const float x = band[b][c][i];
                    detector[i] = x;
                    band[b][c][i] = dynamicsDelays[b].process (c, x);
                }
            }
    }
    stereoLinkSm.setTargetValue (pStereolink->load() * 0.01f);
    auto* stereoLinks = stereoLinkBuffer.data();
    for (int i = 0; i < n; ++i)
        stereoLinks[i] = stereoLinkSm.getNextValue();

    for (int b = 0; b < numBands; ++b)
    {
        const auto& params = shapeParams[b];
        bandShapes[b].update (params.up->load(), params.down->load(), params.limit->load());
    }

    // --- band compression --------------------------------------------------
    updateProtection (false);
    const int instances = jlimit (1, maxInstances, (int) std::lround (pInstances->load()));
    const float subAmount = pSubAmount->load() * 0.01f, subFrequency = pSubFrequency->load();
    subProtectActive = false;
    for (int inst = 0; inst < instances; ++inst)
        if (subProtect[inst].beginBlock (subAmount, subFrequency)) subProtectActive = true;
    const int engine = jlimit (0, 1, (int) pEngine->load());
    const float guardTarget = mode != classic && engine == ottModel && pFirHighGuard->load() > 0.5f ? 1.0f : 0.0f;
    if (guardTarget > 0.0f && (engine != lastEngine || (firGuardMix.getCurrentValue() == 0.0f && ! firGuardMix.isSmoothing())))
    {
        firBanks[activeFirBank].midToHighKey.reset();
        if (retiringFirBank >= 0) firBanks[retiringFirBank].midToHighKey.reset();
    }
    if (modeChanged || engine != lastEngine)
        firGuardMix.setCurrentAndTargetValue (guardTarget);
    else
        firGuardMix.setTargetValue (guardTarget);
    if (engine != lastEngine)
    {
        if (lastEngine >= 0)
            externalSidechain.clearSelection();
        lastEngine = engine;
        for (auto& row : comps)
            for (auto& c : row) c.reset();
        for (auto& row : modelBands)
            for (auto& c : row) c.reset();
        snapModelSmoothers();
        depthSm.setCurrentAndTargetValue (pDepth->load() * 0.01f);
    }

    bool anySolo = false;
    for (auto& bp : bandP) anySolo = anySolo || bp.solo->load() > 0.5f;

    for (int b = 0; b < numBands; ++b)
    {
        auto& p = bandP[b]; auto& sm = bandControl[b];
        sm.depth.setTargetValue (p.depth->load() * 0.01f);
        sm.dynamic.setTargetValue (p.dynBypass->load() > 0.5f ? 0.0f : 1.0f);
        sm.up.setTargetValue (p.upBypass->load() > 0.5f ? 0.0f : 1.0f);
        sm.down.setTargetValue (p.downBypass->load() > 0.5f ? 0.0f : 1.0f);
        sm.audible.setTargetValue (p.mute->load() <= 0.5f && (! anySolo || p.solo->load() > 0.5f) ? 1.0f : 0.0f);
    }

    if (engine == ottModel)
    {
        float keyLow, keyHigh;
        getCrossoverFreqs (keyLow, keyHigh);
        sidechainPreparedThisChunk = externalSidechain.process (sideLeft, sideRight, n,
                                                               pExternalSidechain->load() > 0.5f,
                                                               msMode, keyLow, keyHigh);
        float det[numBands][maxInstances], pk[numBands], up[numBands], down[numBands];
        processModelBands (band, n, msMode, stereoLinks, det, pk, up, down);
        for (int b = 0; b < numBands; ++b)
        {
            storeMax (meters.bandUp[b], up[b]);
            storeMax (meters.bandDown[b], down[b]);
            for (int inst = 0; inst < instances; ++inst)
            {
                protection[b][inst].observeFloor (det[b][inst], n);
                storeMax (meters.bandDet[b], det[b][inst]);
            }
            storeMax (meters.bandOut[b], Decibels::gainToDecibels (pk[b], -120.0f));
        }
    }
    else
    {
        const float timeMult = std::pow (10.0f, (pTime->load() - 50.0f) / 50.0f);
        const float globalUp = pUp->load() * 0.01f, globalDown = pDown->load() * 0.01f;

        for (int b = 0; b < numBands; ++b)
        {
            auto& bp = bandP[b];
            BandComp::Settings s;
            s.thrDown = bp.thrDown->load();
            s.thrUp   = jmin (bp.thrUp->load(), s.thrDown);
            s.down    = bp.downAmt->load() * 0.01f * globalDown;
            s.up      = bp.upAmt->load() * 0.01f * globalUp;
            const float attS = jmax (0.01f, bp.attack->load() * timeMult) * 0.001f;
            const float relS = jmax (0.5f, bp.release->load() * timeMult) * 0.001f;
            s.attCoef = (float) std::exp (-1.0 / (attS * sr));
            s.relCoef = (float) std::exp (-1.0 / (relS * sr));
            s.gain    = Decibels::decibelsToGain (bp.gain->load());
            s.linked  = ! msMode;

            float outPk = 0.0f, up = 0.0f, down = 0.0f;
            float detPeak[maxInstances];
            for (int inst = 0; inst < maxInstances; ++inst) detPeak[inst] = -120.0f;
            const float baseUp = s.up, baseDown = s.down;
            for (int off = 0; off < n; off += 32)
            {
                s.coupling = msMode ? nullptr : stereoLinks + off;
                if (dynamicsLookaheadActive)
                {
                    s.lookaheadL = lookaheadDetector[b].getReadPointer (0, off);
                    s.lookaheadR = lookaheadDetector[b].getReadPointer (1, off);
                }
                const int count = jmin (32, n - off);
                s.shape = bandShapes[b].skip (count);
                auto& control = bandControl[b];
                const float amount = control.depth.skip (count);
                s.dynamic = control.dynamic.skip (count);
                const float stepUp = baseUp * amount * control.up.skip (count);
                const float stepDown = baseDown * amount * control.down.skip (count);
                for (int inst = 0; inst < instances; ++inst)
                {
                    BandComp::Settings si = s;
                    si.up = stepUp;
                    si.down = stepDown;
                    si.protection = &protection[b][inst];
                    si.subProtect = b == 0 && subProtectActive ? &subProtect[inst] : nullptr;
                    if (inst > 0)
                    {
                        si.lookaheadL = nullptr;
                        si.lookaheadR = nullptr;
                    }
                    float d, pk;
                    comps[b][inst].process (band[b][0] + off, band[b][1] + off, count, si, d, pk, &up, &down);
                    detPeak[inst] = jmax (detPeak[inst], d);
                    outPk = jmax (outPk, pk);
                }
            }
            storeMax (meters.bandUp[b], up);
            storeMax (meters.bandDown[b], down);
            for (int inst = 0; inst < instances; ++inst)
            {
                protection[b][inst].observeFloor (detPeak[inst], n);
                storeMax (meters.bandDet[b], detPeak[inst]);
            }
            storeMax (meters.bandOut[b], Decibels::gainToDecibels (outPk, -120.0f));
        }
    }

    // The guard uses both banks until the final sample of the crossfade.
    if (retiringFirBank >= 0 && ! firTransition.isSmoothing())
        finishFirTransition();

    // --- sum, decode, mix, auto gain, output -----------------------------
    // Legacy v1 used Depth as a dry/wet crossfade; in the OTT model Depth acts inside
    // the gain computer, so the wet signal is used as is.
    const bool depthIsMix = engine == legacyV1;
    depthSm.setTargetValue (pDepth->load() * 0.01f);
    outSm.setTargetValue (Decibels::decibelsToGain (pOut->load()));
    const bool deltaOn = pDelta->load() > 0.5f;
    const bool legacyDelta = deltaOn && pLegacydelta->load() > 0.5f;
    const bool measureAudition = ! deltaOn && auditionMatch.load (std::memory_order_relaxed);
    const bool applyAudition = measureAudition || auditionGain.isSmoothing() || auditionGain.getCurrentValue() != 1.0f;
    if (resetAuditionRms.exchange (false, std::memory_order_relaxed))
        auditionInputPower = auditionOutputPower = 0.0f;
    const bool autoOn  = pAuto->load() > 0.5f && ! legacyDelta;
    const bool clipOn  = pClip->load() > 0.5f;
    const auto clipCurve = (int) pClipCurve->load();
    hardClipBlend.setTargetValue (clipCurve == 1 ? 1.0f : 0.0f);
    saturationBlend.setTargetValue (clipCurve == 2 ? 1.0f : 0.0f);
    mixSm.setTargetValue (pMix->load() * 0.01f);
    phaseMatchSm.setTargetValue (pPhasematch->load() > 0.5f ? 1.0f : 0.0f);


    const int autoMode = (int) pAutomode->load();
    if (autoMode == autoLearn && lastAutoMode != autoLearn)
        learnDryEnergy = learnWetEnergy = 0.0;
    lastAutoMode = autoMode;

    const bool trackAutoGain = autoOn && pAutofreeze->load() <= 0.5f && autoMode != autoLearned;
    float adaptiveDb = adaptiveAutoGainDb.load (std::memory_order_relaxed);
    float learnedDb = learnedAutoGainDb.load (std::memory_order_relaxed);
    const float targetDb = autoMode == autoAdaptive ? adaptiveDb : learnedDb;
    const float targetGain = Decibels::decibelsToGain (autoOn ? targetDb : 0.0f);
    // Tiny detector drift must not keep restarting a 300 ms linear ramp.
    if (! trackAutoGain || std::abs (targetGain - autoSm.getTargetValue()) > 0.001f * targetGain)
        autoSm.setTargetValue (targetGain);

    if (msMode)
    {
        midTrimRamp.setTargetValue (Decibels::decibelsToGain (pMidTrim->load()));
        sideTrimRamp.setTargetValue (Decibels::decibelsToGain (pSideTrim->load()));
    }

    bool hasDrySignal = false, hasWetSignal = false;
    float nextMsDry = msDry, nextMsOut = msOut;
    double dryEnergy = 0.0, wetEnergy = 0.0;
    float outPk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        float wl = 0.0f, wr = 0.0f;
        for (int b = 0; b < numBands; ++b)
        {
            const float audible = bandControl[b].audible.getNextValue();
            wl += band[b][0][i] * audible;
            wr += band[b][1][i] * audible;
        }

        float l = wl, r = wr;
        if (msMode)
        {
            const float mid = wl * midTrimRamp.getNextValue();
            const float side = wr * sideTrimRamp.getNextValue();
            l = mid + side;
            r = mid - side;
        }

        const float d = depthIsMix ? depthSm.getNextValue() : 1.0f;
        float ol = dry[0][i] + d * (l - dry[0][i]);
        float orr = dry[1][i] + d * (r - dry[1][i]);
        if (legacyDelta) { ol -= dry[0][i]; orr -= dry[1][i]; }

        if (trackAutoGain)
        {
            const float drySquare = 0.5f * (dry[0][i] * dry[0][i] + dry[1][i] * dry[1][i]);
            const float wetSquare = 0.5f * (ol * ol + orr * orr);
            hasDrySignal |= drySquare > 1.0e-8f;
            hasWetSignal |= wetSquare > 0.0f;
            if (autoMode == autoLearn)
            {
                dryEnergy += drySquare;
                wetEnergy += wetSquare;
            }
            else
            {
                nextMsDry += (1.0f - autoCoef) * (drySquare - nextMsDry);
                nextMsOut += (1.0f - autoCoef) * (wetSquare - nextMsOut);
            }
        }

        const float g = autoSm.getNextValue() * outSm.getNextValue();
        ol *= g;
        orr *= g;
        const float hard = hardClipBlend.getNextValue();
        const float saturation = saturationBlend.getNextValue();
        ol = clipper.process (0, ol, clipRate, clipOn, hard, saturation);
        orr = clipper.process (1, orr, clipRate, clipOn, hard, saturation);

        const float phaseMatch = phaseMatchSm.getNextValue();
        const float rawL = raw[0][i], rawR = raw[1][i];
        float matchedL = rawL, matchedR = rawR;
        if (mode == classic)
        {
            const float blend = cleanBlendForDry[(size_t) i];
            matchedL = blendAudio (dryAp2.processSample (0, dryAp1.processSample (0, rawL)), rawL, blend);
            matchedR = blendAudio (dryAp2.processSample (1, dryAp1.processSample (1, rawR)), rawR, blend);
        }
        const float mixDryL = blendAudio (rawL, matchedL, phaseMatch);
        const float mixDryR = blendAudio (rawR, matchedR, phaseMatch);
        const float mix = mixSm.getNextValue();
        const bool limitDeltaReference = limitMode != OutputLimiter::off && deltaOn && ! legacyDelta;
        // Delta also includes the change that the limiter makes to the normal mix.
        const float programL = limitDeltaReference ? blendAudio (mixDryL, ol, mix) : 0.0f;
        const float programR = limitDeltaReference ? blendAudio (mixDryR, orr, mix) : 0.0f;
        if (deltaOn)
        {
            // The common parallel-dry portion cancels. The remaining reference
            // follows the match of the wet crossover and Legacy Depth blend.
            if (! legacyDelta)
            {
                ol -= blendAudio (rawL, matchedL, d);
                orr -= blendAudio (rawR, matchedR, d);
            }
            ol *= mix;
            orr *= mix;
        }
        else
        {
            ol = blendAudio (mixDryL, ol, mix);
            orr = blendAudio (mixDryR, orr, mix);
        }

        if (applyAudition && ! deltaOn)
            matchAuditionSample (ol, orr, rawL, rawR, measureAudition && (bypass < 1.0f || holdDry));
        float bypassL = rawL, bypassR = rawR;
        if (limitMode != OutputLimiter::off)
        {
            const auto limited = outputLimiter.process ({ limitDeltaReference ? programL : ol,
                                                          limitDeltaReference ? programR : orr,
                                                          ol, orr, rawL, rawR, mix > 0.0f && ! legacyDelta,
                                                          limitDeltaReference }, limitCeiling, limitMode);
            ol = limited.monitorL;
            orr = limited.monitorR;
            bypassL = limited.dryL;
            bypassR = limited.dryR;
        }
        const float bypassValue = bypassSm.getNextValue();
        ol = blendAudio (ol, bypassL, bypassValue);
        orr = blendAudio (orr, bypassR, bypassValue);

        outPk = jmax (outPk, std::abs (ol), std::abs (orr));
        io[0][i] = ol;
        if (numCh > 1) io[1][i] = orr;
    }

    // A completely muted wet path gives no valid gain comparison. Accept any
    // nonzero wet signal so legitimate heavy attenuation still gets measured.
    if (deltaOn) auditionGain.skip (n);
    if (applyAudition || measureAudition) finishAuditionChunk (measureAudition);
    atAuditionDry.store (holdDry && bypassSm.getCurrentValue() == 1.0f, std::memory_order_release);

    if (hasDrySignal && hasWetSignal)
    {
        auto compensation = [] (double dry, double wet)
        {
            return (float) jlimit (-24.0, 24.0, 10.0 * std::log10 ((dry + 1.0e-20) / (wet + 1.0e-20)));
        };
        if (autoMode == autoLearn)
        {
            learnDryEnergy += dryEnergy;
            learnWetEnergy += wetEnergy;
            learnedAutoGainDb.compare_exchange_strong (learnedDb, compensation (learnDryEnergy, learnWetEnergy),
                                                       std::memory_order_relaxed);
        }
        else
        {
            msDry = nextMsDry;
            msOut = nextMsOut;
            if (msDry > 1.0e-8f)
                adaptiveAutoGainDb.compare_exchange_strong (adaptiveDb, compensation (msDry, msOut),
                                                            std::memory_order_relaxed);
        }
    }
    meters.autoGainDb.store (Decibels::gainToDecibels (autoSm.getCurrentValue()), std::memory_order_relaxed);

    storeMax (meters.in, Decibels::gainToDecibels (inPk, -120.0f));
    storeMax (meters.out, Decibels::gainToDecibels (outPk, -120.0f));
}

//==============================================================================
void OTTerProcessor::getStateInformation (MemoryBlock& destData)
{
    const ScopedLock lock (settingsLock);
    auto state = apvts.copyState();
    state.setProperty ("stateVersion", otter::stateVersion, nullptr);
    state.setProperty ("learnedAutoGainDb", learnedAutoGainDb.load(), nullptr);
    state.setProperty ("adaptiveAutoGainDb", adaptiveAutoGainDb.load(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void OTTerProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    const ScopedLock lock (settingsLock);
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto state = ValueTree::fromXml (*xml);
    const int version = state.getProperty ("stateVersion", 1);
    // Before v4 both FIR modes used the isolated HIGH key. Migrate the
    // inactive comparison too, so selecting A/B cannot inherit a newer value.
    if (version < 4)
    {
        const auto preserveKey = [] (ValueTree tree)
        {
            auto guard = tree.getChildWithProperty ("id", otter::pid::firHighGuard);
            if (! guard.isValid())
            {
                guard = ValueTree ("PARAM", { { "id", otter::pid::firHighGuard } });
                tree.appendChild (guard, nullptr);
            }
            guard.setProperty ("value", 0.0f, nullptr);
        };
        preserveKey (state);
        for (auto child : state)
            if (child.hasType ("COMPARE_SLOT")) preserveKey (child);
    }
    // APVTS otherwise retains the previous value for absent parameters on reuse.
    for (auto* parameter : getParameters())
        if (auto* p = dynamic_cast<RangedAudioParameter*> (parameter))
            if (! state.getChildWithProperty ("id", p->paramID).isValid())
                state.appendChild (ValueTree ("PARAM", { { "id", p->paramID },
                    { "value", p->convertFrom0to1 (p->getDefaultValue()) } }), nullptr);
    auto loadCompensation = [&state] (const char* name)
    {
        const float db = state.getProperty (name, 0.0f);
        return std::isfinite (db) ? jlimit (-24.0f, 24.0f, db) : 0.0f;
    };
    learnedAutoGainDb.store (loadCompensation ("learnedAutoGainDb"));
    adaptiveAutoGainDb.store (loadCompensation ("adaptiveAutoGainDb"));
    apvts.replaceState (state);
    parameterUndo.clearUndoHistory();
    std::fill (openGestures.begin(), openGestures.end(), false);
    gestureCount = 0;
    currentPreset.store ((int) state.getProperty ("comparisonPreset", 0));
    resetAutoGain.store (true);

    // Migration: OTTer 1.0 states have no version and no engine parameter. Keep them
    // on the 1.0 compressor so saved projects sound as they did.
    if (version < 2)
        if (auto* p = apvts.getParameter (otter::pid::engine))
            p->setValueNotifyingHost (p->convertTo0to1 ((float) otter::legacyV1));

    // The existing Delta ID remains automatable. Older projects keep its original reference.
    if (version < 3)
        apvts.getParameter (otter::pid::legacydelta)->setValueNotifyingHost (1.0f);
    auditionStateGeneration.fetch_add (1, std::memory_order_release);
}

AudioProcessorEditor* OTTerProcessor::createEditor()
{
    return new OTTerEditor (*this);
}

AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OTTerProcessor();
}
