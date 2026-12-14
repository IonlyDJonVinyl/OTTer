#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include <atomic>
#include "dsp/Dsp.h"

namespace otter
{
namespace pid
{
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
inline const char* const bandKeys[numBands]  = { "low", "mid", "high" };
inline const char* const bandNames[numBands] = { "LOW", "MID", "HIGH" };

inline juce::String bandId (int band, const char* suffix) { return juce::String (bandKeys[band]) + "_" + suffix; }

enum Mode { linearHQ = 0, linearLite = 1, classic = 2 };

int tapsForMode (int mode, double sampleRate); // 0 for classic
} // namespace otter

//==============================================================================
class OTTerProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    OTTerProcessor();
    ~OTTerProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "OTTer"; }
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

    // Designs the FIR crossovers for the current settings and hands them to the
    // convolution engines. Not for the audio thread.
    void rebuildCrossoverNow();
    void updateReportedLatency();

    // Presets (not parameters): reset to defaults, then apply overrides.
    static juce::StringArray getPresetNames();
    void applyPreset (int index);
    int currentPreset = 0;

    // "Certified Otter Mode": snapshot current settings, go fully cooked; off restores.
    void setOtterMode (bool on);
    bool isOtterMode() const { return otterMode; }

    juce::AudioProcessorValueTreeState apvts;

    struct Meters
    {
        std::atomic<float> bandDet[otter::numBands];  // detector level, dB
        std::atomic<float> bandOut[otter::numBands];  // output peak, dB
        std::atomic<float> in { -120.0f }, out { -120.0f }, autoGainDb { 0.0f };
        Meters() { for (int b = 0; b < otter::numBands; ++b) { bandDet[b] = -120.0f; bandOut[b] = -120.0f; } }
    } meters;

private:
    void timerCallback() override;
    void processChunk (juce::AudioBuffer<float>& buffer, int start, int num);
    void getCrossoverFreqs (float& f1, float& f2) const;

    struct BandParams
    {
        std::atomic<float>* thrDown; std::atomic<float>* thrUp;
        std::atomic<float>* downAmt; std::atomic<float>* upAmt;
        std::atomic<float>* attack;  std::atomic<float>* release;
        std::atomic<float>* gain;    std::atomic<float>* solo;
    } bandP[otter::numBands];

    std::atomic<float>* pDepth; std::atomic<float>* pTime;
    std::atomic<float>* pUp;    std::atomic<float>* pDown;
    std::atomic<float>* pIn;    std::atomic<float>* pOut;
    std::atomic<float>* pMode;  std::atomic<float>* pXLow; std::atomic<float>* pXHigh;
    std::atomic<float>* pMS;    std::atomic<float>* pAuto; std::atomic<float>* pClip; std::atomic<float>* pDelta;

    // Linear phase crossover: [mode index 0 = HQ, 1 = Lite]
    juce::dsp::ConvolutionMessageQueue convQueue { 256 };
    std::unique_ptr<juce::dsp::Convolution> convLow[2], convHigh[2];

    // Classic crossover
    juce::dsp::LinkwitzRileyFilter<float> lr1, lr2, ap2;

    otter::SimpleDelay dryDelay, wetDelay;
    otter::BandComp comps[otter::numBands];

    juce::AudioBuffer<float> dryBuf, wetBuf, bandBuf[otter::numBands];
    juce::SmoothedValue<float> inSm, outSm, depthSm, autoSm;

    double sr = 48000.0;
    int maxBlock = 512;
    int lastMode = -1;
    float msDry = 0.0f, msOut = 0.0f, autoCoef = 0.0f;

    void setParam (const juce::String& id, float value);
    juce::ValueTree preOtterState;
    bool otterMode = false;
    std::atomic<bool> resetAutoGain { false };

    juce::CriticalSection designLock;
    float loadedF1 = -1.0f, loadedF2 = -1.0f;
    double loadedSr = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OTTerProcessor)
};
