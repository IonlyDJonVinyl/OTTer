#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include "dsp/Dsp.h"
#include "dsp/ExternalSidechain.h"
#include "dsp/Fir.h"
#include "dsp/Clipper.h"
#include "dsp/CleanSplit.h"
#include "dsp/OutputLimiter.h"
#include "dsp/OttModel.h"

namespace otter
{
namespace pid
{
    inline constexpr const char* externalSidechain = "externalSidechain";
    inline constexpr const char* depth    = "depth";
    inline constexpr const char* time     = "time";
    inline constexpr const char* upward   = "upward";
    inline constexpr const char* downward = "downward";
    inline constexpr const char* inGain   = "in";
    inline constexpr const char* outGain  = "out";
    inline constexpr const char* mode     = "mode";
    inline constexpr const char* xlow     = "xlow";
    inline constexpr const char* xhigh    = "xhigh";
    inline constexpr const char* ms       = "ms";
    inline constexpr const char* autoGain = "autogain";
    inline constexpr const char* clip     = "clip";
    inline constexpr const char* delta    = "delta";
    inline constexpr const char* engine   = "engine";   // added in state version 2

    inline constexpr const char* adaptiveGuard = "adaptiveGuard";
    inline constexpr const char* guard = "guard";
    inline constexpr const char* limitUp = "limitUp";
    inline constexpr const char* maxUp = "maxUp";
    inline constexpr const char* noiseFloor = "noiseFloor";
    inline constexpr const char* noiseRange = "noiseRange";
    inline constexpr const char* punch = "punch";
    inline constexpr const char* onset = "onset";
    inline constexpr const char* recovery = "recovery";
    inline constexpr const char* mix = "mix";
    inline constexpr const char* phasematch = "phasematch";
    inline constexpr const char* autofreeze = "autofreeze";
    inline constexpr const char* automode = "automode";
    inline constexpr const char* bypass = "bypass";
    inline constexpr const char* legacydelta = "legacydelta";
    inline constexpr const char* stereolink = "stereolink";
    inline constexpr const char* bandDepth = "banddepth";
    inline constexpr const char* dynBypass = "dynbypass";
    inline constexpr const char* upBypass = "upbypass";
    inline constexpr const char* downBypass = "downbypass";
    inline constexpr const char* mute = "mute";
    inline constexpr const char* adaptiveRelease = "adaptiveRelease";
    inline constexpr const char* detector = "detector";
    inline constexpr const char* subAmount = "subamount";
    inline constexpr const char* subFrequency = "subfrequency";
    inline constexpr const char* clipCurve = "clipCurve";
    inline constexpr const char* clipRate = "clipRate";
    inline constexpr const char* firSlope = "firSlope";
    inline constexpr const char* midTrim = "midtrim";
    inline constexpr const char* sideTrim = "sidetrim";
    inline constexpr const char* upKnee = "upknee";
    inline constexpr const char* downKnee = "downknee";
    inline constexpr const char* maxReduction = "maxreduction";
    inline constexpr const char* outputLimitMode = "outputLimitMode";
    inline constexpr const char* outputLimitCeiling = "outputLimitCeiling";
    inline constexpr const char* cleanSplit = "cleanSplit";
    inline constexpr const char* dynamicsLookahead = "dynamicsLookahead";
    inline constexpr const char* staticFit137 = "staticFit137";
    inline constexpr const char* instances = "instances";
    inline constexpr const char* firHighGuard = "firHighGuard";
    // per band suffixes
    inline constexpr const char* thrDown = "thrdown";
    inline constexpr const char* thrUp   = "thrup";
    inline constexpr const char* downAmt = "downamt";
    inline constexpr const char* upAmt   = "upamt";
    inline constexpr const char* attack  = "att";
    inline constexpr const char* release = "rel";
    inline constexpr const char* gain    = "gain";
    inline constexpr const char* solo    = "solo";
}

inline constexpr int numBands = 3;
inline constexpr int maxInstances = 20;
inline const char* const bandKeys[numBands]  = { "low", "mid", "high" };
inline const char* const bandNames[numBands] = { "LOW", "MID", "HIGH" };

inline juce::String bandId (int band, const char* suffix) { return juce::String (bandKeys[band]) + "_" + suffix; }

enum Mode { linearHQ = 0, linearLite = 1, classic = 2 };
enum AutoGainMode { autoAdaptive, autoLearn, autoLearned };

// Dynamics engine. ottModel = the measured OTT 1.3.1 model (default);
// legacyV1 = OTTer 1.0's compressor, kept so projects saved with 1.0 sound the same.
enum Engine { ottModel = 0, legacyV1 = 1 };

// v1 was untagged. v2 added the engine. v3 defaults to crossover-matched Delta.
// v4 enables FIR High Guard on new instances. Older projects retain their detector.
inline constexpr int stateVersion = 4;

// The Time parameter (0-100, default 50) as OTT's Time in percent (0-1000 %, default 100 %):
// linear 0-100 % on the lower half, exponential 100-1000 % on the upper half.
float timePercent (float timeParam);
float timeParamFromPercent (float percent);

int tapsForMode (int mode, double sampleRate); // 0 for classic
} // namespace otter

//==============================================================================
class OTTerProcessor : public juce::AudioProcessor, private juce::Timer,
                       private juce::AudioProcessorParameter::Listener
{
public:
    OTTerProcessor();
    ~OTTerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "PEPPY OTTer"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();

    // Prepares and publishes a complete FIR bank when one is available.
    // Call from the control thread, outside audio processing.
    void rebuildCrossoverNow();
    void updateReportedLatency();

    // Presets (not parameters): reset to defaults, then apply overrides.
    static juce::StringArray getPresetNames();
    void applyPreset (int index);
    std::atomic<int> currentPreset { 0 };

    // "Certified Otter Mode": snapshot current settings, go fully cooked; off restores.
    void setOtterMode (bool on);
    bool isOtterMode() const { return otterMode; }

    juce::UndoManager parameterUndo;
    juce::AudioProcessorValueTreeState apvts;

    // Editor actions enter on the message thread.
    void requestPreset (int index);
    void requestCharacter (int index);
    void applyCharacter (int index);
    void queueAuditionChange (std::function<void()> action);
    void selectComparison (int slot);
    void copyComparison (int from);
    void undoComparison (bool redo);
    int currentComparison() const;
    bool auditionChangePending() const;
    bool canUndoComparison (bool redo);
    void setAuditionMatch (bool enabled) noexcept;
    bool getAuditionMatch() const noexcept;
    float getAuditionGainDb() const noexcept;

    struct Meters
    {
        std::atomic<float> bandDet[otter::numBands];  // detector level, dB
        std::atomic<float> bandUp[otter::numBands] {}, bandDown[otter::numBands] {};
        std::atomic<float> bandOut[otter::numBands];  // output peak, dB
        std::atomic<float> in { -120.0f }, out { -120.0f }, autoGainDb { 0.0f };
        Meters() { for (int b = 0; b < otter::numBands; ++b) { bandUp[b] = bandDown[b] = 0.0f; bandDet[b] = -120.0f; bandOut[b] = -120.0f; } }
    } meters;
    std::atomic<int> lastHostBlock { 0 };
    std::atomic<float> preparedSampleRate { 0 };

private:
    void timerCallback() override;
    void serviceAudition();
    void parameterValueChanged (int, float) override {}
    void parameterGestureChanged (int index, bool starting) override;
    void recordParameterEdit (juce::AudioProcessorParameter& param, float oldValue, float newValue);
    void recordParameterChanges (const juce::ValueTree& before);
    mutable juce::CriticalSection settingsLock;
    std::vector<float> gestureValues;
    std::vector<bool> openGestures;
    int gestureCount = 0;
    bool applyingSettings = false;
    void applyComparisonSlot (const juce::ValueTree&);
    juce::ValueTree captureComparisonSlot (int slot);
    void storeComparisonSlot (const juce::ValueTree&);
    void prepareAudition();
    void matchAuditionSample (float& left, float& right, float dryL, float dryR, bool measure);
    void finishAuditionChunk (bool measure);

    std::function<void()> pendingAuditionChange;
    std::atomic<int> auditionStateGeneration { 0 };
    int pendingAuditionGeneration = 0;
    std::atomic<bool> forceAuditionDry { false }, atAuditionDry { false };
    std::atomic<bool> auditionMatch { false }, resetAuditionRms { false };
    std::atomic<int> auditionClock { 0 }, auditionHoldFrames { 14400 };
    std::atomic<float> auditionGainDb { 0.0f };
    int lastAuditionClock = 0, quietAuditionTicks = 0, auditionReleaseClock = 0;
    bool auditionHolding = false;
    float auditionInputPower = 0, auditionOutputPower = 0, auditionCoefficient = 0;
    juce::SmoothedValue<float> auditionGain;
    void processAudio (juce::AudioBuffer<float>& buffer, bool hostBypassed);
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int num, bool hostBypassed,
                       int mainChannels, const float* sideLeft, const float* sideRight);
    void getCrossoverFreqs (float& f1, float& f2) const;
    void prepareFirBank (int bank, float f1, float f2, int slope);
    void finishFirTransition() noexcept;

    struct BandParams
    {
        std::atomic<float>* thrDown; std::atomic<float>* thrUp;
        std::atomic<float>* downAmt; std::atomic<float>* upAmt;
        std::atomic<float>* attack;  std::atomic<float>* release;
        std::atomic<float>* gain;    std::atomic<float>* solo;
        std::atomic<float>* detector;
        std::atomic<float>* depth; std::atomic<float>* dynBypass;
        std::atomic<float>* upBypass; std::atomic<float>* downBypass; std::atomic<float>* mute;
    } bandP[otter::numBands];

    std::atomic<float>* pDepth; std::atomic<float>* pTime;
    std::atomic<float>* pUp;    std::atomic<float>* pDown;
    std::atomic<float>* pIn;    std::atomic<float>* pOut;
    std::atomic<float>* pMode;  std::atomic<float>* pXLow; std::atomic<float>* pXHigh;
    std::atomic<float>* pMS;    std::atomic<float>* pAuto; std::atomic<float>* pClip; std::atomic<float>* pDelta;
    std::atomic<float>* pGuard;
    std::atomic<float>* pAdaptiveGuard;
    std::atomic<float>* pLimitUp;
    std::atomic<float>* pMaxUp;
    std::atomic<float>* pNoiseFloor;
    std::atomic<float>* pNoiseRange;
    std::atomic<float>* pPunch;
    std::atomic<float>* pOnset;
    std::atomic<float>* pRecovery;
    std::atomic<float>* pMix;
    std::atomic<float>* pPhasematch;
    std::atomic<float>* pAutofreeze;
    std::atomic<float>* pAutomode;
    std::atomic<float>* pBypass;
    std::atomic<float>* pLegacydelta;
    std::atomic<float>* pStereolink;
    std::atomic<float>* pClipRate;
    std::atomic<float>* pClipCurve;
    juce::SmoothedValue<float> hardClipBlend, saturationBlend;
    std::atomic<float>* pDynamicsLookahead;
    otter::SimpleDelay dynamicsDelays[otter::numBands];
    juce::AudioBuffer<float> lookaheadDetector[otter::numBands];
    bool dynamicsLookaheadActive = false;
    std::atomic<float>* pCleanSplit;
    std::atomic<float>* pFirSlope;
    std::atomic<float>* pOutputLimitMode;
    std::atomic<float>* pOutputLimitCeiling;
    std::atomic<float>* pAdaptiveRelease;
    std::atomic<float>* pStaticFit137;
    std::atomic<float>* pSubAmount;
    std::atomic<float>* pSubFrequency;
    std::atomic<float>* pInstances;
    std::atomic<float>* pFirHighGuard;
    otter::SubProtect subProtect[otter::maxInstances];
    bool subProtectActive = false;
    std::atomic<float>* pEngine;
    std::atomic<float>* pExternalSidechain;
    otter::ExternalSidechain externalSidechain;
    bool sidechainPreparedThisChunk = false;
    std::atomic<float>* pMidTrim;
    std::atomic<float>* pSideTrim;
    juce::SmoothedValue<float> midTrimRamp, sideTrimRamp;

    struct BandShapeParams
    {
        std::atomic<float>* up;
        std::atomic<float>* down;
        std::atomic<float>* limit;
    } shapeParams[otter::numBands];
    otter::BandShapeSmoothers bandShapes[otter::numBands];

    // The control thread builds a free bank. The audio thread owns active and retiring banks.
    // Only the two atomic indices transfer ownership between threads.
    struct FirBank
    {
        otter::Fir low[2], high[2]; // Mode indices are HQ and Lite.
        juce::dsp::LinkwitzRileyFilter<float> midToHighKey;
    };
    juce::SmoothedValue<float> firGuardMix;
    std::vector<float> firBankMix;
    static constexpr int modelStep = 32;
    float highKeyPower[otter::maxInstances][2][modelStep];
    FirBank firBanks[2];
    std::atomic<int> freeFirBank { -1 }, pendingFirBank { -1 };
    int activeFirBank = 0, retiringFirBank = -1, firWarmup = 0;
    juce::SmoothedValue<float> firTransition;
    juce::AudioBuffer<float> firOldLow, firOldHigh;

    // Classic crossover
    juce::dsp::LinkwitzRileyFilter<float> lr1, lr2, ap2, dryAp1, dryAp2;
    otter::CleanSplit cleanCrossover;
    juce::SmoothedValue<float> cleanRamp;
    otter::SimpleDelay cleanBlendDelay;
    std::vector<float> cleanBlendForDry;

    otter::SimpleDelay dryDelay, wetDelay, rawDelay;
    otter::Protection protection[otter::numBands][otter::maxInstances];
    void updateProtection (bool snap);
    otter::BandComp comps[otter::numBands][otter::maxInstances];

    // OTT model engine, with its parameters smoothed (applied in 32-sample steps)
    otter::ottmodel::Band modelBands[otter::numBands][otter::maxInstances];
    struct ModelSmooth { juce::SmoothedValue<float> tu, td, up, down, gainDb; } modelSm[otter::numBands];
    juce::SmoothedValue<float> modelDepth, modelUp, modelDown, modelFit;
    struct BandControlSmooth { juce::SmoothedValue<float> depth, dynamic, up, down, audible; } bandControl[otter::numBands];
    int lastEngine = -1;
    void processModelBands (float* band[otter::numBands][2], int n, bool msMode, const float* stereoLinks,
                            float detDb[otter::numBands][otter::maxInstances], float* outPk, float* up, float* down);
    void snapModelSmoothers();

    juce::AudioBuffer<float> rawBuf, dryBuf, wetBuf, bandBuf[otter::numBands];
    std::vector<float> stereoLinkBuffer;
    juce::SmoothedValue<float> stereoLinkSm;
    juce::SmoothedValue<float> mixSm, phaseMatchSm, bypassSm;
    juce::SmoothedValue<float> inSm, outSm, depthSm, autoSm;

    double sr = 48000.0;
    int maxBlock = 512;
    int lastMode = -1, lastClipRate = -1;
    otter::Clipper clipper;
    otter::OutputLimiter outputLimiter;
    int lastLimitMode = -1;
    std::atomic<int> activeOutputConfig { 0 }; // clip rate bits 0–1, limiter bits 2–3, dynamics lookahead bit 4
    float msDry = 0.0f, msOut = 0.0f, autoCoef = 0.0f;

    void setParam (const juce::String& id, float value);
    juce::MemoryBlock preOtterState;
    bool otterMode = false;
    std::atomic<bool> resetAutoGain { false };
    std::atomic<float> adaptiveAutoGainDb { 0.0f }, learnedAutoGainDb { 0.0f };
    double learnDryEnergy = 0.0, learnWetEnergy = 0.0;
    int lastAutoMode = otter::autoAdaptive;

    juce::CriticalSection designLock;
    float loadedF1 = -1.0f, loadedF2 = -1.0f;
    int loadedFirSlope = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OTTerProcessor)
};
