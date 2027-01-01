#pragma once
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace drunk {

class Sound {
public:
    Sound() : line_(static_cast<size_t>(kLine) * kEars, 0.0f), echo_(static_cast<size_t>(kEcho) * kEars, 0.0f) {}

    void process(float* samples, uint32_t frames, uint32_t channels, uint32_t rate, double level)
    {
        if (!samples || channels < 1 || channels > kEars || rate < 8000 || rate > 192000) return;
        level = std::clamp(level, 0.0, 1.0);
        if (!on_ && level <= 0.0) return;
        if (!on_ || channels != channels_ || rate != rate_) {
            std::fill(line_.begin(), line_.end(), 0.0f);
            std::fill(echo_.begin(), echo_.end(), 0.0f);
            for (Ear& e : ears_) e = Ear{};
            level_ = 0.0;
            channels_ = channels;
            rate_ = rate;
            on_ = true;
        }
        const double step = 1.0 - std::exp(-1.0 / (kFollow * rate));
        const double turn = kTurn / rate, swell = kSwell / rate;
        const double most = std::min(kBend * rate, kLine / 2.0 - 4.0);
        const size_t late = std::min(static_cast<size_t>(kLate * rate), kEcho - 1);
        double soft = 0.0;
        for (uint32_t i = 0; i < frames; ++i) {
            level_ += (level - level_) * step;
            if (i % kEvery == 0) soft = 1.0 - std::exp(-2.0 * kPi * std::min(kOpen * std::pow(kShut / kOpen, level_), rate * 0.45) / rate);
            turn_ += turn;
            swell_ += swell;
            double back = level_ * most * (1.0 + std::sin(turn_));
            size_t whole = static_cast<size_t>(back);
            float part = static_cast<float>(back - static_cast<double>(whole));
            float loud = static_cast<float>(1.0 - kQuiet * level_ * (0.5 + 0.5 * std::sin(swell_)));
            float blend = static_cast<float>(std::min(1.0, level_ * 8.0));
            size_t first = ((at_ - whole) & (kLine - 1)) * kEars, second = ((at_ - whole - 1) & (kLine - 1)) * kEars;
            size_t now = (echo_at_ & (kEcho - 1)) * kEars, then = ((echo_at_ - late) & (kEcho - 1)) * kEars;
            float wet = static_cast<float>(kWet * level_), dry = static_cast<float>(1.0 - kDry * level_);
            for (uint32_t c = 0; c < channels; ++c) {
                float in = samples[i * channels + c];
                if (!std::isfinite(in)) in = 0.0f;
                line_[at_ * kEars + c] = in;
                float heard = line_[first + c] + (line_[second + c] - line_[first + c]) * part;
                Ear& e = ears_[c];
                e.a += static_cast<float>(soft) * (heard - e.a) + 1.0e-20f;
                e.b += static_cast<float>(soft) * (e.a - e.b);
                float dull = (heard + (e.b - heard) * blend) * loud, back_again = echo_[then + c];
                echo_[now + c] = dull + back_again * kAgain;
                samples[i * channels + c] = limit(dull * dry + back_again * wet);
            }
            at_ = (at_ + 1) & (kLine - 1);
            echo_at_ = (echo_at_ + 1) & (kEcho - 1);
        }
        turn_ = std::fmod(turn_, 2.0 * kPi);
        swell_ = std::fmod(swell_, 2.0 * kPi);
        if (level <= 0.0 && level_ < 0.0005) on_ = false;
    }

private:
    static float limit(float v)
    {
        float size = std::fabs(v);
        if (size <= 0.8f) return v;
        return std::copysign(0.8f + 0.2f * std::tanh((size - 0.8f) / 0.2f), v);
    }

    struct Ear {
        float a = 0.0f, b = 0.0f;
    };

    static constexpr uint32_t kEars = 8, kEvery = 32;
    static constexpr size_t kLine = 8192, kEcho = 65536;
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kFollow = 0.25, kBend = 0.020, kTurn = 2.0 * kPi * 0.31, kSwell = 2.0 * kPi * 0.17;
    static constexpr double kOpen = 20000.0, kShut = 1300.0, kQuiet = 0.3;
    static constexpr double kLate = 0.33, kWet = 0.75, kDry = 0.2;
    static constexpr float kAgain = 0.55f;

    std::vector<float> line_, echo_;
    Ear ears_[kEars];
    size_t at_ = 0, echo_at_ = 0;
    uint32_t channels_ = 0, rate_ = 0;
    double level_ = 0.0, turn_ = 0.0, swell_ = 0.0;
    bool on_ = false;
};

enum Slip { kNone, kLeft, kRight, kLoose, kBack };

class Hands {
public:
    bool step(double level, uint64_t now, bool on_foot)
    {
        Slip was = slip_;
        idle_ = on_foot && level >= kSways;
        if (level < kLeast) {
            slip_ = kNone;
            next_ = 0;
            return was != slip_;
        }
        if (slip_ != kNone && now >= until_) slip_ = kNone;
        if (next_ == 0) next_ = now + gap(level, now);
        if (slip_ == kNone && now >= next_) {
            double pick = chance(now);
            slip_ = pick < 0.36 ? kLeft : pick < 0.72 ? kRight : pick < 0.86 || !on_foot ? kLoose : kBack;
            until_ = now + 200 + static_cast<uint64_t>((0.3 + 0.7 * chance(now)) * (200.0 + (on_foot ? 1000.0 : 400.0) * level));
            next_ = until_ + gap(level, now);
        }
        return was != slip_;
    }

    uint64_t keys(uint64_t held) const
    {
        if (slip_ == kNone) return held;
        if ((held & kMoves) == 0) return !idle_ || slip_ == kLoose ? held : held | (slip_ == kLeft ? kLeftKey : slip_ == kRight ? kRightKey : kBackKey);
        if (slip_ == kBack) return (held & ~kMoves) | kBackKey;
        if (slip_ == kLeft) return (held & ~kRightKey) | kLeftKey;
        if (slip_ == kRight) return (held & ~kLeftKey) | kRightKey;
        return held & ~kMoves;
    }

    void stick(float& x, float& y) const
    {
        if (slip_ == kNone || !(std::fabs(x) + std::fabs(y) > 0.1f)) return;
        if (slip_ == kLoose) x = y = 0.0f;
        else if (slip_ == kBack) x = 0.0f, y = -0.8f;
        else x = slip_ == kLeft ? -1.0f : 1.0f;
    }

    Slip slip() const { return slip_; }
    void set(Slip slip) { slip_ = slip; }

    static constexpr uint64_t kLeftKey = 1, kRightKey = 2, kBackKey = 8, kMoves = 15;
    static constexpr double kLeast = 0.03, kSways = 0.5;

private:
    double chance(uint64_t now)
    {
        seed_ += 0x9E3779B97F4A7C15ull ^ now;
        uint64_t v = seed_;
        v = (v ^ (v >> 30)) * 0xBF58476D1CE4E5B9ull;
        v = (v ^ (v >> 27)) * 0x94D049BB133111EBull;
        return static_cast<double>((v ^ (v >> 31)) >> 40) / 16777216.0;
    }

    uint64_t gap(double level, uint64_t now) { return static_cast<uint64_t>((1.0 - 0.8 * level) * (900.0 + 2600.0 * chance(now))); }

    Slip slip_ = kNone;
    bool idle_ = false;
    uint64_t until_ = 0, next_ = 0, seed_ = 88172645463325252ull;
};

struct Turn {
    double yaw, pitch;
};

class Drift {
public:
    Turn step(double dt)
    {
        left_ -= dt;
        if (left_ <= 0.0) {
            want_ = (chance() < 0.5 ? -1.0 : 1.0) * (0.15 + 0.2 * chance());
            left_ = 4.0 + 6.0 * chance();
        }
        rate_ += (want_ - rate_) * (1.0 - std::exp(-dt * 1.5));
        double was = nod(seconds_);
        seconds_ += dt;
        return {rate_ * dt, nod(seconds_) - was};
    }

private:
    static double nod(double seconds) { return 0.085 * std::sin(seconds * 0.83) + 0.03 * std::sin(seconds * 2.1); }

    double chance()
    {
        seed_ = seed_ * 6364136223846793005ull + 1442695040888963407ull;
        return static_cast<double>(seed_ >> 40) / 16777216.0;
    }

    double left_ = 0.0, want_ = 0.0, rate_ = 0.0, seconds_ = 0.0;
    uint64_t seed_ = 9363128841ull;
};

}
