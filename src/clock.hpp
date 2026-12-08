#pragma once

#include <algorithm>
#include <cstdint>

enum class Mode { Ready, Running, Paused, Done };

// Supply monotonic milliseconds including sleep. The clock never counts timer messages.
struct Clock {
    Mode mode = Mode::Ready;
    int minutes = 25;
    bool countUp = false;
    std::uint64_t elapsedMs = 0;
    std::uint64_t segmentStartMs = 0;

    bool Active() const { return mode == Mode::Running || mode == Mode::Paused; }
    std::uint64_t LimitMs() const { return minutes * 60000ULL; }

    std::uint64_t ElapsedMs(std::uint64_t now) const {
        if (mode != Mode::Running || now <= segmentStartMs) {
            return elapsedMs;
        }
        return elapsedMs + std::min(LimitMs() - elapsedMs, now - segmentStartMs);
    }

    int Seconds(std::uint64_t elapsed) const {
        const int seconds = static_cast<int>(elapsed / 1000);
        return countUp ? seconds : minutes * 60 - seconds;
    }

    bool FinishIfDue(std::uint64_t now) {
        if (mode != Mode::Running || ElapsedMs(now) < LimitMs()) {
            return false;
        }
        elapsedMs = LimitMs();
        mode = Mode::Done;
        return true;
    }

    void Start(std::uint64_t now) {
        if (mode != Mode::Running) {
            if (mode != Mode::Paused) {
                elapsedMs = 0;
            }
            segmentStartMs = now;
            mode = Mode::Running;
        }
    }

    void Pause(std::uint64_t now) {
        if (mode == Mode::Running && !FinishIfDue(now)) {
            elapsedMs = ElapsedMs(now);
            mode = Mode::Paused;
        }
    }

    void Reset() {
        elapsedMs = 0;
        mode = Mode::Ready;
    }

    unsigned NextWakeMs(std::uint64_t elapsed, bool showingDigits) const {
        if (mode != Mode::Running || elapsed >= LimitMs()) return 0;
        const auto remaining = LimitMs() - elapsed;
        return static_cast<unsigned>(showingDigits ? std::min<std::uint64_t>(remaining, 1000 - elapsed % 1000) : remaining);
    }
};

// All clock values are bounded to 0..180 minutes. The longest time is "180:00".
inline wchar_t* WriteMinutes(wchar_t* out, int minutes, bool pad = false) {
    if (minutes >= 100) *out++ = wchar_t(L'0' + minutes / 100);
    if (pad || minutes >= 10) *out++ = wchar_t(L'0' + minutes / 10 % 10);
    *out++ = wchar_t(L'0' + minutes % 10);
    return out;
}

inline int FormatTime(wchar_t (&text)[7], int seconds) {
    wchar_t* out = WriteMinutes(text, seconds / 60, true);
    *out++ = L':';
    out = WriteMinutes(out, seconds % 60, true);
    *out = L'\0';
    return static_cast<int>(out - text);
}
