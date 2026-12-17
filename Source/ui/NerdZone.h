#pragma once
#include "Widgets.h"

class OTTerProcessor;

namespace otter::ui
{
// The advanced panel that slides out to the right of the main view.
// Top: engine readouts and crossover knobs. Bottom: a band x parameter matrix
// whose rows line up with the band meters on the main panel.
class NerdZone : public juce::Component
{
public:
    explicit NerdZone (OTTerProcessor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void refreshReadouts();   // called from the editor timer

private:
    OTTerProcessor& proc;
    juce::ComboBox page, gainMode, clipRate, limitMode, firSlope;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> firSlopeAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> limitModeAttachment;
    juce::ComboBox clipCurve;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> clipCurveAttachment, clipRateAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> gainModeAttachment;
    juce::OwnedArray<juce::Component> controls;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> toggles;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::SliderAttachment> sliders;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> detectorAttachments;
    void showPage();
    void addToggle (int tab, int y, const juce::String& id, const char* text, const char* tip);
    void addValue (int tab, int y, const juce::String& id, const juce::String& text, Formatter, const char* tip);
    std::unique_ptr<LabeledKnob> xLow, xHigh, instancesKnob;
    std::unique_ptr<LabeledKnob> matrix[3][4];   // [band][up, down, attack, release]
    juce::String latencyText, autoGainText, modeText;
};
} // namespace otter::ui
