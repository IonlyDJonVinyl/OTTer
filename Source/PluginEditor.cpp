#include "PluginEditor.h"
#include "ui/Layout.h"

using namespace juce;
using namespace otter;
using namespace otter::ui;
using namespace otter::theme;

OTTerView::OTTerView (OTTerProcessor& p)
    : proc (p),
      msChip ("M/S", "Mid/Side: compress the middle and the sides separately."),
      autoChip ("AUTO GAIN", "Keeps the output as loud as the input, so louder never fools you into 'better'."),
      clipChip ("CLIP", "Soft clipper on the output. Transparent below -1 dBFS, never above 0 dBFS."),
      deltaChip ("DELTA", "Hear only the difference: exactly what OTTer adds or removes."),
      nerdChip ("NERD ZONE", "Crossovers, protection, routing, thresholds and band controls.", true),
      nerdZone (p)
{
    setLookAndFeel (&lnf);
    auto& s = proc.apvts;

    addAndMakeVisible (header);

    // --- strip: presets, crossover mode, otter mode ----------------------
    presetBox.getProperties().set ("otter.folder", true);
    presetBox.addItemList (OTTerProcessor::getPresetNames(), 1);
    presetBox.setSelectedItemIndex (proc.currentPreset, dontSendNotification);
    presetBox.setTooltip ("Presets. 'Init' if you still know what you're doing.");
    presetBox.onChange = [this]
    {
        const int idx = presetBox.getSelectedItemIndex();
        if (idx < 0) return;
        proc.requestPreset (idx);
    };
    addAndMakeVisible (presetBox);

    // same order as the parameter's choices, so the attachment maps 1:1
    modeBox.addItemList ({ "Linear Phase  HQ", "Linear Phase  Lite", "Classic  LR4" }, 1);
    modeAttachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, pid::mode, modeBox);
    modeBox.setTooltip (String::fromUTF8 (
        "Crossover mode.\n"
        "Linear Phase HQ: no phase smear between bands (about 43 ms latency, your DAW compensates).\n"
        "Linear Phase Lite: same idea, about 11 ms, a slightly softer low split.\n"
        "Classic uses a zero-latency LR4 split. Clip oversampling adds 32 samples to all modes."));
    addAndMakeVisible (modeBox);

    otterSwitch.setToggleState (proc.isOtterMode(), dontSendNotification);
    otterSwitch.onClick = [this] { proc.setOtterMode (otterSwitch.getToggleState()); };
    addAndMakeVisible (otterSwitch);

    // --- main knobs ----------------------------------------------------------
    using Sz = LabeledKnob::Size;
    depth    = std::make_unique<Knob> (s, pid::depth, "Depth", fmtPct,
                   "How much of the compression is applied: upward, downward and makeup together. Not a dry/wet mix.", Sz::big);
    time     = std::make_unique<Knob> (s, pid::time, "Time",
                   [] (double v) { return String (otter::timePercent ((float) v), 0) + " %"; },
                   "Release time, as OTT's Time: 100 % is the default, 0-1000 %.", Sz::big);
    upward   = std::make_unique<Knob> (s, pid::upward, "Upward", fmtPct, "How hard quiet things get pulled up.", Sz::big);
    downward = std::make_unique<Knob> (s, pid::downward, "Downward", fmtPct, "How hard loud things get pushed down.", Sz::big);
    inGain   = std::make_unique<Knob> (s, pid::inGain, "In Gain", fmtDb, "Input level. More in, more otter.", Sz::big, true);
    outGain  = std::make_unique<Knob> (s, pid::outGain, "Out Gain", fmtDb, "Output level.", Sz::big, true);
    for (auto* k : { depth.get(), time.get(), upward.get(), downward.get(), inGain.get(), outGain.get() })
        addAndMakeVisible (*k);

    // --- chips -----------------------------------------------------------
    for (auto* c : { &msChip, &autoChip, &clipChip, &deltaChip, &nerdChip })
        addAndMakeVisible (*c);
    msAtt    = std::make_unique<ButtonAttachment> (s, pid::ms, msChip);
    autoAtt  = std::make_unique<ButtonAttachment> (s, pid::autoGain, autoChip);
    clipAtt  = std::make_unique<ButtonAttachment> (s, pid::clip, clipChip);
    deltaAtt = std::make_unique<ButtonAttachment> (s, pid::delta, deltaChip);
    nerdChip.setComponentID ("nerd");
    nerdChip.onClick = [this] { setNerdOpen (nerdChip.getToggleState()); };

    // Discard peaks collected while no editor was consuming them.
    for (int b = 0; b < numBands; ++b)
    {
        proc.meters.bandDet[b].exchange (-120.0f);
        proc.meters.bandOut[b].exchange (-120.0f);
        proc.meters.bandUp[b].exchange (0.0f);
        proc.meters.bandDown[b].exchange (0.0f);
    }

    // --- bands (index 0 = LOW, drawn bottom row) ------------------------
    const char* letters[numBands] = { "L", "M", "H" };
    for (int b = 0; b < numBands; ++b)
    {
        meters[b] = std::make_unique<BandMeter> (s, b);
        addAndMakeVisible (*meters[b]);

        gainValues[b] = std::make_unique<DragValue> (DragValue::Style::gain);
        gainAtts[b] = std::make_unique<SliderAttachment> (s, bandId (b, pid::gain), *gainValues[b]);
        gainValues[b]->textFromValueFunction = fmtDb;
        gainValues[b]->setTooltip ("Band output gain. Drag up/down, double-click to reset.");
        if (auto* prm = s.getParameter (bandId (b, pid::gain)))
            gainValues[b]->setDoubleClickReturnValue (true, prm->convertFrom0to1 (prm->getDefaultValue()));
        addAndMakeVisible (*gainValues[b]);

        bandLabels[b] = std::make_unique<BandLabel> (letters[b], bandNames[b]);
        soloAtts[b] = std::make_unique<ButtonAttachment> (s, bandId (b, pid::solo), *bandLabels[b]);
        addAndMakeVisible (*bandLabels[b]);
    }

    xHighAtt = std::make_unique<SliderAttachment> (s, pid::xhigh, xHigh);
    xLowAtt  = std::make_unique<SliderAttachment> (s, pid::xlow, xLow);
    for (auto* x : { &xHigh, &xLow })
    {
        x->textFromValueFunction = fmtHz;
        x->setTooltip ("Crossover frequency. Drag up/down. OTT can't do this.");
        addAndMakeVisible (*x);
    }
    xHigh.setDoubleClickReturnValue (true, 2500.0);
    xLow.setDoubleClickReturnValue (true, 88.3);

    addChildComponent (nerdZone);
    addChildComponent (updateNotice);
    header.onCheckForUpdates = [this] { updateNotice.checkManually(); };

    setSize (layout::mainW, layout::height);
    startTimerHz (30);
}

OTTerView::~OTTerView()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void OTTerView::setNerdOpen (bool open)
{
    nerdOpen = open;
    nerdZone.setVisible (open);
    // the main panel keeps its size; the window grows to the right
    setSize (layout::mainW + (open ? layout::nerdW : 0), layout::height);
    if (onNerdToggled) onNerdToggled();
}

//==============================================================================
void OTTerView::paint (Graphics& g)
{
    using namespace layout;
    const auto all = getLocalBounds().toFloat();
    g.fillAll (col::window);

    // one chassis for main + nerd zone
    const auto chassis = all.reduced (1.0f);
    g.setGradientFill (ColourGradient (col::chassisTop, 0, 0, col::chassisBottom, 0, all.getBottom(), false));
    g.fillRoundedRectangle (chassis, 8.0f);
    g.setColour (Colours::black);
    g.drawRoundedRectangle (chassis, 8.0f, 1.0f);

    if (nerdOpen)
    {
        // the zone sits a shade deeper, separated by a machined seam
        const auto zone = Rectangle<float> ((float) mainW, 1.0f, (float) nerdW - 1.0f, all.getHeight() - 2.0f);
        g.setColour (Colours::black.withAlpha (0.22f));
        g.fillRect (zone);
        g.setColour (col::line);
        g.drawVerticalLine (mainW, 1.0f, all.getBottom() - 1.0f);
    }

    // divider between mode box and otter switch
    g.setColour (col::line);
    g.drawVerticalLine (mainW - margin - 186, (float) stripY + 6.0f, (float) (stripY + stripH) - 6.0f);

    // dB scale under the band stack
    const auto meterArea = meters[0]->getBounds().toFloat().reduced (3.0f, 0.0f);
    g.setFont (font (9.0f, Weight::regular, 0.04f));
    g.setColour (col::textFaint);
    for (int db = -72; db <= 0; db += 12)
    {
        const float x = BandMeter::xForDb ((float) db, meterArea);
        const String t = db == 0 ? "0 dB" : String (db);
        g.drawText (t, Rectangle<float> (x - 20.0f, (float) scaleY, 40.0f, 11.0f),
                    db == 0 ? Justification::centredRight : Justification::centred, false);
    }

    // crossover leaders: from each pill to the meter column
    g.setColour (col::lineSoft);
    for (auto* x : { &xHigh, &xLow })
    {
        const auto r = x->getBounds();
        g.drawHorizontalLine (r.getCentreY(), (float) r.getRight() + 4.0f, (float) meters[0]->getX() + 10.0f);
    }
}

void OTTerView::resized()
{
    using namespace layout;

    header.setBounds (margin, headerY, mainW - 2 * margin, headerH + Header::pawOverhang);

    // strip
    {
        auto strip = Rectangle<int> (margin, stripY, mainW - 2 * margin, stripH);
        otterSwitch.setBounds (strip.removeFromRight (172));
        strip.removeFromRight (28);
        modeBox.setBounds (strip.removeFromRight (176));
        strip.removeFromRight (10);
        presetBox.setBounds (strip);
    }

    // six main knobs
    {
        auto row = Rectangle<int> (margin, knobsY, mainW - 2 * margin, knobsH);
        const int w = row.getWidth() / 6;
        for (auto* k : { depth.get(), time.get(), upward.get(), downward.get(), inGain.get(), outGain.get() })
            k->setBounds (row.removeFromLeft (w));
    }

    // chips
    {
        auto row = Rectangle<int> (margin, chipsY, mainW - 2 * margin, chipsH);
        const int gap = 8;
        const int w = (row.getWidth() - 4 * gap) / 5;
        for (auto* c : { (Button*) &msChip, (Button*) &autoChip, (Button*) &clipChip, (Button*) &deltaChip, (Button*) &nerdChip })
        {
            c->setBounds (row.removeFromLeft (w));
            row.removeFromLeft (gap);
        }
    }

    // bands: HIGH on top
    const int meterX = margin + gainColW + 8;
    const int meterW = mainW - margin - labelColW - 6 - meterX;
    for (int b = 0; b < numBands; ++b)
    {
        const int y = rowTop (numBands - 1 - b);
        gainValues[b]->setBounds (margin, y, gainColW, rowH);
        meters[b]->setBounds (meterX, y, meterW, rowH);
        bandLabels[b]->setBounds (mainW - margin - labelColW, y, labelColW, rowH);
    }
    xHigh.setBounds (margin, rowTop (0) + rowH + 2, gainColW, rowGap - 4);
    xLow.setBounds  (margin, rowTop (1) + rowH + 2, gainColW, rowGap - 4);

    nerdZone.setBounds (mainW, 0, nerdW, height);
    updateNotice.setBounds (getLocalBounds());
}

void OTTerView::timerCallback()
{
    presetBox.setSelectedItemIndex (proc.currentPreset, dontSendNotification);
    auto& m = proc.meters;
    for (int b = 0; b < numBands; ++b)
        meters[b]->setLevels (m.bandDet[b].exchange (-120.0f), m.bandOut[b].exchange (-120.0f),
                              m.bandUp[b].exchange (0.0f), m.bandDown[b].exchange (0.0f));

    if (otterSwitch.getToggleState() != proc.isOtterMode())
        otterSwitch.setToggleState (proc.isOtterMode(), dontSendNotification);

    if (nerdOpen)
        nerdZone.refreshReadouts();
}

//==============================================================================
OTTerEditor::OTTerEditor (OTTerProcessor& p)
    : AudioProcessorEditor (p), proc (p), view (p)
{
    addAndMakeVisible (view);
    view.onNerdToggled = [this] { applyScale (scale); }; // same scale, new width
    setResizable (true, true);
    applyScale ((float) proc.apvts.state.getProperty ("uiScale", defaultScale));
}

void OTTerEditor::applyScale (float s)
{
    scale = jlimit (minScale, maxScale, s);
    const int w = view.getWidth(), h = view.getHeight();
    constrainer.setFixedAspectRatio ((double) w / (double) h);
    constrainer.setSizeLimits (roundToInt (w * minScale), roundToInt (h * minScale),
                               roundToInt (w * maxScale), roundToInt (h * maxScale));
    setConstrainer (&constrainer);
    setSize (roundToInt (w * scale), roundToInt (h * scale));
}

void OTTerEditor::resized()
{
    // the design height never changes (Nerd Zone only adds width), so it defines the scale
    scale = jlimit (minScale, maxScale, (float) getHeight() / (float) layout::height);
    view.setTransform (AffineTransform::scale (scale));
    view.setTopLeftPosition (0, 0);
    proc.apvts.state.setProperty ("uiScale", scale, nullptr);
}
