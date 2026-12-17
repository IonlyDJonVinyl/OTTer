#include "NerdZone.h"
#include "BandControls.h"
#include "AuditionPanel.h"
#include "LabPanel.h"
#include "Thresholds.h"
#include "Layout.h"
#include "../PluginProcessor.h"

using namespace juce;
using namespace otter::theme;

namespace otter::ui
{
static constexpr const char* columnNames[4] = { "UP", "DOWN", "ATTACK", "RELEASE" };
static constexpr int matrixLeft = 40;   // room for the row letters

NerdZone::NerdZone (OTTerProcessor& p) : proc (p)
{
    auto& s = proc.apvts;
    xLow  = std::make_unique<LabeledKnob> (s, pid::xlow, "Low X-Over", fmtHz,
                                           "Crossover between LOW and MID.", LabeledKnob::Size::big);
    xHigh = std::make_unique<LabeledKnob> (s, pid::xhigh, "High X-Over", fmtHz,
                                           "Crossover between MID and HIGH.", LabeledKnob::Size::big);
    instancesKnob = std::make_unique<LabeledKnob> (s, pid::instances, "Instances",
                                                   [] (double v) { return String ("x ") + String (roundToInt (v)); },
                                                   "Stack this OTTer in series with itself. 1 is a single instance, 20 chains twenty copies.",
                                                   LabeledKnob::Size::big);
    addAndMakeVisible (*xLow);
    addAndMakeVisible (*xHigh);
    addAndMakeVisible (*instancesKnob);

    const char* ids[4]  = { pid::upAmt, pid::downAmt, pid::attack, pid::release };
    const char* tips[4] = { "Upward depth for this band (times the big UPWARD knob).",
                            "Downward depth for this band (times the big DOWNWARD knob).",
                            "Attack for this band.",
                            "Release for this band at Time 100 % (TIME scales it)." };
    for (int b = 0; b < numBands; ++b)
        for (int k = 0; k < 4; ++k)
        {
            matrix[b][k] = std::make_unique<LabeledKnob> (s, bandId (b, ids[k]), String(), k < 2 ? fmtPct : fmtMs,
                                                          tips[k], LabeledKnob::Size::mini);
            addAndMakeVisible (*matrix[b][k]);
        }

    page.setComponentID ("advancedPage");
    page.addSectionHeading ("Dynamics");
    page.addItem ("Crossover & bands", 1);
    page.addItem ("Thresholds", 4);
    page.addItem ("Band controls", 5);
    page.addItem ("Detection", 6);
    page.addItem ("Advanced dynamics", 7);
    page.addItem ("Instances", 13);
    page.addSectionHeading ("Protection and routing");
    page.addItem ("Protection", 2);
    page.addItem ("Routing & gain", 3);
    page.addItem ("Output", 11);
    page.addItem ("Clean crossover", 12);
    page.addSectionHeading ("Audition and diagnostics");
    page.addItem ("Compare", 8);
    page.addItem ("Characters", 9);
    page.addItem ("Lab", 10);
    page.onChange = [this] { showPage(); };
    page.setSelectedId (1, dontSendNotification);
    addAndMakeVisible (page);
    firSlope.addItemList ({ "FIR Transition / Original", "FIR Transition / Narrow", "FIR Transition / Wide" }, 1);
    firSlope.setTooltip ("Applies to HQ and Lite. Narrow separates adjacent bands more sharply. "
                         "Wide gives stronger stopband rejection. All three use the same latency.");
    firSlopeAttachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, pid::firSlope, firSlope);
    addChildComponent (firSlope);
    addToggle (2, 214, pid::guard, "NOISE GUARD", "Fade upward gain near the detector floor. The signal stays audible.");
    addValue (2, 250, pid::noiseFloor, "Noise floor", fmtDb, "No upward gain below this level.");
    addValue (2, 286, pid::noiseRange, "Transition", fmtDb, "Range above the floor for a smooth return to full upward gain.");
    addToggle (2, 322, pid::adaptiveGuard, "ADAPTIVE NOISE FLOOR",
               "Noise Guard tracks quiet sustained noise up to 12 dB above the manual floor.");
    addToggle (2, 357, pid::limitUp, "LIMIT UPWARD GAIN", "Cap upward gain independently of Noise Guard.");
    addValue (2, 390, pid::maxUp, "Maximum lift", fmtDb, "Limit the upward branch before makeup.");
    addValue (2, 429, pid::punch, "Punch Protect", fmtPct, "Relax downward reduction by up to 6 dB on attacks. Zero disables protection.");
    addValue (2, 462, pid::onset, "Onset threshold", fmtDb, "Fast versus slow power difference. Lower detects more transients.");
    addValue (2, 495, pid::recovery, "Recovery", fmtMs, "How quickly the detector restores normal compression.");
    addValue (2, 532, pid::subAmount, "Sub Protect", fmtPct,
              "Ease compression and makeup at the bottom of LOW. Sub restoration is limited to 9 dB. Band trim still applies.");
    addValue (2, 565, pid::subFrequency, "Sub frequency", fmtHz,
              "Set the frequency of the gradual transition. Sub Protect acts only on the LOW band.");
    addValue (3, 212, pid::mix, "Mix", fmtPct, "Blend original and processed audio after output gain and clipping.");
    addToggle (3, 250, pid::phasematch, "PHASE-MATCHED DRY", "Use the Classic allpass phase on dry audio. Off keeps the original waveform.");
    gainMode.addItemList ({ "Auto Gain  /  Adaptive", "Auto Gain  /  Learn", "Auto Gain  /  Learned" }, 1);
    gainMode.setTooltip ("Enable Auto Gain on the main panel. Learn integrates the playing audio. Learned holds the result.");
    gainMode.setBounds (14, 304, 288, 32);
    gainModeAttachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, pid::automode, gainMode);
    addChildComponent (gainMode);
    addToggle (3, 344, pid::autofreeze, "FREEZE AUTO GAIN", "Pause measurement and hold the current target.");
    addToggle (3, 398, pid::bypass, "INTERNAL BYPASS", "Return the original delayed input, overriding Delta, clipping and trims.");
    addToggle (3, 436, pid::legacydelta, "LEGACY DELTA", "Use the original Delta reference and gain order for older projects.");
    auto* thresholds = controls.add (new Thresholds (s));
    thresholds->getProperties().set ("tab", 4);
    thresholds->setBounds (14, 212, 288, 380);
    addChildComponent (thresholds);
    addValue (3, 494, pid::stereolink, "Stereo Link", fmtPct, "0% independent L/R, 100% shared dynamics. Mid and Side always run independently.");
    auto* switches = controls.add (new BandControls (s));
    switches->getProperties().set ("tab", 5);
    switches->setBounds (14, 212, 288, 380);
    addChildComponent (switches);
    clipRate.addItemList ({ "Clip oversampling  /  1x", "Clip oversampling  /  2x", "Clip oversampling  /  4x",
                            "Clip oversampling  /  8x" }, 1);
    clipRate.setTooltip ("Only the clipper runs faster. 2x to 8x add 32 samples, including when Clip is off. Change while stopped.");
    clipRate.setBounds (14, 388, 288, 32);
    clipRateAttachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, pid::clipRate, clipRate);
    addChildComponent (clipRate);
    addToggle (6, 350, pid::dynamicsLookahead, "DYNAMICS LOOKAHEAD  /  3 MS",
               "Delay the processed audio so band dynamics can anticipate peaks. Change while stopped.");
    addToggle (6, 315, pid::externalSidechain, "EXTERNAL SIDECHAIN",
               "Route a mono or stereo key track to the plug-in sidechain input. OTT Model only.");
    addToggle (6, 280, pid::firHighGuard, "FIR HIGH GUARD",
               "In Linear Phase HQ and Lite, let upper mids inform the HIGH detector to avoid excessive lift. "
               "OTT Model only. Turn off for the pre-1.1.2 sound.");
    addValue (6, 245, pid::adaptiveRelease, "Adaptive Release", fmtPct,
              "OTT Model only. Let isolated hits recover faster and sustained input recover more slowly.");
    addToggle (6, 210, pid::staticFit137, "OTT 1.37 STATIC FIT",
               "OTT Model only. Adjust static compression curves toward measured Xfer OTT 1.37. The Time law stays the same.");
    for (int b = 0; b < numBands; ++b)
    {
        auto* choices = new ComboBox();
        controls.add (choices);
        const int y = layout::rowTop (numBands - 1 - b) + 10;
        auto* name = new Label ({}, String (bandNames[b]));
        controls.add (name);
        name->setFont (font (12.0f, Weight::semibold));
        name->setBounds (18, y, 85, 30);
        choices->addItemList ({ "Model", "Peak", "RMS", "Hybrid" }, 1);
        choices->setBounds (106, y, 192, 30);
        choices->setTooltip ("Model follows original power. Peak catches transients. RMS smooths power. Hybrid blends peak and RMS.");
        for (auto* control : { static_cast<Component*> (name), static_cast<Component*> (choices) })
        {
            control->getProperties().set ("tab", 6);
            addChildComponent (control);
        }
        detectorAttachments.add (new AudioProcessorValueTreeState::ComboBoxAttachment (s, bandId (b, pid::detector), *choices));
    }
    const auto kneeValue = [] (double db) { return db == 0.0 ? String ("Engine") : fmtDb (db); };
    const auto limitValue = [] (double db) { return db == 0.0 ? String ("Off") : fmtDb (db); };
    for (int b = numBands - 1; b >= 0; --b)
    {
        const int row = 211 + (numBands - 1 - b) * 107;
        const String band (bandNames[b]);
        addValue (7, row, bandId (b, pid::upKnee), band + " upward knee", kneeValue,
                  "Soften the upward transition, constrained by Threshold Gap. Engine restores the native knee.");
        addValue (7, row + 33, bandId (b, pid::downKnee), band + " downward knee", kneeValue,
                  "Soften the downward transition, constrained by Threshold Gap. Engine restores the native knee.");
        addValue (7, row + 66, bandId (b, pid::maxReduction), band + " max reduction", limitValue,
                  "Limit the downward branch in dB. Off leaves the engine's full reduction.");
    }
    addValue (7, 539, pid::midTrim, "Mid trim", fmtDb,
              "Adjust processed Mid after dynamics, before decoding. Active in stereo M/S mode only.");
    addValue (7, 575, pid::sideTrim, "Side trim", fmtDb,
              "Adjust processed Side after dynamics, before decoding. Active in stereo M/S mode only.");

    auto* comparison = controls.add (new AuditionPanel (proc));
    comparison->getProperties().set ("tab", 8);
    comparison->setBounds (14, 212, 288, 365);
    addChildComponent (comparison);
    const StringArray characters { "Classic", "Clean", "Punchy", "Absolutely Cooked" };
    constexpr const char* descriptions[] = { "Reset dynamics to the OTT Model defaults.",
        "Lighter dynamics with Noise Guard and a 12 dB cap.",
        "Less upward gain, with Punch and Sub Protect.",
        "Full strength with tight thresholds." };
    for (int i = 0; i < characters.size(); ++i)
    {
        auto* button = new TextButton (characters[i]);
        button->setTitle (characters[i]);
        button->setTooltip (descriptions[i]);
        button->setColour (TextButton::buttonColourId, col::panel);
        button->onClick = [this, i] { proc.requestCharacter (i); };
        button->getProperties().set ("tab", 9);
        button->setBounds (14, 212 + i * 74, 288, 32);
        controls.add (button);
        addChildComponent (button);
        auto* detail = new Label ({}, descriptions[i]);
        detail->setFont (font (12.0f));
        detail->setColour (Label::textColourId, col::textDim);
        detail->getProperties().set ("tab", 9);
        detail->setBounds (14, 246 + i * 74, 288, 28);
        controls.add (detail);
        addChildComponent (detail);
    }
    auto* lab = controls.add (new LabPanel (proc));
    lab->getProperties().set ("tab", 10);
    lab->setBounds (14, 212, 288, 365);
    addChildComponent (lab);
    limitMode.addItemList ({ "Limiter / Off", "Limiter / Instant", "Limiter / 3 ms Lookahead" }, 1);
    limitMode.setTitle ("Output Limiter");
    limitMode.setTooltip ("Limit peaks after Mix. Lookahead adds 3 ms of latency. Change lookahead while stopped.");
    limitMode.setBounds (14, 214, 288, 32);
    limitModeAttachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, pid::outputLimitMode, limitMode);
    addChildComponent (limitMode);
    addValue (11, 258, pid::outputLimitCeiling, "Sample ceiling", fmtDb,
              "Maximum level of individual samples. Bypass and 0% Mix skip the limiter.");
    addToggle (12, 214, pid::cleanSplit, "CLEAN SPLIT",
               "Use a complementary first-order split in Classic mode. A neutral mix retains the original phase. "
               "HQ and Lite ignore this preference.");
    clipCurve.addItemList ({ "Clip curve  /  Soft", "Clip curve  /  Hard", "Clip curve  /  Saturation" }, 1);
    clipCurve.setTooltip ("Shape used when Clip is on. The selected clip oversampling applies to every curve.");
    clipCurve.setBounds (14, 444, 288, 32);
    clipCurveAttachment = std::make_unique<AudioProcessorValueTreeState::ComboBoxAttachment> (s, pid::clipCurve, clipCurve);
    addChildComponent (clipCurve);
    refreshReadouts();
    showPage();
}

void NerdZone::addToggle (int tab, int y, const String& id, const char* text, const char* tip)
{
    auto* button = new ToggleChip (text, tip);
    controls.add (button);
    button->getProperties().set ("tab", tab);
    button->setBounds (14, y, 288, 30);
    addChildComponent (button);
    toggles.add (new AudioProcessorValueTreeState::ButtonAttachment (proc.apvts, id, *button));
}

void NerdZone::addValue (int tab, int y, const String& id, const String& text, Formatter fmt, const char* tip)
{
    auto* label = new Label ({}, text);
    controls.add (label);
    label->setFont (font (13.0f, Weight::semibold));
    label->setColour (Label::textColourId, col::textDim);
    label->setBounds (18, y, 156, 30);
    auto* value = new DragValue (DragValue::Style::xover);
    controls.add (value);
    value->setBounds (176, y, 122, 30);
    value->setTooltip (tip);
    sliders.add (new AudioProcessorValueTreeState::SliderAttachment (proc.apvts, id, *value));
    value->textFromValueFunction = std::move (fmt);
    if (const auto* parameter = proc.apvts.getParameter (id))
        value->setDoubleClickReturnValue (true, parameter->convertFrom0to1 (parameter->getDefaultValue()));
    for (auto* control : { static_cast<Component*> (label), static_cast<Component*> (value) })
    {
        control->getProperties().set ("tab", tab);
        addChildComponent (control);
    }
}

void NerdZone::showPage()
{
    const int selected = page.getSelectedId();
    gainMode.setVisible (selected == 3);
    clipRate.setVisible (selected == 11);
    clipCurve.setVisible (selected == 11);
    firSlope.setVisible (selected == 1);
    limitMode.setVisible (selected == 11);
    xLow->setVisible (selected == 1);
    xHigh->setVisible (selected == 1);
    instancesKnob->setVisible (selected == 13);
    for (auto& row : matrix)
        for (auto& knob : row) knob->setVisible (selected == 1);
    for (auto* child : controls)
        child->setVisible ((int) child->getProperties()["tab"] == selected);
    repaint();
}

void NerdZone::refreshReadouts()
{
    const int lat = proc.getLatencySamples();
    const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
    String l = lat == 0 ? String ("0 smp") : String (lat) + " smp  /  " + String (1000.0 * lat / sr, 1) + " ms";
    const float ag = proc.meters.autoGainDb.load();
    String a = proc.apvts.getRawParameterValue (pid::autoGain)->load() > 0.5f ? fmtDb (ag) : String ("off");
    static const char* modeNames[] = { "Linear Phase HQ", "Linear Phase Lite", "Classic" };
    const int mode = jlimit (0, 2, (int) proc.apvts.getRawParameterValue (pid::mode)->load());
    String m = modeNames[mode];
    firSlope.setEnabled (mode != classic);

    if (page.getSelectedId() == 10)
        for (auto* control : controls)
            if (auto* lab = dynamic_cast<LabPanel*> (control))
                lab->refresh();

    if (l != latencyText || a != autoGainText || m != modeText)
    {
        latencyText = l; autoGainText = a; modeText = m;
        repaint (0, 0, getWidth(), layout::knobsY);
    }
}

void NerdZone::resized()
{
    using namespace layout;
    const int w = getWidth();
    page.setBounds (14, stripY, w - 28, stripH);
    firSlope.setBounds (14, 328, w - 28, 26);

    // crossover knobs share the main knob row
    const int kw = 98;
    xLow->setBounds (w / 2 - kw - 8, knobsY, kw, knobsH);
    xHigh->setBounds (w / 2 + 8, knobsY, kw, knobsH);
    // Instances: one large knob centred in the page area below the selector
    const int instW = 220, instH = 238;
    const int areaTop = stripY + stripH + 6, areaBottom = getHeight() - margin;
    instancesKnob->setBounds ((w - instW) / 2, (areaTop + areaBottom - instH) / 2, instW, instH);

    // matrix rows line up with the band meters (HIGH on top)
    const int colW = (w - matrixLeft - 14) / 4;
    for (int b = 0; b < numBands; ++b)
    {
        const int row = numBands - 1 - b;
        const int y = rowTop (row) - 4;
        for (int k = 0; k < 4; ++k)
            matrix[b][k]->setBounds (matrixLeft + k * colW, y, colW, rowH + 8);
    }
}

void NerdZone::paint (Graphics& g)
{
    using namespace layout;
    const auto b = getLocalBounds().toFloat();

    // engineering-paper grid: the zone's own personality
    g.setColour (Colours::white.withAlpha (0.018f));
    for (float x = 8.0f; x < b.getWidth(); x += 12.0f) g.drawVerticalLine ((int) x, 0.0f, b.getHeight());
    for (float y = 8.0f; y < b.getHeight(); y += 12.0f) g.drawHorizontalLine ((int) y, 0.0f, b.getWidth());

    // title block, same height as the main header
    auto title = Rectangle<float> (14.0f, (float) headerY, b.getWidth() - 28.0f, (float) headerH);
    g.setColour (col::panel.withAlpha (0.85f));
    g.fillRoundedRectangle (title, 6.0f);
    g.setColour (col::lineSoft);
    g.drawRoundedRectangle (title.reduced (0.5f), 6.0f, 1.0f);

    // nerd glasses glyph
    {
        const float gx = title.getX() + 18.0f, gy = title.getY() + 26.0f;
        g.setColour (col::orange);
        g.drawRoundedRectangle (gx, gy, 18.0f, 12.0f, 3.0f, 2.2f);
        g.drawRoundedRectangle (gx + 24.0f, gy, 18.0f, 12.0f, 3.0f, 2.2f);
        g.drawLine (gx + 18.0f, gy + 4.0f, gx + 24.0f, gy + 4.0f, 2.2f);
        g.fillRect (gx + 19.5f, gy + 3.0f, 3.0f, 5.0f); // the tape
    }

    g.setColour (col::text);
    g.setFont (font (26.0f, Weight::bold, 0.04f));
    g.drawText ("NERD ZONE", Rectangle<float> (title.getX() + 72.0f, title.getY() + 16.0f, 220.0f, 32.0f),
                Justification::centredLeft, false);
    // engine readouts
    auto rows = Rectangle<float> (title.getX() + 18.0f, title.getY() + 74.0f, title.getWidth() - 36.0f, 48.0f);
    auto readout = [&] (const String& k, const String& v, Rectangle<float> r)
    {
        g.setColour (col::textFaint);
        g.setFont (font (10.0f, Weight::semibold, 0.14f));
        g.drawText (k, r, Justification::centredLeft, false);
        g.setColour (col::text);
        g.setFont (font (12.0f, Weight::regular));
        g.drawText (v, r, Justification::centredRight, false);
    };
    const float rh = rows.getHeight() / 3.0f;
    readout ("CROSSOVER", modeText, rows.removeFromTop (rh));
    readout ("LATENCY", latencyText, rows.removeFromTop (rh));
    readout ("AUTO GAIN", autoGainText, rows.removeFromTop (rh));

    if (page.getSelectedId() != 1) return;

    // matrix column headers
    const float colW = (b.getWidth() - matrixLeft - 14.0f) / 4.0f;
    g.setFont (font (10.0f, Weight::semibold, 0.14f));
    g.setColour (col::textDim);
    for (int k = 0; k < 4; ++k)
        g.drawText (columnNames[k], Rectangle<float> (matrixLeft + k * colW, (float) bandsY - 20.0f, colW, 14.0f),
                    Justification::centred, false);

    // row letters + separators
    const char* letters[3] = { "H", "M", "L" };
    for (int row = 0; row < 3; ++row)
    {
        const float y = (float) rowTop (row);
        g.setColour (col::text);
        g.setFont (font (18.0f, Weight::bold));
        g.drawText (letters[row], Rectangle<float> (12.0f, y, 24.0f, (float) rowH), Justification::centred, false);
        if (row < 2)
        {
            g.setColour (col::lineSoft);
            g.drawHorizontalLine (roundToInt (y + rowH + rowGap * 0.5f), 14.0f, b.getWidth() - 14.0f);
        }
    }
}
} // namespace otter::ui
