#pragma once

#include "ReleaseCheck.h"
#include "Theme.h"

namespace otter::ui
{
// An editor-local overlay, scaled along with the rest of the plug-in.
class UpdateNotice final : public juce::Component, private juce::Timer
{
public:
    UpdateNotice();
    void checkManually();
    void present (const ReleaseCheck::Result&);
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Action final : public juce::Button
    {
    public:
        enum Kind { primary, secondary, close };
        Action (Kind, const juce::String& name);
        void paintButton (juce::Graphics&, bool hover, bool down) override;
        const Kind kind;
    };

    void timerCallback() override;
    void updateEmphasis();
    juce::Rectangle<int> panelBounds() const;

    std::unique_ptr<juce::Drawable> mascot;
    Action primary { Action::primary, "View on GitHub" };
    Action later { Action::secondary, "Later" };
    Action close { Action::close, "Close" };
    juce::String heading, version, detail, releaseUrl;
    bool manual = false;
    bool started = false;
};
} // namespace otter::ui
