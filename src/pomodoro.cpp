#include "pomodoro.hpp"

#include <algorithm>

Pomodoro::Pomodoro() {
    enter(Phase::Focus);
}

std::uint64_t Pomodoro::durationMs(Phase phase) const {
    switch (phase) {
    case Phase::ShortBreak:
        return config_.shortBreakSec * 1000ULL;
    case Phase::LongBreak:
        return config_.longBreakSec * 1000ULL;
    default:
        return config_.focusSec * 1000ULL;
    }
}

Transition Pomodoro::enter(Phase phase, TransitionKind kind) {
    const Transition transition{kind, phase_};
    phase_ = phase;
    phaseTotalMs_ = durationMs(phase);
    reset();
    return transition;
}

void Pomodoro::setConfig(const PomodoroConfig& config) {
    config_.focusSec = std::clamp(config.focusSec, 60, 180 * 60);
    config_.shortBreakSec = std::clamp(config.shortBreakSec, 60, 60 * 60);
    config_.longBreakSec = std::clamp(config.longBreakSec, 60, 120 * 60);
    config_.sessionsPerCycle = std::clamp(config.sessionsPerCycle, 1, 10);
    doneInCycle_ = std::clamp(doneInCycle_, 0, config_.sessionsPerCycle - 1);
    if (fresh()) {
        enter(phase_);
    }
}

void Pomodoro::start(std::uint64_t nowMs) {
    if (!running()) {
        endMs_ = nowMs + remainMs_;
        state_ = State::Running;
    }
}

Transition Pomodoro::pause(std::uint64_t nowMs) {
    if (running()) {
        remainMs_ = remainMs(nowMs);
        if (remainMs_ == 0) {
            return completeNow();
        }
        state_ = State::Paused;
    }
    return {};
}

void Pomodoro::reset() {
    state_ = State::Fresh;
    remainMs_ = phaseTotalMs_;
}

Transition Pomodoro::skip() {
    if (phase_ == Phase::Focus) {
        return enter(Phase::ShortBreak, TransitionKind::SkippedFocus);
    }
    return enter(Phase::Focus, TransitionKind::SkippedBreak);
}

Transition Pomodoro::tick(std::uint64_t nowMs) {
    return running() && nowMs >= endMs_ ? completeNow() : Transition{};
}

Transition Pomodoro::completeNow() {
    if (phase_ != Phase::Focus) {
        return enter(Phase::Focus, TransitionKind::BreakToFocus);
    }
    ++todayCount_;
    todayFocusSec_ += static_cast<int>(phaseTotalMs_ / 1000);
    if (++doneInCycle_ < config_.sessionsPerCycle) {
        return enter(Phase::ShortBreak, TransitionKind::FocusToShort);
    }
    doneInCycle_ = 0;
    return enter(Phase::LongBreak, TransitionKind::FocusToLong);
}

std::uint64_t Pomodoro::remainMs(std::uint64_t nowMs) const {
    if (!running()) {
        return remainMs_;
    }
    return nowMs < endMs_ ? endMs_ - nowMs : 0;
}

void Pomodoro::restorePaused(Phase phase, std::uint64_t remainMs, std::uint64_t phaseTotalMs,
                             int todayCount, int todayFocusSec, int doneInCycle) {
    phase_ = phase;
    todayCount_ = std::max(0, todayCount);
    todayFocusSec_ = std::max(0, todayFocusSec);
    doneInCycle_ = std::clamp(doneInCycle, 0, config_.sessionsPerCycle - 1);
    phaseTotalMs_ = phaseTotalMs ? phaseTotalMs : durationMs(phase);
    remainMs_ = remainMs ? std::min(remainMs, phaseTotalMs_) : phaseTotalMs_;
    state_ = remainMs_ == phaseTotalMs_ ? State::Fresh : State::Paused;
}

void Pomodoro::restoreRunning(Phase phase, std::uint64_t endMs, std::uint64_t phaseTotalMs,
                              int todayCount, int todayFocusSec, int doneInCycle) {
    restorePaused(phase, 0, phaseTotalMs, todayCount, todayFocusSec, doneInCycle);
    state_ = State::Running;
    endMs_ = endMs;
}

void Pomodoro::clearToday() {
    todayCount_ = 0;
    todayFocusSec_ = 0;
}
