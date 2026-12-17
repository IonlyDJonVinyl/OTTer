#include "UpdateNotice.h"
#include "BinaryData.h"

using namespace juce;
using namespace otter::theme;

namespace otter::ui
{
using State = ReleaseCheck::State;

UpdateNotice::Action::Action (Kind style, const String& name)
    : Button (name), kind (style)
{
    setMouseClickGrabsKeyboardFocus (false);
    setMouseCursor (MouseCursor::PointingHandCursor);
}

void UpdateNotice::Action::paintButton (Graphics& g, bool hover, bool down)
{
    const auto box = getLocalBounds().toFloat();
    if (kind == close)
    {
        const auto centre = box.getCentre();
        g.setColour (hover ? col::orange : Colour (0xffa9b0ba));
        g.drawLine (centre.x - 5, centre.y - 5, centre.x + 5, centre.y + 5, 1.8f);
        g.drawLine (centre.x - 5, centre.y + 5, centre.x + 5, centre.y - 5, 1.8f);
        return;
    }

    const bool main = kind == primary;
    if (main)
    {
        const auto top = hover ? Colour (0xffffac58) : Colour (0xffff9a42);
        g.setGradientFill (ColourGradient (down ? col::orange : top, 0, 0,
                                          Colour (0xffff8121), 0, box.getHeight(), false));
        g.fillRoundedRectangle (box, 7.0f);
    }
    else
    {
        g.setColour (hover ? Colour (0xff353d46) : Colour (0xff292e35));
        g.fillRoundedRectangle (box, 7.0f);
        g.setColour (Colour (0xff525961));
        g.drawRoundedRectangle (box.reduced (0.5f), 7.0f, 1.0f);
    }

    const bool link = main && getButtonText() == "View on GitHub";
    g.setColour (main ? col::chassisBottom : col::text);
    g.setFont (font (main ? 20.0f : 19.0f, main ? Weight::bold : Weight::semibold));
    g.drawText (getButtonText(), box.withTrimmedRight (link ? 25.0f : 0.0f), Justification::centred);
    if (link)
    {
        const auto x = box.getCentreX() + 72.0f, y = box.getCentreY() - 5.5f;
        Path arrow;
        arrow.startNewSubPath (x - 6, y);
        arrow.lineTo (x + 5, y);
        arrow.lineTo (x + 5, y + 11);
        arrow.startNewSubPath (x + 5, y);
        arrow.lineTo (x - 6, y + 11);
        g.strokePath (arrow, PathStrokeType (2.0f, PathStrokeType::curved, PathStrokeType::rounded));
    }
}

UpdateNotice::UpdateNotice()
{
    setComponentID ("updateNotice");
    setTitle ("OTTer updates");
    primary.setComponentID ("viewRelease");
    later.setComponentID ("updateLater");
    close.setComponentID ("closeUpdate");
    addAndMakeVisible (primary);
    addAndMakeVisible (later);
    addAndMakeVisible (close);
    close.onClick = later.onClick = [this] { setVisible (false); };
    primary.onStateChange = [this] { updateEmphasis(); };
    primary.onClick = [this]
    {
        if (releaseUrl.isEmpty())
        {
            checkManually();
            return;
        }
        if (URL (releaseUrl).launchInDefaultBrowser())
            setVisible (false);
        else
        {
            detail = "Could not open your browser.";
            repaint();
        }
    };
   #if ! OTTER_DEV_ASSETS
    // Test editors and offscreen captures stay offline.
    startTimer (600);
   #endif
}

void UpdateNotice::checkManually()
{
    manual = true;
    started = true;
    ReleaseCheck::recheck();
    present (ReleaseCheck::getResult());
    startTimer (150);
}

void UpdateNotice::timerCallback()
{
    if (! started)
    {
        if (getParentComponent() == nullptr || ! getParentComponent()->isShowing())
            return;
        ReleaseCheck::checkOnce();
        started = true;
    }

    const auto result = ReleaseCheck::getResult();
    if (result.state == State::checking) return;
    if (! manual && result.state == State::updateAvailable
        && (! getParentComponent()->isShowing() || ModifierKeys::currentModifiers.isAnyMouseButtonDown()
            || Component::getNumCurrentlyModalComponents() > 0))
        return;

    stopTimer();
    // A manual check can be dismissed before the request finishes.
    const bool first = ReleaseCheck::claimNotification();
    if (manual ? isVisible() : first)
        present (result);
}

void UpdateNotice::present (const ReleaseCheck::Result& result)
{
    if (mascot == nullptr)
        mascot = Drawable::createFromImageData (BinaryData::OTTermascot_svg, BinaryData::OTTermascot_svgSize);

    const bool available = result.state == State::updateAvailable;
    releaseUrl = available ? result.releaseUrl : String();
    version = available ? result.version : String (OTTER_VERSION);
    heading = "SOFTWARE UPDATE";
    switch (result.state)
    {
        case State::updateAvailable:
            heading = "UPDATE AVAILABLE";
            detail = String::fromUTF8 ("You’re running v" OTTER_VERSION);
            break;
        case State::upToDate:        detail = "You have the latest version."; break;
        case State::noPublicRelease: detail = "No public release found on GitHub."; break;
        case State::unavailable:     detail = "Could not check for updates."; break;
        case State::checking:        detail = "Checking GitHub for updates..."; break;
        case State::idle:            return;
    }
    later.setButtonText (available ? "Later" : "Close");
    primary.setButtonText (available ? "View on GitHub" : "Try again");
    primary.setVisible (available || result.state == State::unavailable);
    setDescription (heading + "   OTTer " + version + ". " + detail);
    updateEmphasis();
    resized();
    setVisible (true);
    repaint();
}

void UpdateNotice::updateEmphasis()
{
    if (mascot != nullptr)
        if (auto* accent = mascot->findChildWithID ("orange-emphasis"))
            accent->setVisible (releaseUrl.isNotEmpty() && primary.isOver());
    repaint();
}

Rectangle<int> UpdateNotice::panelBounds() const
{
    return getLocalBounds().withSizeKeepingCentre (448, 240).translated (0, 64);
}

void UpdateNotice::resized()
{
    const auto panel = panelBounds();
    const auto row = panel.reduced (28, 26).removeFromBottom (45);
    later.setBounds (primary.isVisible() ? row.withWidth (126) : row.withSizeKeepingCentre (174, 45));
    primary.setBounds (row.withTrimmedLeft (138));
    close.setBounds (panel.getRight() - 46, panel.getY() + 10, 36, 36);
}

void UpdateNotice::paint (Graphics& g)
{
    g.fillAll (Colour (0xed090b0e));
    const auto panel = panelBounds().toFloat();
    const auto centre = panel.getCentreX();
    const auto top = panel.getY();

    Path outline;
    outline.addRoundedRectangle (panel, 14.0f);
    DropShadow (Colours::black.withAlpha (0.5f), 20, { 0, 10 }).drawForPath (g, outline);
    g.setGradientFill (ColourGradient (Colour (0xff282d34), 0, top,
                                      Colour (0xff191d22), 0, panel.getBottom(), false));
    g.fillPath (outline);
    g.setColour (Colour (0xff404750));
    g.strokePath (outline, PathStrokeType (1.0f));
    g.setColour (Colour (0xff707982));
    g.drawHorizontalLine (roundToInt (top), panel.getX() + 14, panel.getRight() - 14);

    // Rest the SVG body on the panel edge and let just the front paw hang over it.
    if (mascot != nullptr)
    {
        Graphics::ScopedSaveState save (g);
        constexpr float scale = 0.295f;
        const auto transform = AffineTransform::scale (scale).translated (centre - 151, top - 467 * scale);
        auto clip = getLocalBounds().withBottom (roundToInt (top));
        RectangleList<int> region (clip);
        region.add (Rectangle<float> (170, 462, 340, 68).transformedBy (transform).getSmallestIntegerContainer());
        g.reduceClipRegion (region);
        mascot->draw (g, 1.0f, transform);
    }

    g.setColour (Colour (0xffc6ced7));
    g.setFont (font (15.0f, Weight::semibold, 0.16f));
    g.drawText (heading, panel.withTrimmedTop (34).withHeight (22), Justification::centred);

    const auto brand = wordmark (68.0f);
    AttributedString title;
    title.setJustification (Justification::centred);
    title.setWordWrap (AttributedString::none);
    title.append ("OTT", brand, col::text);
    title.append ("er", brand, col::orange);
    title.append ("  " + version, wordmark (58.0f), col::cyan);
    title.draw (g, panel.reduced (20, 0).withTrimmedTop (55).withHeight (75));

    g.setColour (Colour (0xffb3bcc7));
    g.setFont (font (19.0f));
    g.drawText (detail, panel.withTrimmedTop (120).withHeight (25), Justification::centred);
}
} // namespace otter::ui
