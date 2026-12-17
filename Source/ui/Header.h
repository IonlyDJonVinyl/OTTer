#pragma once
#include "Theme.h"

namespace otter::ui
{
// Brand header: the mascot (assets/OTTer-mascot.svg, rendered as supplied) and the wordmark.
// The mascot's paw hangs over the panel's bottom edge, so the component is taller
// than the visible panel by `pawOverhang`.
class Header : public juce::Component
{
public:
    Header();
    void paint (juce::Graphics&) override;
    void resized() override;

    std::function<void()> onCheckForUpdates;
    static constexpr int pawOverhang = 18;

private:
    struct VersionButton final : juce::Button
    {
        VersionButton();
        void paintButton (juce::Graphics&, bool, bool) override;
    } versionButton;

    juce::Rectangle<float> panelArea() const;
    juce::AffineTransform otterTransform() const;

    std::unique_ptr<juce::Drawable> mascot;
    juce::Path wordOTT, wordEr;
};
} // namespace otter::ui
