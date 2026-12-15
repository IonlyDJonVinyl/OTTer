#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"
#include "Theme.h"

namespace otter::ui
{
// Fit a centre and gap to both parameter ranges. Both values are in dB.
inline std::pair<float, float> fitThresholds (float centre, float gap)
{
    gap = juce::jlimit (0.0f, 80.0f, gap);
    centre = juce::jlimit (juce::jmax (-80.0f + gap * 0.5f, -60.0f - gap * 0.5f),
                           -gap * 0.5f, centre);
    return { centre - gap * 0.5f, centre + gap * 0.5f };
}

class Thresholds : public juce::Component, private juce::Timer
{
public:
    explicit Thresholds (juce::AudioProcessorValueTreeState& state)
    {
        setSize (288, 380);
        for (int b = 0; b < numBands; ++b)
        {
            auto& row = rows[b];
            row.up = state.getParameter (bandId (b, pid::thrUp));
            row.down = state.getParameter (bandId (b, pid::thrDown));
            for (int i = 0; i < 3; ++i)
            {
                auto& slider = row.controls[i];
                slider.setComponentID (bandId (b, i == 0 ? pid::thrUp : i == 1 ? pid::thrDown : "gap"));
                addAndMakeVisible (slider);
                slider.setSliderStyle (juce::Slider::LinearHorizontal);
                slider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 62, 20);
                slider.setTextValueSuffix (" dB");
                slider.setRange (i == 0 ? -80.0 : (i == 1 ? -60.0 : 0.0), i == 2 ? 80.0 : 0.0, 0.1);
                slider.setMouseDragSensitivity (300);
                slider.setColour (juce::Slider::thumbColourId, theme::col::cyan);
                slider.setColour (juce::Slider::trackColourId, theme::col::cyanDeep);
                slider.setTooltip (i == 0 ? "Upward threshold (dB)." : i == 1 ? "Downward threshold (dB)." : "Gap between thresholds, preserving centre when possible.");
                slider.onDragStart = [this, b, i] { begin (rows[b], i); };
                slider.onDragEnd = [this, b] { end (rows[b]); refresh(); };
                slider.onValueChange = [this, b, i]
                {
                    auto& r = rows[b];
                    const bool discrete = r.activeControl < 0;
                    if (discrete) begin (r, i);
                    const float down = value (r.down);
                    const float up = juce::jmin (value (r.up), down);
                    const float v = (float) r.controls[i].getValue();
                    if (i == 0) set (r.up, juce::jmin (v, down));
                    else if (i == 1) set (r.down, juce::jmax (v, up));
                    else
                    {
                        const auto pair = fitThresholds ((up + down) * 0.5f, v);
                        setPair (r, pair.first, pair.second);
                    }
                    if (discrete) { end (r); refresh(); }
                };
            }
            row.controls[0].setDoubleClickReturnValue (true, row.up->convertFrom0to1 (row.up->getDefaultValue()));
            row.controls[1].setDoubleClickReturnValue (true, row.down->convertFrom0to1 (row.down->getDefaultValue()));
            const float defaultGap = row.down->convertFrom0to1 (row.down->getDefaultValue()) - row.up->convertFrom0to1 (row.up->getDefaultValue());
            row.controls[2].setDoubleClickReturnValue (true, defaultGap);
        }
        refresh();
        startTimerHz (30);
    }

    ~Thresholds() override
    {
        stopTimer();
        for (auto& row : rows) end (row);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (theme::col::panel);
        g.setColour (theme::col::text);
        g.setFont (theme::font (15.0f, theme::Weight::semibold));
        g.drawText ("THRESHOLDS", 12, 4, 260, 24, juce::Justification::centredLeft);
        g.setFont (theme::font (11.0f, theme::Weight::semibold));
        for (int b = 0; b < numBands; ++b)
        {
            const int y = 31 + (numBands - 1 - b) * 113;
            g.setColour (theme::col::orange);
            g.drawText (bandNames[b], 12, y, 80, 18, juce::Justification::centredLeft);
            g.setColour (theme::col::textDim);
            for (int i = 0; i < 3; ++i)
                g.drawText (i == 0 ? "UP" : i == 1 ? "DOWN" : "GAP", 12, y + 20 + i * 27, 45, 22, juce::Justification::centredLeft);
        }
    }
    void resized() override
    {
        for (int b = 0; b < numBands; ++b)
            for (int i = 0; i < 3; ++i)
                rows[b].controls[i].setBounds (58, 51 + (numBands - 1 - b) * 113 + i * 27, 216, 22);
    }
private:
    struct FineSlider : juce::Slider
    {
        void mouseDown (const juce::MouseEvent& e) override { origin = e.position; juce::Slider::mouseDown (e); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            juce::Slider::mouseDrag (e.mods.isShiftDown() ? e.withNewPosition (origin + (e.position - origin) * 0.1f) : e);
        }
        juce::Point<float> origin;
    };
    struct Row
    {
        juce::RangedAudioParameter* up = nullptr;
        juce::RangedAudioParameter* down = nullptr;
        FineSlider controls[3];
        int activeControl = -1;
    } rows[numBands];
    static float value (juce::RangedAudioParameter* p) { return p->convertFrom0to1 (p->getValue()); }
    static void set (juce::RangedAudioParameter* p, float v)
    {
        const float normalised = p->convertTo0to1 (v);
        if (normalised != p->getValue())
            p->setValueNotifyingHost (normalised);
    }
    static void begin (Row& r, int control)
    {
        if (r.activeControl >= 0) return;
        r.activeControl = control;
        if (control != 1) r.up->beginChangeGesture();
        if (control != 0) r.down->beginChangeGesture();
    }
    static void end (Row& r)
    {
        if (r.activeControl < 0) return;
        if (r.activeControl != 1) r.up->endChangeGesture();
        if (r.activeControl != 0) r.down->endChangeGesture();
        r.activeControl = -1;
    }
    static void setPair (Row& r, float up, float down)
    {
        if (up > value (r.down)) { set (r.down, down); set (r.up, up); }
        else { set (r.up, up); set (r.down, down); }
    }
    void timerCallback() override { refresh(); }
    void refresh()
    {
        for (auto& r : rows)
        {
            if (r.activeControl >= 0) continue;
            const float down = value (r.down), up = juce::jmin (value (r.up), down);
            r.controls[0].setValue (up, juce::dontSendNotification);
            r.controls[1].setValue (down, juce::dontSendNotification);
            r.controls[2].setValue (down - up, juce::dontSendNotification);
        }
    }
};
}
