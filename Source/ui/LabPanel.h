#pragma once
#include "Widgets.h"
#include "../PluginProcessor.h"

namespace otter::ui
{
class LabPanel final : public juce::Component
{
public:
    explicit LabPanel (OTTerProcessor& p) : processor (p)
    {
        setTitle ("Signal diagnostics");
        setAccessible (true);
    }

    void paint (juce::Graphics& g) override
    {
        using namespace juce;
        using namespace theme;
        auto area = getLocalBounds().reduced (5, 0).toFloat();
        auto line = [&] (const String& name, const String& value, bool signal = false)
        {
            auto row = area.removeFromTop (28);
            g.setColour (col::textDim);
            g.setFont (font (12.0f, Weight::semibold));
            g.drawText (name, row.removeFromLeft (122), Justification::centredLeft);
            g.setColour (signal ? col::cyan : col::text);
            g.drawText (value, row, Justification::centredRight);
        };
        line ("Sample rate", rate > 0 ? String (rate, 0) + " Hz" : "Waiting for audio");
        line ("Host block", block > 0 ? String (block) + " samples" : String (CharPointer_UTF8 ("—")));
        line ("Callback budget", block > 0 && rate > 0 ? String (1000.0 * block / rate, 2) + " ms" : String (CharPointer_UTF8 ("—")));
        line ("Reported latency", String (latency) + " samples");
        line ("Auto Gain", fmtDb (compensation), true);
        area.removeFromTop (12);
        for (auto point : { std::pair<String, float> { "Input peak", input }, { "Output peak", output } })
        {
            line (point.first, point.second <= -120 ? "Silence" : fmtDb (point.second) + "FS", true);
            auto meter = area.removeFromTop (7);
            g.setColour (col::well);
            g.fillRoundedRectangle (meter, 3.0f);
            g.setColour (point.second > 0.0f ? col::orange : col::cyan);
            meter.setWidth (meter.getWidth() * jlimit (0.0f, 1.0f, (point.second + 72.0f) / 72.0f));
            g.fillRoundedRectangle (meter, 3.0f);
            area.removeFromTop (14);
        }
    }

private:
    OTTerProcessor& processor;
    double rate = 0.0;
    int block = 0, latency = 0;
    float input = -120.0f, output = -120.0f, compensation = 0.0f;
public:
    void refresh()
    {
        rate = processor.preparedSampleRate.load (std::memory_order_relaxed);
        block = processor.lastHostBlock.load (std::memory_order_relaxed);
        latency = processor.getLatencySamples();
        input = std::max (input - 1.2f, processor.meters.in.exchange (-120.0f));
        output = std::max (output - 1.2f, processor.meters.out.exchange (-120.0f));
        compensation = processor.meters.autoGainDb.load (std::memory_order_relaxed);
        setDescription (juce::String (rate, 0) + " Hz, " + juce::String (block)
                        + " samples per host block. Input " + fmtDb (input) + ". Output " + fmtDb (output));
        repaint();
    }
};
} // namespace otter::ui
