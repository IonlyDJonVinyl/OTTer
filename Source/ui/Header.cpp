#include "Header.h"
#include "BinaryData.h"

using namespace juce;
using namespace otter::theme;

namespace otter::ui
{
// Groups of the supplied artwork that the header leaves out. The file itself stays as supplied.
static const StringArray hiddenGroups { "orange-emphasis" };

static std::unique_ptr<Drawable> fromSvg (XmlElement& root)
{
    std::function<void (XmlElement&)> strip = [&] (XmlElement& e)
    {
        for (auto* child = e.getFirstChildElement(); child != nullptr;)
        {
            auto* next = child->getNextElement();
            if (hiddenGroups.contains (child->getStringAttribute ("id")))
                e.removeChildElement (child, true);
            else
                strip (*child);
            child = next;
        }
    };
    strip (root);
    return Drawable::createFromSVG (root);
}

static std::unique_ptr<Drawable> loadSvg (const char* data, int size, const char* devFileName)
{
   #if OTTER_DEV_ASSETS
    // Dev builds can pick up edited artwork without recompiling.
    if (auto dir = SystemStats::getEnvironmentVariable ("OTTER_ASSET_DIR", {}); dir.isNotEmpty())
    {
        const File f = File (dir).getChildFile (devFileName);
        if (f.existsAsFile())
            if (auto xml = XmlDocument::parse (f))
                return fromSvg (*xml);
    }
   #else
    ignoreUnused (devFileName);
   #endif
    if (auto xml = XmlDocument::parse (String::fromUTF8 (data, size)))
        return fromSvg (*xml);
    return {};
}

// Placement of OTTer-mascot.svg (viewBox 0 0 1040 530). The artwork is never edited;
// these numbers only say where it sits. Its body rests on y = 467 (the header's lower
// boundary); everything below that is the foreground paw.
static constexpr float artTop = -8.0f;          // svg y at the panel's top edge (keeps the splash whole)
static constexpr float artBoundary = 467.0f;    // svg y at the panel's bottom edge
static constexpr float artInset = 4.0f;         // px from the panel's left edge
static constexpr float artWhiskerTips = 925.0f;  // svg x where the whiskers end
static const Rectangle<float> artPawOverhang { 170.0f, 462.0f, 340.0f, 68.0f }; // svg area allowed below the edge

Header::VersionButton::VersionButton() : Button ("Check for updates")
{
    setComponentID ("checkForUpdates");
    setTooltip ("Check GitHub for OTTer updates");
    setMouseCursor (MouseCursor::PointingHandCursor);
    setMouseClickGrabsKeyboardFocus (false);
}

void Header::VersionButton::paintButton (Graphics& g, bool hover, bool down)
{
    g.setColour (hover || down ? col::orange : col::textDim);
    g.setFont (font (12.0f, Weight::semibold));
    g.drawText ("v" OTTER_VERSION, getLocalBounds().withTrimmedRight (10), Justification::centredRight);
}

Header::Header()
{
    mascot = loadSvg (BinaryData::OTTermascot_svg, BinaryData::OTTermascot_svgSize, "OTTer-mascot.svg");
    setInterceptsMouseClicks (false, true);
    versionButton.onClick = [this] { if (onCheckForUpdates) onCheckForUpdates(); };
    addAndMakeVisible (versionButton);
}

Rectangle<float> Header::panelArea() const
{
    return getLocalBounds().toFloat().withTrimmedBottom ((float) pawOverhang);
}

AffineTransform Header::otterTransform() const
{
    const auto p = panelArea();
    const float s = p.getHeight() / (artBoundary - artTop);   // uniform: aspect ratio preserved
    return AffineTransform::translation (0.0f, -artTop)
        .scaled (s)
        .translated (p.getX() + artInset, p.getY());
}

void Header::resized()
{
    versionButton.setBounds (getWidth() - 65, 0, 65, 26);

    // Wordmark as glyph paths so it can carry gradients and a shadow.
    const Font f = wordmark (100.0f);
    GlyphArrangement a, b;
    a.addLineOfText (f, "OTT", 0.0f, 0.0f);
    const float advance = a.getBoundingBox (0, -1, false).getRight();
    b.addLineOfText (f, "er", advance - 2.0f, 0.0f);

    Path pOTT, pEr;
    a.createPath (pOTT);
    b.createPath (pEr);
    Path all (pOTT);
    all.addPath (pEr);

    // centred in the free space between the mascot's whiskers and the panel's right edge
    const auto p = panelArea();
    const float artRight = Point<float> (artWhiskerTips, 0.0f).transformedBy (otterTransform()).x;
    const auto area = Rectangle<float> (p.getWidth() * 0.46f, p.getHeight() * 0.52f)
                          .withCentre ({ (artRight + p.getRight()) * 0.5f, p.getCentreY() });
    const auto t = RectanglePlacement (RectanglePlacement::centred)
                       .getTransformToFit (all.getBounds(), area);
    wordOTT = pOTT; wordOTT.applyTransform (t);
    wordEr  = pEr;  wordEr.applyTransform (t);
}

void Header::paint (Graphics& g)
{
    const auto p = panelArea();
    const float radius = 6.0f;

    // panel
    g.setGradientFill (ColourGradient (Colour (0xff1d2126), 0, p.getY(), Colour (0xff181b1f), 0, p.getBottom(), false));
    g.fillRoundedRectangle (p, radius);

    {
        Graphics::ScopedSaveState s (g);
        Path clip;
        clip.addRoundedRectangle (p, radius);
        g.reduceClipRegion (clip);

        if (mascot != nullptr)
            mascot->draw (g, 1.0f, otterTransform());
    }

    g.setColour (col::lineSoft);
    g.drawRoundedRectangle (p.reduced (0.5f), radius, 1.0f);

    // second pass of the same artwork, limited to the paw: it hangs over the edge
    if (mascot != nullptr)
    {
        Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (artPawOverhang.transformedBy (otterTransform()).getSmallestIntegerContainer());
        mascot->draw (g, 1.0f, otterTransform());
    }

    // wordmark
    Path all (wordOTT);
    all.addPath (wordEr);
    DropShadow (Colours::black.withAlpha (0.5f), 10, { 0, 4 }).drawForPath (g, all);
    const auto wb = all.getBounds();
    g.setGradientFill (ColourGradient (Colour (0xfff4f6f8), 0, wb.getY(), Colour (0xffcfd4da), 0, wb.getBottom(), false));
    g.fillPath (wordOTT);
    g.setGradientFill (ColourGradient (Colour (0xffff9a40), 0, wb.getY(), Colour (0xffff7a1c), 0, wb.getBottom(), false));
    g.fillPath (wordEr);

}
} // namespace otter::ui
