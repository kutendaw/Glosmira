// SPDX-FileCopyrightText: 2026 Glosmira contributors
// SPDX-License-Identifier: AGPL-3.0-only
// Lock-free microphone -> output bridge for two devices with independent clocks.
// Both sides stamp their calls with a clock, so the reader knows the *continuous* fill level and
// not just whole blocks. It resamples by a ratio steered so that even the least favourable block
// timing leaves a margin: delay never builds up and clock drift never clicks. JUCE-free, testable.
#pragma once
#include "dsp/Common.h"
#include <atomic>

namespace vfapp
{
class DriftBridge
{
public:
    /** Neither side may be running. */
    void prepare (double inputRate, double outputRate, int inputBlock, int outputBlock)
    {
        inRate = inputRate; base = inputRate / outputRate; inBlock = inputBlock; outBlock = outputBlock;
        capacity = (int64_t) (inRate * 0.5); buffer.prepare ((int) capacity * 2); buffer.clear();
        sinc.design (base > 1.0 ? 0.96 / base : 1.0);
        written = 0; pos = 0; running = false; trim = integral = 0; levelSum = 0; levelCount = 0; windowCount = 0; gain = 0; lastPush = 0;
        margin = inRate * 0.0025; dropouts = 0; fillMs = 0;
        started = false;
    }
    void push (const float* x, int n, double now) noexcept
    {
        int64_t w = written.load (std::memory_order_relaxed);
        for (int i = 0; i < n; ++i) buffer.write (w++, x != nullptr && std::isfinite (x[i]) ? x[i] : 0.0f);
        lastPush.store (now, std::memory_order_relaxed); written.store (w, std::memory_order_release);
    }
    void pull (float* out, int n, double now) noexcept
    {
        const int64_t w = written.load (std::memory_order_acquire);
        const double need = n * base * 1.01 + vf::SincTable::half + 2;
        double fill = (double) w - pos;
        if (! running)
        {
            if (fill < need + inBlock + margin) { std::fill (out, out + n, 0.0f); return; }
            pos = (double) w - (need + inBlock + margin); fill = (double) w - pos; running = true; gain = 0; levelSum = 0; levelCount = 0; windowCount = 0;
        }
        if (fill < need || fill > (double) capacity)
        {
            // Under- or overrun: fade what is left, then re-buffer with a slightly larger margin.
            if (started) dropouts.fetch_add (1, std::memory_order_relaxed);
            for (int i = 0; i < n; ++i) { gain = std::max (0.0f, gain - 1.0f / 64); out[i] = gain > 0 && fill > vf::SincTable::half + 2 ? gain * sinc.read (buffer, pos) : 0.0f; pos += base; fill -= base; }
            running = false; margin = std::min (margin + inRate * 0.001, inRate * 0.012); return;
        }
        const double sincePush = std::clamp ((now - lastPush.load (std::memory_order_relaxed)) * inRate, 0.0, (double) inBlock);
        levelSum += fill + sincePush - inBlock - need; ++levelCount; windowCount += n;
        if (windowCount * base >= inRate * 0.25)        // steer four times a second
        {
            const double error = (levelSum / levelCount - margin) / inRate; // seconds of surplus
            integral = std::clamp (integral + 0.02 * error, -0.002, 0.002);
            trim = std::clamp (0.25 * error + integral, -0.004, 0.004);     // at most ~7 cents
            fillMs.store ((float) ((levelSum / levelCount + inBlock + need) / inRate * 1000), std::memory_order_relaxed);
            levelSum = 0; levelCount = 0; windowCount = 0; started = true;
        }
        const double step = base * (1.0 + trim); const float up = 1.0f / 256;
        for (int i = 0; i < n; ++i) { gain = std::min (1.0f, gain + up); out[i] = gain * sinc.read (buffer, pos); pos += step; }
    }
    int dropoutCount() const noexcept { return dropouts.load (std::memory_order_relaxed); }
    float bufferedMs() const noexcept { return fillMs.load (std::memory_order_relaxed); }
    double currentTrim() const noexcept { return trim; }
private:
    vf::History buffer; vf::SincTable sinc; std::atomic<int64_t> written { 0 };
    double inRate = 48000, base = 1, pos = 0, trim = 0, integral = 0, levelSum = 0, margin = 96, windowCount = 0; int levelCount = 0; std::atomic<double> lastPush { 0 };
    int inBlock = 480, outBlock = 480; int64_t capacity = 24000; bool running = false, started = false; float gain = 0;
    std::atomic<int> dropouts { 0 }; std::atomic<float> fillMs { 0 };
};
}
