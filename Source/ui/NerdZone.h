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
    std::unique_ptr<LabeledKnob> xLow, xHigh;
    std::unique_ptr<LabeledKnob> matrix[3][4];   // [band][up, down, attack, release]
    juce::String latencyText, autoGainText, modeText;
};
} // namespace otter::ui
