#pragma once

#include <array>
#include <atomic>
#include <cstddef>

// ---------------------------------------------------------------------------
// AudioSink — carries cycle-accurate speaker levels from the emulator thread
// to the audio callback.
//
// The emulator adds one level per CPU cycle. The sink averages those down to
// the output rate (which is what a speaker cone does with a one-bit toggle),
// removes the DC offset, and queues the result in a lock-free ring. If the
// machine runs faster than real time the ring fills and extra samples are
// dropped; if it stops, the ring drains to silence.
// ---------------------------------------------------------------------------
class AudioSink {
public:
    static constexpr float kSampleRate = 44100.0f;

    void setClock(double hz) { step_ = kSampleRate / hz; }

    void clear() {
        acc_ = 0.0; sum_ = 0.0f; count_ = 0; dcIn_ = dcOut_ = 0.0f;
    }

    // Emulator thread: one call per CPU cycle, level in -1..1.
    void add(float level) {
        sum_ += level;
        ++count_;
        acc_ += step_;
        if (acc_ < 1.0) return;
        acc_ -= 1.0;
        const float in = sum_ / static_cast<float>(count_);
        sum_ = 0.0f; count_ = 0;
        dcOut_ = in - dcIn_ + 0.995f * dcOut_;
        dcIn_  = in;
        const size_t w = write_.load(std::memory_order_relaxed);
        const size_t n = (w + 1) % ring_.size();
        if (n == read_.load(std::memory_order_acquire)) return;   // full: drop
        ring_[w] = dcOut_;
        write_.store(n, std::memory_order_release);
    }

    // Audio thread: mix queued samples into out.
    void mixInto(float* out, int frames) {
        size_t r = read_.load(std::memory_order_relaxed);
        const size_t w = write_.load(std::memory_order_acquire);
        // If the emulator has got well ahead of the sound card, skip forward
        // so what you hear stays close to what you see.
        const size_t queued = (w + ring_.size() - r) % ring_.size();
        if (queued > 4096) r = (r + queued - 1536) % ring_.size();
        for (int i = 0; i < frames && r != w; ++i) {
            last_ = ring_[r];
            r = (r + 1) % ring_.size();
            out[i] += last_;
        }
        read_.store(r, std::memory_order_release);
    }

private:
    double step_  = 0.0;
    double acc_   = 0.0;
    float  sum_   = 0.0f;
    int    count_ = 0;
    float  dcIn_  = 0.0f;
    float  dcOut_ = 0.0f;
    float  last_  = 0.0f;
    std::array<float, 8192> ring_{};
    std::atomic<size_t> read_{0};
    std::atomic<size_t> write_{0};
};
