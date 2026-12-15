#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"

namespace otter::ui
{
class AuditionPanel final : public juce::Component, private juce::Timer
{
public:
    explicit AuditionPanel (OTTerProcessor& p) : processor (p)
    {
        configure (slotA, "Switch to comparison A. Stop playback when comparing different latency settings.");
        configure (slotB, "Switch to comparison B. A new slot starts from the current settings.");
        configure (copyAB, "Copy A's settings to B.");
        configure (copyBA, "Copy B's settings to A.");
        configure (undo, "Undo the last settings edit or comparison operation.");
        configure (redo, "Redo the last undone settings edit.");
        slotA.onClick = [this] { processor.selectComparison (0); };
        slotB.onClick = [this] { processor.selectComparison (1); };
        copyAB.onClick = [this] { processor.copyComparison (0); };
        copyBA.onClick = [this] { processor.copyComparison (1); };
        undo.onClick = [this] { processor.undoComparison (false); };
        redo.onClick = [this] { processor.undoComparison (true); };
        match.onClick = [this] { processor.setAuditionMatch (match.getToggleState()); };
        match.setWantsKeyboardFocus (true);
        addAndMakeVisible (match);
        readout.setFont (theme::font (13.0f, theme::Weight::semibold));
        readout.setColour (juce::Label::textColourId, theme::col::cyan);
        readout.setJustificationType (juce::Justification::centredLeft);
        addAndMakeVisible (readout);
        refresh();
        startTimerHz (12);
    }

    ~AuditionPanel() override { stopTimer(); }

    void resized() override
    {
        auto body = getLocalBounds();
        auto pair = [&body] (juce::Component& a, juce::Component& b)
        {
            auto row = body.removeFromTop (34);
            a.setBounds (row.removeFromLeft ((row.getWidth() - 8) / 2));
            row.removeFromLeft (8);
            b.setBounds (row);
            body.removeFromTop (10);
        };
        pair (slotA, slotB);
        pair (copyAB, copyBA);
        pair (undo, redo);
        body.removeFromTop (14);
        match.setBounds (body.removeFromTop (32));
        readout.setBounds (body.removeFromTop (36).reduced (4, 0));
    }

private:
    OTTerProcessor& processor;
    juce::TextButton slotA { "A" }, slotB { "B" }, copyAB { "Copy A to B" }, copyBA { "Copy B to A" };
    juce::TextButton undo { "Undo" }, redo { "Redo" };
    ToggleChip match { "GAIN MATCH", "Match each comparison with the level of the original input. Delta and bypass exclude the gain adjustment." };
    juce::Label readout;

    void configure (juce::TextButton& button, const char* tooltip)
    {
        button.setTitle (button.getButtonText());
        button.setTooltip (tooltip);
        button.setWantsKeyboardFocus (true);
        button.setColour (juce::TextButton::buttonColourId, theme::col::panel);
        button.setColour (juce::TextButton::buttonOnColourId, theme::col::orangeDeep);
        addAndMakeVisible (button);
    }

    void timerCallback() override
    {
        if (isShowing()) refresh();
    }

    void refresh()
    {
        const int active = processor.currentComparison();
        const bool busy = processor.auditionChangePending();
        slotA.setToggleState (active == 0, juce::dontSendNotification);
        slotB.setToggleState (active == 1, juce::dontSendNotification);
        slotA.setEnabled (! busy);
        slotB.setEnabled (! busy);
        copyAB.setEnabled (! busy);
        copyBA.setEnabled (! busy);
        undo.setEnabled (! busy && processor.canUndoComparison (false));
        redo.setEnabled (! busy && processor.canUndoComparison (true));
        match.setToggleState (processor.getAuditionMatch(), juce::dontSendNotification);
        readout.setText (busy ? "Changing settings" : processor.getAuditionMatch()
                            ? "Gain adjustment  " + fmtDb (processor.getAuditionGainDb())
                            : juce::String(), juce::dontSendNotification);
    }
};
} // namespace otter::ui
