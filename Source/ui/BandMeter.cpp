#include "BandMeter.h"
#include "../PluginProcessor.h"
#include "Thresholds.h"

using namespace juce;
using namespace otter::theme;

namespace otter::ui
{
BandMeter::BandMeter (AudioProcessorValueTreeState& state, int band)
{
    pDown = state.getParameter (bandId (band, pid::thrDown));
    pUp   = state.getParameter (bandId (band, pid::thrUp));
    setTooltip (String::fromUTF8 ("Orange edge: downward threshold, everything above it gets pushed down.\n"
                                  "Teal edge: upward threshold, everything below it gets pulled up.\n"
                                  "Bar: detector level. White marker: output peak before solo or mute. Hover for gain peaks.\n"
                                  "Legacy shows signed net dynamics gain. Drag the gap to move both thresholds. Shift for fine adjustment. Double-click to reset."));
}

void BandMeter::setLevels (float d, float o, float u, float dn)
{
    upwardDb = jmax (u, upwardDb - 1.2f);
    downwardDb = jmax (dn, downwardDb - 1.2f);
    // ballistics: instant rise, ~36 dB/s fall, so big host buffers don't flicker
    det = jmax (d, det - 1.2f);
    out = jmax (o, out - 1.2f);
    if (d >= peak) { peak = d; holdTicks = 36; }
    else if (holdTicks > 0) --holdTicks;
    else peak = jmax (-120.0f, peak - 0.9f);
    repaint();
}

Rectangle<float> BandMeter::inner() const { return getLocalBounds().toFloat().reduced (3.0f); }

float BandMeter::xForDb (float db, Rectangle<float> r)
{
    return jmap (jlimit (minDb, maxDb, db), minDb, maxDb, r.getX(), r.getRight());
}

float BandMeter::xFor (float db) const { return xForDb (db, inner()); }

float BandMeter::dbFor (float x) const
{
    const auto r = inner();
    return jlimit (minDb, maxDb, jmap (x, r.getX(), r.getRight(), minDb, maxDb));
}

float BandMeter::valueOf (RangedAudioParameter* p) const { return p->convertFrom0to1 (p->getValue()); }

void BandMeter::setDb (RangedAudioParameter* p, float db)
{
    p->setValueNotifyingHost (p->convertTo0to1 (p->getNormalisableRange().snapToLegalValue (db)));
}

int BandMeter::hitEdge (float x) const
{
    const float dd = std::abs (x - xFor (valueOf (pDown)));
    const float du = std::abs (x - xFor (jmin (valueOf (pUp), valueOf (pDown))));
    if (jmin (dd, du) <= 8.0f) return dd <= du ? 1 : 2;
    const float up = xFor (juce::jmin (valueOf (pUp), valueOf (pDown)));
    const float down = xFor (valueOf (pDown));
    return x > up && x < down ? 3 : 0;
}

void BandMeter::paint (Graphics& g)
{
    const auto outer = getLocalBounds().toFloat();
    const auto r = inner();

    // recessed well
    g.setColour (col::wellDeep);
    g.fillRoundedRectangle (outer, 4.0f);
    g.setColour (col::lineSoft);
    g.drawRoundedRectangle (outer.reduced (0.5f), 4.0f, 1.0f);

    Graphics::ScopedSaveState clip (g);
    g.reduceClipRegion (r.toNearestInt());

    const float xd = xFor (valueOf (pDown));
    const float xu = xFor (jmin (valueOf (pUp), valueOf (pDown)));

    // neutral zone between the thresholds
    g.setColour (Colour (0xff121417));
    g.fillRect (r);

    // regions
    g.setGradientFill (ColourGradient (col::upZone.withAlpha (0.55f), r.getX(), 0, col::upZone, xu, 0, false));
    g.fillRect (r.withRight (xu));
    g.setGradientFill (ColourGradient (col::downZone, xd, 0, col::downZone.withAlpha (0.7f), r.getRight(), 0, false));
    g.fillRect (r.withLeft (xd));

    // grid: every 6 dB, stronger every 24 dB
    for (float db = maxDb - 6.0f; db > minDb; db -= 6.0f)
    {
        const bool major = std::fmod (std::abs (db), 24.0f) < 0.1f;
        g.setColour (Colours::white.withAlpha (major ? 0.07f : 0.03f));
        g.drawVerticalLine (roundToInt (xFor (db)), r.getY(), r.getBottom());
    }

    // soft inner shadow along the top
    g.setGradientFill (ColourGradient (Colours::black.withAlpha (0.3f), 0, r.getY(),
                                       Colours::transparentBlack, 0, r.getY() + 6.0f, false));
    g.fillRect (r.withHeight (6.0f));

    // level bar
    const float cy = r.getCentreY();
    const float barH = 6.0f;
    const float xl = xFor (det);
    if (xl > r.getX() + 1.0f)
    {
        auto bar = Rectangle<float> (r.getX(), cy - barH * 0.5f, xl - r.getX(), barH);
        // adaptive gradient: the stops sit on the thresholds, so the bar is cyan while
        // the band gets lifted and turns orange once it crosses into downward compression
        const auto rel = [&] (float x) { return (double) jlimit (0.0f, 1.0f, (x - r.getX()) / r.getWidth()); };
        ColourGradient grad (col::cyanDeep, r.getX(), 0.0f, col::orange, r.getRight(), 0.0f, false);
        grad.addColour (rel (xu), col::cyan);
        grad.addColour (rel (xd), col::cyan.interpolatedWith (Colours::white, 0.2f));
        grad.addColour (jmin (1.0, rel (xd) + 0.05), col::orange);
        g.setGradientFill (grad);
        g.fillRoundedRectangle (bar, 2.0f);
    }

    // Show held detector peaks only when they have separated from the bar.
    if (peak > minDb && peak > det + 1.0f)
    {
        const float xp = xFor (peak);
        g.setColour (col::cyan.withAlpha (0.9f));
        g.fillRect (xp - 1.0f, cy - 7.0f, 2.0f, 14.0f);
    }

    // output marker
    if (out > minDb)
    {
        const float xo = xFor (out);
        const auto sq = Rectangle<float> (xo - 4.0f, cy - 4.0f, 8.0f, 8.0f);
        g.setColour (col::wellDeep);
        g.fillRect (sq.expanded (2.0f));
        g.setColour (col::text);
        g.fillRect (sq);
    }

    // threshold edges + grab tabs
    auto drawEdge = [&] (float x, Colour c, bool lit)
    {
        g.setColour (c.withAlpha (lit ? 1.0f : 0.75f));
        g.fillRect (x - (lit ? 1.0f : 0.75f), r.getY(), lit ? 2.0f : 1.5f, r.getHeight());
        Path tab;
        tab.addTriangle (x - 4.5f, r.getY(), x + 4.5f, r.getY(), x, r.getY() + 5.0f);
        tab.addTriangle (x - 4.5f, r.getBottom(), x + 4.5f, r.getBottom(), x, r.getBottom() - 5.0f);
        g.fillPath (tab);
    };
    const int active = dragging != 0 ? dragging : hover;
    drawEdge (xu, col::cyan.interpolatedWith (col::upZone, 0.25f), active == 2);
    drawEdge (xd, col::orange, active == 1);

    // Detector, output and gain extrema need not come from the same sample.
    // Never draw a gain vector starting at an unrelated detector peak.
    if (isMouseOver() && active == 0 && det > minDb)
    {
        g.setFont (font (11.0f, Weight::semibold));
        auto gain = [&] (float x, Colour colour, const String& label, float value)
        {
            const Rectangle<float> box (x, r.getBottom() - 15.0f, 92.0f, 14.0f);
            g.setColour (col::wellDeep.withAlpha (0.9f));
            g.fillRoundedRectangle (box, 3.0f);
            g.setColour (colour);
            g.drawText (label + String (value, 1) + " dB", box, Justification::centred, false);
        };
        gain (r.getX() + 4.0f, col::cyan, "UP  +", upwardDb);
        gain (r.getRight() - 96.0f, col::orange, "DOWN  -", downwardDb);
    }

    if (active == 1 || active == 2)
    {
        const bool down = active == 1;
        const float x = down ? xd : xu;
        const String txt = String (down ? valueOf (pDown) : jmin (valueOf (pUp), valueOf (pDown)), 1) + " dB";
        g.setFont (font (11.0f, Weight::semibold));
        const auto tag = Rectangle<float> (jlimit (r.getX(), r.getRight() - 50.0f, down ? x + 5.0f : x - 55.0f), r.getY() + 3.0f, 50.0f, 15.0f);
        g.setColour (col::wellDeep.withAlpha (0.85f));
        g.fillRoundedRectangle (tag, 2.5f);
        g.setColour (down ? col::orange : col::cyan);
        g.drawText (txt, tag, Justification::centred, false);
    }
}

void BandMeter::mouseMove (const MouseEvent& e)
{
    const int h = hitEdge ((float) e.x);
    if (h != hover) { hover = h; repaint(); }
    setMouseCursor (h != 0 ? MouseCursor::LeftRightResizeCursor : MouseCursor::NormalCursor);
}

void BandMeter::mouseExit (const MouseEvent&) { hover = 0; repaint(); }

void BandMeter::mouseDown (const MouseEvent& e)
{
    dragging = hitEdge ((float) e.x);
    if (dragging == 0)
    {
        const float x = (float) e.x;
        dragging = std::abs (x - xFor (valueOf (pDown))) < std::abs (x - xFor (valueOf (pUp))) ? 1 : 2;
    }
    dragDown = valueOf (pDown);
    dragUp = jmin (valueOf (pUp), dragDown);
    if (dragging != 2) pDown->beginChangeGesture();
    if (dragging != 1) pUp->beginChangeGesture();
    if (dragging != 3 && ! e.mods.isShiftDown()) mouseDrag (e);
}

void BandMeter::mouseDrag (const MouseEvent& e)
{
    if (dragging == 0) return;
    const float delta = (float) e.getDistanceFromDragStartX() * (maxDb - minDb) / inner().getWidth()
                      * (e.mods.isShiftDown() ? 0.1f : 1.0f);
    if (dragging == 3)
    {
        const auto pair = fitThresholds ((dragUp + dragDown) * 0.5f + delta, dragDown - dragUp);
        if (pair.first > valueOf (pDown)) { setDb (pDown, pair.second); setDb (pUp, pair.first); }
        else { setDb (pUp, pair.first); setDb (pDown, pair.second); }
    }
    else if (dragging == 1)
    {
        const float db = e.mods.isShiftDown() ? dragDown + delta : dbFor ((float) e.x);
        setDb (pDown, jmax (dragUp, db));
    }
    else
    {
        const float db = e.mods.isShiftDown() ? dragUp + delta : dbFor ((float) e.x);
        setDb (pUp, jmin (dragDown, db));
    }
    repaint();
}

void BandMeter::mouseUp (const MouseEvent&)
{
    if (dragging != 0)
    {
        if (dragging != 2) pDown->endChangeGesture();
        if (dragging != 1) pUp->endChangeGesture();
    }
    dragging = 0;
    repaint();
}

void BandMeter::mouseDoubleClick (const MouseEvent&)
{
    for (auto* p : { pDown, pUp })
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->getDefaultValue());
        p->endChangeGesture();
    }
    repaint();
}
} // namespace otter::ui
