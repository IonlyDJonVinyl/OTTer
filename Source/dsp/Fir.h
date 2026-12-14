#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <complex>
#include <vector>

namespace otter
{
// Zero added latency. Direct convolution covers the first P taps. When a
// partition fills, its FFT tail is due starting at the very next sample.
// Pack left/right into real/imaginary parts: both use the same real kernel.
class Fir
{
    static constexpr int P = 128, N = 2 * P;
    using Pair = std::complex<float>;
    using Spectrum = std::array<Pair, N>;
    Spectrum roots {}, work {}, history {};
    std::array<Pair, P> overlap {}, tail {};
    std::array<float, P> head {};
    std::vector<Spectrum> kernels, blocks;
    int pos = 0;
    size_t cursor = 0;

    void transform (Spectrum& x, bool inverse) const noexcept
    {
        for (int i = 1, j = 0; i < N; ++i)
        {
            int bit = N >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (x[(size_t) i], x[(size_t) j]);
        }

        for (int half = 1; half < N; half *= 2)
            for (int i = 0; i < N; i += 2 * half)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = roots[(size_t) (k * (N / (2 * half)))];
                    auto& a = x[(size_t) (i + k)];
                    auto& b = x[(size_t) (i + k + half)];
                    const auto product = b * (inverse ? std::conj (w) : w);
                    b = a - product;
                    a += product;
                }
        if (inverse)
            for (auto& v : x) v *= 1.0f / N;
    }

    void advance() noexcept
    {
        if (blocks.empty()) return;
        auto& current = blocks[cursor];
        std::copy_n (history.begin(), P, current.begin());
        std::fill (current.begin() + P, current.end(), Pair {});
        transform (current, false);
        work.fill ({});
        size_t index = cursor;
        for (const auto& kernel : kernels)
        {
            const auto& input = blocks[index];
            for (size_t j = 0; j < N; ++j) work[j] += kernel[j] * input[j];
            index = (index == 0 ? blocks.size() : index) - 1;
        }
        transform (work, true);
        for (size_t i = 0; i < P; ++i)
        {
            tail[i] = overlap[i] + work[i];
            overlap[i] = work[i + P];
        }
        if (++cursor == blocks.size()) cursor = 0;
    }

public:
    void prepare (const juce::AudioBuffer<float>& ir)
    {
        const int length = ir.getNumSamples();
        for (size_t i = 0; i < N; ++i)
        {
            const double angle = -juce::MathConstants<double>::twoPi * (double) i / N;
            roots[i] = { (float) std::cos (angle), (float) std::sin (angle) };
        }
        head.fill (0.0f);
        std::copy_n (ir.getReadPointer (0), std::min (P, length), head.begin());
        kernels.assign ((size_t) std::max (0, (length - 1) / P), Spectrum {});
        for (size_t k = 0; k < kernels.size(); ++k)
        {
            const int start = (int) (k + 1) * P;
            std::copy_n (ir.getReadPointer (0, start), std::min (P, length - start), kernels[k].begin());
            transform (kernels[k], false);
        }
        blocks.resize (kernels.size());
        reset();
    }

    void reset() noexcept
    {
        for (auto& block : blocks) block.fill ({});
        history.fill ({});
        tail.fill ({});
        overlap.fill ({});
        cursor = 0;
        pos = 0;
    }

    void process (const juce::AudioBuffer<float>& input, juce::AudioBuffer<float>& output, int n) noexcept
    {
        auto* l = output.getWritePointer (0);
        auto* r = output.getWritePointer (1);
        for (int i = 0; i < n; ++i)
        {
            const auto j = (size_t) pos;
            history[j] = history[j + P] = Pair (input.getSample (0, i), input.getSample (1, i));
            auto y = tail[j];
            for (size_t k = 0; k < P; ++k) y += head[k] * history[j + P - k];
            l[i] = y.real();
            r[i] = y.imag();
            if (++pos == P)
            {
                pos = 0;
                advance();
            }
        }
    }
};
} // namespace otter

