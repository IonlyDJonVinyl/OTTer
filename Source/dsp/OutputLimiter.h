#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace otter
{
// Stereo-linked sample peak limiter. The queue retains the maximum peak
// between the delayed sample and the newest input sample.
class OutputLimiter
{
public:
    enum Mode { off, instant, lookahead };
    struct Frame
    {
        float left = 0, right = 0;           // programme that drives the limiter
        float monitorL = 0, monitorR = 0;    // programme or the Delta difference
        float dryL = 0, dryR = 0;            // reference for the bypass fade
        bool limit = false, difference = false;
    };

    static int delaySamples (double sampleRate) noexcept
    {
        return std::max (1, (int) std::lround (0.003 * sampleRate));
    }

    void prepare (double sampleRate)
    {
        const auto delay = (std::size_t) delaySamples (sampleRate);
        frames.resize (delay);
        peaks.resize (delay + 1);
        gains.resize (delay + 1);
        release = (float) -std::expm1 (-1.0 / (0.055 * sampleRate));
        reset();
    }

    void reset() noexcept
    {
        std::fill (frames.begin(), frames.end(), Frame {});
        std::fill (gains.begin(), gains.end(), 1.0f);
        gainSum = (double) gains.size();
        framePosition = gainPosition = peakHead = peakCount = 0;
        time = 0;
        gain = 1.0f;
    }

    Frame process (Frame frame, float ceiling, Mode mode) noexcept
    {
        if (mode == off) return frame;
        float peak = measurePeak (frame);
        const bool delay = mode == lookahead;
        if (delay)
        {
            peak = pushPeak (peak);
            std::swap (frame, frames[framePosition]);
            if (++framePosition == frames.size()) framePosition = 0;
        }

        const float target = requiredGain (peak, ceiling);
        gain = target < gain ? target : gain + release * (target - gain);
        float applied = gain;
        if (delay)
        {
            // The moving average ramps the reduction in advance of the peak.
            gainSum += (double) gain - gains[gainPosition];
            gains[gainPosition] = gain;
            if (++gainPosition == gains.size()) gainPosition = 0;
            applied = (float) (gainSum / (double) gains.size());
        }

        if (! frame.limit) return frame;
        applied = std::min (applied, requiredGain (measurePeak (frame), ceiling));
        if (applied >= 1.0f) return frame;
        if (frame.difference)
        {
            frame.monitorL += (applied - 1.0f) * frame.left;
            frame.monitorR += (applied - 1.0f) * frame.right;
        }
        else
        {
            frame.monitorL = applied * frame.left;
            frame.monitorR = applied * frame.right;
        }
        return frame;
    }

private:
    struct Peak { std::uint64_t time; float value; };
    std::vector<Frame> frames;
    std::vector<Peak> peaks;
    std::vector<float> gains;
    std::size_t framePosition = 0, gainPosition = 0, peakHead = 0, peakCount = 0;
    std::uint64_t time = 0;
    double gainSum = 0;
    float release = 0, gain = 1.0f;

    static float measurePeak (const Frame& frame) noexcept
    {
        return frame.limit ? std::max (std::abs (frame.left), std::abs (frame.right)) : 0.0f;
    }

    static float requiredGain (float peak, float ceiling) noexcept
    {
        return peak > ceiling ? ceiling / peak : 1.0f;
    }

    std::size_t peakIndex (std::size_t offset) const noexcept
    {
        const auto index = peakHead + offset;
        return index >= peaks.size() ? index - peaks.size() : index;
    }

    float pushPeak (float peak) noexcept
    {
        if (peakCount != 0 && time - peaks[peakHead].time > frames.size())
        {
            peakHead = peakIndex (1);
            --peakCount;
        }
        // A decreasing deque. Each frame enters and leaves at most once.
        while (peakCount != 0 && peaks[peakIndex (peakCount - 1)].value <= peak)
            --peakCount;
        peaks[peakIndex (peakCount++)] = { time++, peak };
        return peaks[peakHead].value;
    }
};
} // namespace otter
