#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "ui/OtterLookAndFeel.h"
#include "ui/Widgets.h"
#include "ui/BandMeter.h"
#include "ui/Header.h"
#include "ui/NerdZone.h"

class OTTerEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit OTTerEditor (OTTerProcessor&);
    ~OTTerEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setNerdOpen (bool);

    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using Knob = otter::ui::LabeledKnob;

    OTTerProcessor& proc;
    otter::ui::OtterLookAndFeel lnf;
    juce::TooltipWindow tooltipWindow { this, 500 };

    otter::ui::Header header;

    juce::ComboBox presetBox, modeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> modeAttachment;
    otter::ui::OtterSwitch otterSwitch;

    std::unique_ptr<Knob> depth, time, upward, downward, inGain, outGain;

    otter::ui::ToggleChip msChip, autoChip, clipChip, deltaChip, nerdChip;
    std::unique_ptr<ButtonAttachment> msAtt, autoAtt, clipAtt, deltaAtt;

    std::unique_ptr<otter::ui::BandMeter> meters[otter::numBands];
    std::unique_ptr<otter::ui::DragValue> gainValues[otter::numBands];
    std::unique_ptr<SliderAttachment> gainAtts[otter::numBands];
    std::unique_ptr<otter::ui::BandLabel> bandLabels[otter::numBands];
    std::unique_ptr<ButtonAttachment> soloAtts[otter::numBands];

    otter::ui::DragValue xHigh { otter::ui::DragValue::Style::xover }, xLow { otter::ui::DragValue::Style::xover };
    std::unique_ptr<SliderAttachment> xHighAtt, xLowAtt;

    otter::ui::NerdZone nerdZone;
    bool nerdOpen = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (OTTerEditor)
};
