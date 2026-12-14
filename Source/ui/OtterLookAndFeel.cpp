#include "OtterLookAndFeel.h"

using namespace juce;
using namespace otter::theme;

namespace otter::ui
{
OtterLookAndFeel::OtterLookAndFeel()
{
    setColour (ResizableWindow::backgroundColourId, col::chassisBottom);
    setColour (Label::textColourId, col::text);
    setColour (Slider::textBoxTextColourId, col::text);
    setColour (Slider::textBoxOutlineColourId, Colours::transparentBlack);
    setColour (Slider::textBoxBackgroundColourId, Colours::transparentBlack);
    setColour (Slider::textBoxHighlightColourId, col::cyanDeep);
    setColour (TextEditor::backgroundColourId, col::wellDeep);
    setColour (TextEditor::textColourId, col::text);
    setColour (TextEditor::highlightColourId, col::cyanDeep);
    setColour (TextEditor::highlightedTextColourId, col::text);
    setColour (TextEditor::outlineColourId, col::cyan);
    setColour (TextEditor::focusedOutlineColourId, col::cyan);
    setColour (CaretComponent::caretColourId, col::cyan);
    setColour (ComboBox::textColourId, col::text);
    setColour (PopupMenu::backgroundColourId, col::well);
    setColour (PopupMenu::textColourId, col::text);
    setColour (PopupMenu::highlightedBackgroundColourId, col::raised);
    setColour (PopupMenu::highlightedTextColourId, col::text);
    setColour (PopupMenu::headerTextColourId, col::textDim);
}

//==============================================================================
// Knobs
void OtterLookAndFeel::drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos,
                                         float a0, float a1, Slider& s)
{
    const bool mini    = s.getProperties()["otter.mini"];
    const bool bipolar = s.getProperties()["otter.bipolar"];
    const bool enabled = s.isEnabled();
    const bool hot     = enabled && s.isMouseOverOrDragging();
    const bool active  = enabled && s.isMouseButtonDown();

    const auto bounds = Rectangle<float> ((float) x, (float) y, (float) w, (float) h);
    const float size = jmin (bounds.getWidth(), bounds.getHeight());
    const auto c = bounds.getCentre();
    const float r = size * 0.5f;
    const float angle = a0 + pos * (a1 - a0);

    if (! enabled) g.beginTransparencyLayer (0.4f);

    // scale ticks
    if (! mini)
    {
        for (int i = 0; i <= 20; ++i)
        {
            const float a = a0 + (a1 - a0) * (float) i / 20.0f;
            const bool major = (i % 5) == 0;
            const auto p1 = c.getPointOnCircumference (r - 0.5f, a);
            const auto p2 = c.getPointOnCircumference (r - (major ? 5.5f : 3.5f), a);
            g.setColour (col::textFaint.withAlpha (major ? 0.95f : 0.45f));
            g.drawLine ({ p1, p2 }, major ? 1.3f : 1.0f);
        }
    }

    // value arc in a recessed groove
    const float rArc  = mini ? r - 2.0f : r - 9.5f;
    const float thick = mini ? 2.4f : 3.2f;
    Path groove;
    groove.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, a0, a1, true);
    g.setColour (col::wellDeep);
    g.strokePath (groove, PathStrokeType (thick + 1.6f, PathStrokeType::curved, PathStrokeType::rounded));
    g.setColour (Colour (0xff1e2227));
    g.strokePath (groove, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));

    const float from = bipolar ? a0 + 0.5f * (a1 - a0) : a0;
    if (bipolar)
    {
        // zero mark at 12 o'clock
        g.setColour (col::textFaint);
        g.fillEllipse (Rectangle<float> (3.0f, 3.0f).withCentre (c.getPointOnCircumference (rArc, from)));
    }
    if (std::abs (angle - from) > 0.002f)
    {
        Path val;
        val.addCentredArc (c.x, c.y, rArc, rArc, 0.0f, jmin (from, angle), jmax (from, angle), true);
        const auto arc = hot ? col::cyan.brighter (0.2f) : col::cyan;
        g.setColour (arc.withAlpha (hot ? 0.14f : 0.08f));
        g.strokePath (val, PathStrokeType (thick + (mini ? 2.0f : 3.0f), PathStrokeType::curved, PathStrokeType::rounded));
        g.setColour (arc);
        g.strokePath (val, PathStrokeType (thick, PathStrokeType::curved, PathStrokeType::rounded));
    }

    // body: satin graphite. Soft shading only, no knurling or chrome.
    const float rBody = mini ? rArc - thick - 2.6f : rArc - thick * 0.5f - 5.5f;
    Path body;
    body.addEllipse (c.x - rBody, c.y - rBody, rBody * 2.0f, rBody * 2.0f);
    DropShadow (Colours::black.withAlpha (0.5f), mini ? 3 : 6, { 0, mini ? 1 : 2 }).drawForPath (g, body);
    g.setGradientFill (ColourGradient (Colour (0xff363c43), c.x, c.y - rBody,
                                       Colour (0xff121417), c.x, c.y + rBody, false));
    g.fillPath (body);

    const float rCap = rBody - (mini ? 1.5f : 2.4f);
    g.setGradientFill (ColourGradient (Colour (0xff2b3036), c.x, c.y - rCap,
                                       Colour (0xff1c2024), c.x, c.y + rCap, false));
    g.fillEllipse (c.x - rCap, c.y - rCap, rCap * 2.0f, rCap * 2.0f);
    Path rim;
    rim.addCentredArc (c.x, c.y, rCap - 0.6f, rCap - 0.6f, 0.0f, -1.9f, 1.9f, true);
    g.setColour (Colours::white.withAlpha (0.06f));
    g.strokePath (rim, PathStrokeType (1.0f));

    if (hot)
    {
        g.setColour (col::cyan.withAlpha (active ? 0.45f : 0.22f));
        g.drawEllipse (c.x - rBody, c.y - rBody, rBody * 2.0f, rBody * 2.0f, 1.0f);
    }

    // pointer
    const auto p1 = c.getPointOnCircumference (rCap * 0.30f, angle);
    const auto p2 = c.getPointOnCircumference (rCap * 0.86f, angle);
    const float pw = mini ? 1.8f : 2.6f;
    g.setColour (active ? col::cyan.interpolatedWith (Colours::white, 0.55f) : col::text);
    g.drawLine ({ p1, p2 }, pw);

    if (! enabled) g.endTransparencyLayer();
}

Slider::SliderLayout OtterLookAndFeel::getSliderLayout (Slider& s)
{
    auto layout = LookAndFeel_V4::getSliderLayout (s);
    if (s.isRotary())
    {
        const auto b = s.getLocalBounds();
        if (s.getTextBoxPosition() == Slider::TextBoxBelow)
        {
            const int tbH = s.getTextBoxHeight(), tbW = jmin (s.getTextBoxWidth(), b.getWidth());
            const int gap = (int) s.getProperties().getWithDefault ("otter.labelGap", 0);
            layout.textBoxBounds = { (b.getWidth() - tbW) / 2, b.getBottom() - tbH, tbW, tbH };
            layout.sliderBounds = b.withTrimmedBottom (tbH + gap);
        }
        else
        {
            layout.sliderBounds = b;
        }
    }
    return layout;
}

// Value readouts under knobs: a small recessed slot, text turns cyan while you touch the knob.
void OtterLookAndFeel::drawLabel (Graphics& g, Label& label)
{
    if (auto* s = dynamic_cast<Slider*> (label.getParentComponent()); s != nullptr && ! label.isBeingEdited())
    {
        const bool mini = s->getProperties()["otter.mini"];
        const bool hot = s->isMouseOverOrDragging() && s->isEnabled();
        const auto box = label.getLocalBounds().toFloat().reduced (0.5f);

        g.setColour (col::well);
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (hot ? col::line.brighter (0.3f) : col::lineSoft);
        g.drawRoundedRectangle (box, 3.0f, 1.0f);

        g.setColour (hot ? col::cyan : (s->isEnabled() ? col::text : col::textFaint));
        g.setFont (font (mini ? 10.5f : 12.0f, Weight::regular, 0.02f));
        g.drawText (label.getText(), box, Justification::centred, false);
        return;
    }

    if (label.isBeingEdited()) return;
    g.setColour (label.findColour (Label::textColourId));
    g.setFont (label.getFont());
    g.drawText (label.getText(), label.getLocalBounds(), label.getJustificationType(), false);
}

//==============================================================================
// Combo boxes
void OtterLookAndFeel::drawComboBox (Graphics& g, int w, int h, bool, int, int, int, int, ComboBox& box)
{
    const auto r = Rectangle<float> (0, 0, (float) w, (float) h).reduced (0.5f);
    const bool hot = box.isMouseOver (true) || box.isPopupActive();

    g.setGradientFill (ColourGradient (Colour (0xff1b1f23), 0, 0, Colour (0xff16191d), 0, (float) h, false));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (hot ? col::textFaint : col::line);
    g.drawRoundedRectangle (r, 4.0f, 1.0f);
    g.setColour (Colours::white.withAlpha (0.025f));
    g.drawHorizontalLine (1, r.getX() + 4.0f, r.getRight() - 4.0f);

    if (box.getProperties()["otter.folder"])
    {
        // folder glyph + divider
        const float fx = 11.0f, fy = (float) h * 0.5f - 6.0f;
        Path folder;
        folder.startNewSubPath (fx, fy + 1.5f);
        folder.lineTo (fx + 5.0f, fy + 1.5f);
        folder.lineTo (fx + 6.5f, fy + 3.0f);
        folder.lineTo (fx + 15.0f, fy + 3.0f);
        folder.lineTo (fx + 15.0f, fy + 12.0f);
        folder.lineTo (fx, fy + 12.0f);
        folder.closeSubPath();
        g.setColour (col::textDim);
        g.strokePath (folder, PathStrokeType (1.3f, PathStrokeType::curved));
        g.setColour (col::line);
        g.drawVerticalLine (34, 8.0f, (float) h - 8.0f);
    }

    const auto chev = Rectangle<float> ((float) w - 20.0f, (float) h * 0.5f - 2.5f, 8.0f, 5.0f);
    g.setColour (col::orange);
    g.strokePath (chevronDown (chev), PathStrokeType (1.6f, PathStrokeType::curved, PathStrokeType::rounded));
}

void OtterLookAndFeel::positionComboBoxText (ComboBox& box, Label& label)
{
    const int left = box.getProperties()["otter.folder"] ? 44 : 12;
    label.setBounds (left, 1, box.getWidth() - left - 26, box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setColour (Label::textColourId, col::text);
}

Font OtterLookAndFeel::getComboBoxFont (ComboBox&) { return font (13.5f, Weight::semibold); }
Font OtterLookAndFeel::getPopupMenuFont()           { return font (13.5f); }

void OtterLookAndFeel::drawPopupMenuBackground (Graphics& g, int w, int h)
{
    g.fillAll (col::well);
    g.setColour (col::line);
    g.drawRect (0, 0, w, h, 1);
}

//==============================================================================
// Tooltips
static TextLayout layoutTip (const String& text, Colour c)
{
    AttributedString s;
    s.setJustification (Justification::topLeft);
    s.append (text, font (12.5f), c);
    TextLayout tl;
    tl.createLayoutWithBalancedLineLengths (s, 300.0f);
    return tl;
}

Rectangle<int> OtterLookAndFeel::getTooltipBounds (const String& tip, Point<int> pos, Rectangle<int> parent)
{
    const auto tl = layoutTip (tip, Colours::black);
    const int w = (int) (tl.getWidth() + 22.0f), h = (int) (tl.getHeight() + 14.0f);
    return Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 22,
                           pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 8, w, h)
        .constrainedWithin (parent);
}

void OtterLookAndFeel::drawTooltip (Graphics& g, const String& text, int w, int h)
{
    const auto r = Rectangle<float> (0, 0, (float) w, (float) h);
    g.setColour (col::wellDeep);
    g.fillRect (r);
    g.setColour (col::line);
    g.drawRect (r, 1.0f);
    g.setColour (col::orange);
    g.fillRect (0.0f, 0.0f, 2.0f, (float) h);
    layoutTip (text, col::text).draw (g, r.reduced (11.0f, 7.0f));
}
} // namespace otter::ui
