#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"
#include "Theme.h"

namespace otter::ui
{
class BandControls : public juce::Component
{
public:
    explicit BandControls (juce::AudioProcessorValueTreeState& state)
    {
        setSize (288, 380);
        for (int b = 0; b < numBands; ++b)
        {
            auto& row = rows[b];
            addAndMakeVisible (row.depth);
            row.depth.setSliderStyle (juce::Slider::LinearHorizontal);
            row.depth.setTextBoxStyle (juce::Slider::TextBoxRight, false, 55, 20);
            row.depth.setTextValueSuffix (" %");
            row.depth.setColour (juce::Slider::thumbColourId, theme::col::cyan);
            row.depth.setColour (juce::Slider::trackColourId, theme::col::cyanDeep);
            row.depth.setTooltip ("Band dynamics depth; 100% preserves the global setting.");
            row.depthAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (state, bandId (b, pid::bandDepth), row.depth);
            const char* labels[] = { "DYN", "UP", "DOWN", "MUTE" };
            const char* ids[] = { pid::dynBypass, pid::upBypass, pid::downBypass, pid::mute };
            const char* tips[] = { "Bypass dynamics and makeup; retain band gain.", "Bypass upward compression.", "Bypass downward compression.", "Mute this band." };
            for (int i = 0; i < 4; ++i)
            {
                auto& button = row.buttons[i];
                button.setClickingTogglesState (true);
                button.setColour (juce::TextButton::buttonColourId, theme::col::well);
                button.setColour (juce::TextButton::buttonOnColourId, theme::col::orange);
                button.setColour (juce::TextButton::textColourOffId, theme::col::textDim);
                button.setColour (juce::TextButton::textColourOnId, theme::col::wellDeep);
                button.setButtonText (labels[i]);
                button.setTooltip (tips[i]);
                addAndMakeVisible (button);
                row.attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (state, bandId (b, ids[i]), button);
            }
        }
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::col::panel);
        g.setColour (theme::col::text);
        g.setFont (theme::font (15.0f, theme::Weight::semibold));
        g.drawText ("BAND CONTROLS", 12, 4, 260, 24, juce::Justification::centredLeft);
        g.setFont (theme::font (11.0f, theme::Weight::semibold));
        for (int b = 0; b < numBands; ++b)
        {
            const int y = 31 + (numBands - 1 - b) * 113;
            g.setColour (theme::col::orange);
            g.drawText (bandNames[b], 12, y, 80, 18, juce::Justification::centredLeft);
            g.setColour (theme::col::textDim);
            g.drawText ("DEPTH", 12, y + 23, 45, 22, juce::Justification::centredLeft);
            g.drawText ("BYPASS", 12, y + 52, 48, 22, juce::Justification::centredLeft);
        }
    }
    void resized() override
    {
        for (int b = 0; b < numBands; ++b)
        {
            const int y = 31 + (numBands - 1 - b) * 113;
            rows[b].depth.setBounds (58, y + 23, 216, 22);
            for (int i = 0; i < 4; ++i) rows[b].buttons[i].setBounds (58 + i * 54 + (i == 3 ? 5 : 0), y + 52, 51, 24);
        }
    }
private:
    struct Row
    {
        juce::Slider depth;
        juce::TextButton buttons[4];
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> depthAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> attachments[4];
    } rows[numBands];
};
}
