#include "Widgets.h"

using namespace juce;
using namespace otter::theme;

namespace otter::ui
{
String fmtPct (double v) { return String (roundToInt (v)) + " %"; }
String fmtDb (double v)  { return (v > 0.05 ? "+" : "") + String (v, 1) + " dB"; }
String fmtMs (double v)  { return v >= 1000.0 ? String (v / 1000.0, 2) + " s" : String (v, v < 10.0 ? 1 : 0) + " ms"; }
String fmtHz (double v)  { return v >= 1000.0 ? String (v / 1000.0, 2) + " kHz" : String (roundToInt (v)) + " Hz"; }

//==============================================================================
LabeledKnob::LabeledKnob (AudioProcessorValueTreeState& state, const String& paramId, const String& nameText,
                          Formatter fmt, const char* tip, Size sz, bool bipolar)
    : size (sz)
{
    slider.setSliderStyle (Slider::RotaryHorizontalVerticalDrag);
    slider.getProperties().set ("otter.mini", size == Size::mini);
    slider.getProperties().set ("otter.bipolar", bipolar);
    slider.setRepaintsOnMouseActivity (true);
    slider.setMouseDragSensitivity (size == Size::mini ? 180 : 240);
    slider.setTextBoxStyle (Slider::TextBoxBelow, false, 60, 18);
    attachment = std::make_unique<AudioProcessorValueTreeState::SliderAttachment> (state, paramId, slider);
    slider.textFromValueFunction = std::move (fmt);
    slider.updateText();
    if (auto* p = state.getParameter (paramId))
        slider.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    slider.setTooltip (String::fromUTF8 (tip));
    addAndMakeVisible (slider);

    name.setText (nameText.toUpperCase(), dontSendNotification);
    name.setJustificationType (Justification::centred);
    name.setFont (font (11.5f, Weight::semibold, 0.10f));
    name.setColour (Label::textColourId, col::textDim);
    name.setInterceptsMouseClicks (false, false);
    addAndMakeVisible (name);
    name.setVisible (nameText.isNotEmpty());
}

void LabeledKnob::resized()
{
    auto b = getLocalBounds();
    if (size == Size::big)
    {
        const int tbH = 19, gap = 19;
        slider.getProperties().set ("otter.labelGap", gap);
        slider.setTextBoxStyle (Slider::TextBoxBelow, false, jmin (b.getWidth() - 10, 68), tbH);
        slider.setBounds (b);
        name.setBounds (b.getX(), b.getBottom() - tbH - gap, b.getWidth(), gap - 2);
    }
    else
    {
        slider.getProperties().set ("otter.labelGap", 3);
        slider.setTextBoxStyle (Slider::TextBoxBelow, false, jmin (b.getWidth() - 4, 56), 15);
        slider.setBounds (b);
    }
}

//==============================================================================
ToggleChip::ToggleChip (const String& text, const char* tip, bool chev) : Button (text), chevron (chev)
{
    setClickingTogglesState (true);
    setTooltip (String::fromUTF8 (tip));
}

void ToggleChip::paintButton (Graphics& g, bool highlighted, bool down)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = getToggleState();

    g.setGradientFill (ColourGradient (down ? Colour (0xff15181c) : Colour (0xff1b1f23), 0, r.getY(),
                                       Colour (0xff16191d), 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, 3.5f);
    g.setColour (on ? col::orange.withAlpha (0.45f) : (highlighted ? col::textFaint : col::line));
    g.drawRoundedRectangle (r, 3.5f, 1.0f);

    // LED
    const auto led = Rectangle<float> (r.getX() + 10.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
    if (on)
    {
        g.setColour (col::orange.withAlpha (0.18f));
        g.fillEllipse (led.expanded (2.0f));
        g.setColour (col::orange);
    }
    else
    {
        g.setColour (Colour (0xff0b0c0e));
    }
    g.fillEllipse (led);

    auto textArea = r.withTrimmedLeft (22.0f).withTrimmedRight (chevron ? 18.0f : 8.0f);
    g.setColour (on ? col::text : (highlighted ? col::text.withAlpha (0.8f) : col::textDim));
    g.setFont (font (11.0f, Weight::semibold, 0.10f));
    g.drawText (getButtonText(), textArea, Justification::centredLeft, false);

    if (chevron)
    {
        // points right when closed, left when the panel is open
        const float cx = r.getRight() - 12.0f, cy = r.getCentreY();
        Path p;
        const float d = on ? -1.0f : 1.0f;
        p.startNewSubPath (cx - 2.0f * d, cy - 4.0f);
        p.lineTo (cx + 2.0f * d, cy);
        p.lineTo (cx - 2.0f * d, cy + 4.0f);
        g.setColour (on ? col::orange : col::textDim);
        g.strokePath (p, PathStrokeType (1.5f, PathStrokeType::curved, PathStrokeType::rounded));
    }
}

//==============================================================================
OtterSwitch::OtterSwitch() : Button ("Certified Otter Mode")
{
    setClickingTogglesState (true);
    setTooltip (String::fromUTF8 ("Certified Otter Mode: everything goes to 'Absolutely Cooked'.\n"
                                  "Turn it off and your previous settings come back. Promise."));
}

void OtterSwitch::paintButton (Graphics& g, bool highlighted, bool)
{
    auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();

    drawPaw (g, r.removeFromLeft (26.0f).withSizeKeepingCentre (20.0f, 20.0f),
             on ? col::orange : col::orange.withAlpha (highlighted ? 0.8f : 0.6f));
    r.removeFromLeft (8.0f);

    auto sw = r.removeFromRight (38.0f).withSizeKeepingCentre (38.0f, 20.0f);
    g.setColour (on ? col::orange : Colour (0xff0e1013));
    g.fillRoundedRectangle (sw, 10.0f);
    g.setColour (on ? col::orange.brighter (0.2f) : (highlighted ? col::textFaint : col::line));
    g.drawRoundedRectangle (sw.reduced (0.5f), 10.0f, 1.0f);
    const auto knob = Rectangle<float> (on ? sw.getRight() - 18.0f : sw.getX() + 2.0f, sw.getY() + 2.0f, 16.0f, 16.0f);
    DropShadow (Colours::black.withAlpha (0.45f), 3, { 0, 1 }).drawForRectangle (g, knob.toNearestInt());
    g.setGradientFill (ColourGradient (Colour (0xfff2f4f6), 0, knob.getY(), Colour (0xffcdd2d8), 0, knob.getBottom(), false));
    g.fillEllipse (knob);

    r.removeFromRight (10.0f);
    g.setColour (on ? col::text : col::textDim);
    g.setFont (font (10.5f, Weight::semibold, 0.14f));
    g.drawFittedText ("CERTIFIED\nOTTER MODE", r.toNearestInt(), Justification::centredLeft, 2, 1.0f);
}

//==============================================================================
DragValue::DragValue (Style s) : style (s)
{
    setSliderStyle (Slider::RotaryVerticalDrag);
    setTextBoxStyle (Slider::NoTextBox, false, 0, 0);
    setMouseDragSensitivity (style == Style::gain ? 200 : 260);
    setMouseCursor (MouseCursor::UpDownResizeCursor);
    setRepaintsOnMouseActivity (true);
}

void DragValue::paint (Graphics& g)
{
    const bool hot = isMouseOverOrDragging();
    const auto r = getLocalBounds().toFloat();
    const String txt = getTextFromValue (getValue());

    if (style == Style::gain)
    {
        g.setColour (hot ? col::cyan : col::text);
        g.setFont (font (16.0f, Weight::semibold));
        g.drawText (txt, r.withTrimmedRight (2.0f), Justification::centredRight, false);
        return;
    }

    // crossover: compact pill with a split glyph
    const auto pill = r.reduced (0.5f);
    g.setColour (col::well);
    g.fillRoundedRectangle (pill, pill.getHeight() * 0.5f);
    g.setColour (hot ? col::textFaint : col::lineSoft);
    g.drawRoundedRectangle (pill, pill.getHeight() * 0.5f, 1.0f);

    const float cx = pill.getX() + 11.0f, cy = pill.getCentreY();
    Path arrows;
    arrows.addTriangle (cx - 3.0f, cy - 1.5f, cx + 3.0f, cy - 1.5f, cx, cy - 5.0f);
    arrows.addTriangle (cx - 3.0f, cy + 1.5f, cx + 3.0f, cy + 1.5f, cx, cy + 5.0f);
    g.setColour (hot ? col::cyan : col::textFaint);
    g.fillPath (arrows);

    g.setColour (hot ? col::cyan : col::textDim);
    g.setFont (font (11.0f, Weight::semibold));
    g.drawFittedText (txt, pill.withTrimmedLeft (17.0f).withTrimmedRight (4.0f).toNearestInt(), Justification::centred, 1, 0.85f);
}

//==============================================================================
BandLabel::BandLabel (const String& l, const String& n) : Button (n), letter (l), name (n)
{
    setClickingTogglesState (true);
    setTooltip ("Solo this band. Click again for the whole otter.");
}

void BandLabel::paintButton (Graphics& g, bool highlighted, bool)
{
    const auto r = getLocalBounds().toFloat();
    const bool on = getToggleState();
    auto top = r.withHeight (r.getHeight() * 0.62f);
    auto bottom = r.withTrimmedTop (r.getHeight() * 0.60f);

    g.setColour (on ? col::orange : (highlighted ? Colours::white : col::text));
    g.setFont (font (22.0f, Weight::bold));
    g.drawText (letter, top, Justification::centredBottom, false);

    if (on)
    {
        auto badge = bottom.withSizeKeepingCentre (34.0f, 13.0f).translated (0.0f, -2.0f);
        g.setColour (col::orange);
        g.fillRoundedRectangle (badge, 2.5f);
        g.setColour (col::wellDeep);
        g.setFont (font (9.0f, Weight::bold, 0.12f));
        g.drawText ("SOLO", badge, Justification::centred, false);
    }
    else
    {
        g.setColour (highlighted ? col::textDim.brighter (0.3f) : col::textFaint);
        g.setFont (font (9.0f, Weight::semibold, 0.16f));
        g.drawText (name, bottom.translated (0.0f, -2.0f), Justification::centredTop, false);
    }
}
} // namespace otter::ui
