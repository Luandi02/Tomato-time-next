#pragma once

#include <cstdint>

// One Pomodoro cycle: Focus, then a short break, repeated until
// sessionsPerCycle focuses have finished, then a long break.
enum class Phase { Focus, ShortBreak, LongBreak };

enum class TransitionKind {
    None,
    FocusToShort,
    FocusToLong,
    BreakToFocus,
    SkippedFocus,
    SkippedBreak,
};

struct Transition {
    TransitionKind kind = TransitionKind::None;
    Phase finished = Phase::Focus;
};

struct PomodoroConfig {
    int focusSec = 25 * 60;
    int shortBreakSec = 5 * 60;
    int longBreakSec = 15 * 60;
    int sessionsPerCycle = 4;
};

// Callers supply timestamps in milliseconds. Wall-clock timestamps include time spent asleep.
class Pomodoro {
public:
    Pomodoro();

    void setConfig(const PomodoroConfig& config);
    const PomodoroConfig& config() const { return config_; }

    void start(std::uint64_t nowMs);
    Transition pause(std::uint64_t nowMs);
    void reset();
    Transition skip();
    Transition tick(std::uint64_t nowMs);
    Transition completeNow();

    void restorePaused(Phase phase, std::uint64_t remainMs, std::uint64_t phaseTotalMs,
                       int todayCount, int todayFocusSec, int doneInCycle);
    void restoreRunning(Phase phase, std::uint64_t endMs, std::uint64_t phaseTotalMs,
                        int todayCount, int todayFocusSec, int doneInCycle);

    bool running() const { return state_ == State::Running; }
    bool fresh() const { return state_ == State::Fresh; }
    Phase phase() const { return phase_; }
    std::uint64_t remainMs(std::uint64_t nowMs) const;
    std::uint64_t totalMs() const { return phaseTotalMs_; }
    int todayCount() const { return todayCount_; }
    int todayFocusSec() const { return todayFocusSec_; }
    int doneInCycle() const { return doneInCycle_; }

    void clearToday();

private:
    enum class State { Fresh, Running, Paused };
    std::uint64_t durationMs(Phase phase) const;
    Transition enter(Phase phase, TransitionKind kind = TransitionKind::None);

    PomodoroConfig config_{};
    Phase phase_ = Phase::Focus;
    State state_ = State::Fresh;
    std::uint64_t remainMs_ = 0;
    std::uint64_t endMs_ = 0;
    std::uint64_t phaseTotalMs_ = 0;
    int todayCount_ = 0;
    int todayFocusSec_ = 0;
    int doneInCycle_ = 0;
};
