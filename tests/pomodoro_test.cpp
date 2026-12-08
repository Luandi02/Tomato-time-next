#include "../src/pomodoro.hpp"
#include "../src/clock.hpp"

#include <cstdio>
#include <cwchar>

namespace {

int g_failed = 0;

void Check(bool condition, const char* text, int line) {
    if (!condition) {
        std::fprintf(stderr, "FAIL %d: %s\n", line, text);
        ++g_failed;
    }
}

#define CHECK(cond) Check((cond), #cond, __LINE__)

void TestFreshStartUsesFocusDuration() {
    Pomodoro timer;
    CHECK(timer.phase() == Phase::Focus);
    CHECK(!timer.running());
    CHECK(timer.fresh());
    CHECK(timer.totalMs() == 25ULL * 60ULL * 1000ULL);
    CHECK(timer.remainMs(0) == timer.totalMs());
    CHECK(timer.todayCount() == 0);
    CHECK(timer.doneInCycle() == 0);
}

void TestTickCompletesOnlyAtTheEnd() {
    Pomodoro timer;
    timer.start(0);
    CHECK(timer.running());
    CHECK(timer.tick(timer.totalMs() - 1).kind == TransitionKind::None);
    CHECK(timer.running());
    const Transition done = timer.tick(timer.totalMs());
    CHECK(done.kind == TransitionKind::FocusToShort);
    CHECK(done.finished == Phase::Focus);
    CHECK(!timer.running());
    CHECK(timer.fresh());
    CHECK(timer.phase() == Phase::ShortBreak);
    CHECK(timer.todayCount() == 1);
    CHECK(timer.todayFocusSec() == 25 * 60);
    CHECK(timer.doneInCycle() == 1);
    CHECK(timer.totalMs() == 5ULL * 60ULL * 1000ULL);
}

void TestPauseKeepsTheRemainingTime() {
    Pomodoro timer;
    timer.start(1000);
    const Transition paused = timer.pause(1000 + 5000);
    CHECK(paused.kind == TransitionKind::None);
    CHECK(!timer.running());
    CHECK(timer.remainMs(0) == timer.totalMs() - 5000);

    timer.start(20000);
    CHECK(timer.remainMs(20000) == timer.totalMs() - 5000);
    CHECK(timer.tick(20000 + timer.remainMs(20000) - 1).kind == TransitionKind::None);
    CHECK(timer.tick(20000 + timer.totalMs() - 5000).kind == TransitionKind::FocusToShort);
}

void TestPauseAtTheDeadlineCompletes() {
    Pomodoro timer;
    timer.start(0);
    const Transition done = timer.pause(timer.totalMs());
    CHECK(done.kind == TransitionKind::FocusToShort);
    CHECK(timer.phase() == Phase::ShortBreak);
    CHECK(timer.todayCount() == 1);
}

void TestResetRestoresTheCurrentPhase() {
    Pomodoro timer;
    timer.start(0);
    timer.pause(10000);
    timer.reset();
    CHECK(timer.fresh());
    CHECK(!timer.running());
    CHECK(timer.phase() == Phase::Focus);
    CHECK(timer.remainMs(0) == timer.totalMs());
    CHECK(timer.todayCount() == 0);
}

void TestSkipDoesNotCreditAFocus() {
    Pomodoro timer;
    timer.start(0);
    const Transition skipped = timer.skip();
    CHECK(skipped.kind == TransitionKind::SkippedFocus);
    CHECK(timer.phase() == Phase::ShortBreak);
    CHECK(timer.todayCount() == 0);
    CHECK(timer.todayFocusSec() == 0);
    CHECK(timer.doneInCycle() == 0);
    CHECK(timer.fresh());

    const Transition back = timer.skip();
    CHECK(back.kind == TransitionKind::SkippedBreak);
    CHECK(timer.phase() == Phase::Focus);
    CHECK(timer.doneInCycle() == 0);
}

void TestFourthFocusOpensALongBreak() {
    Pomodoro timer;
    std::uint64_t now = 0;
    for (int i = 0; i < 3; ++i) {
        timer.start(now);
        now += timer.remainMs(now);
        CHECK(timer.tick(now).kind == TransitionKind::FocusToShort);
        timer.start(now);
        now += timer.remainMs(now);
        CHECK(timer.tick(now).kind == TransitionKind::BreakToFocus);
    }
    timer.start(now);
    now += timer.remainMs(now);
    const Transition done = timer.tick(now);
    CHECK(done.kind == TransitionKind::FocusToLong);
    CHECK(timer.phase() == Phase::LongBreak);
    CHECK(timer.todayCount() == 4);
    CHECK(timer.doneInCycle() == 0);
    CHECK(timer.totalMs() == 15ULL * 60ULL * 1000ULL);

    timer.start(now);
    now += timer.remainMs(now);
    CHECK(timer.tick(now).kind == TransitionKind::BreakToFocus);
    CHECK(timer.phase() == Phase::Focus);
    CHECK(timer.doneInCycle() == 0);
}

void TestCycleOfOneUsesOnlyLongBreaks() {
    Pomodoro timer;
    PomodoroConfig config = timer.config();
    config.sessionsPerCycle = 1;
    timer.setConfig(config);
    timer.start(0);
    CHECK(timer.tick(timer.totalMs()).kind == TransitionKind::FocusToLong);
    CHECK(timer.phase() == Phase::LongBreak);
}

void TestConfigChangeWaitsForTheNextPhase() {
    Pomodoro timer;
    timer.start(0);
    const auto remain = timer.remainMs(10000);
    const auto total = timer.totalMs();
    PomodoroConfig config = timer.config();
    config.focusSec = 10 * 60;
    config.shortBreakSec = 2 * 60;
    timer.setConfig(config);

    CHECK(timer.remainMs(10000) == remain);
    CHECK(timer.totalMs() == total);

    CHECK(timer.tick(total).kind == TransitionKind::FocusToShort);
    CHECK(timer.totalMs() == 2ULL * 60ULL * 1000ULL);
    CHECK(timer.completeNow().kind == TransitionKind::BreakToFocus);
    CHECK(timer.phase() == Phase::Focus);
    CHECK(timer.totalMs() == 10ULL * 60ULL * 1000ULL);
}

void TestFreshConfigAppliesImmediately() {
    Pomodoro timer;
    PomodoroConfig config = timer.config();
    config.focusSec = 10 * 60;
    timer.setConfig(config);
    CHECK(timer.fresh());
    CHECK(timer.totalMs() == 10ULL * 60ULL * 1000ULL);
    CHECK(timer.remainMs(0) == timer.totalMs());
}

void TestConfigIsClamped() {
    Pomodoro timer;
    PomodoroConfig config;
    config.focusSec = 1;
    config.shortBreakSec = 999999;
    config.longBreakSec = 0;
    config.sessionsPerCycle = 99;
    timer.setConfig(config);
    CHECK(timer.config().focusSec == 60);
    CHECK(timer.config().shortBreakSec == 60 * 60);
    CHECK(timer.config().longBreakSec == 60);
    CHECK(timer.config().sessionsPerCycle == 10);
}

void TestRestoreRunningAndPaused() {
    Pomodoro timer;
    timer.restoreRunning(Phase::Focus, 50000, 25000, 2, 50 * 60, 1);
    CHECK(timer.running());
    CHECK(timer.phase() == Phase::Focus);
    CHECK(timer.remainMs(20000) == 30000);
    CHECK(timer.todayCount() == 2);
    CHECK(timer.doneInCycle() == 1);
    CHECK(timer.tick(50000).kind == TransitionKind::FocusToShort);
    CHECK(timer.todayCount() == 3);

    Pomodoro paused;
    paused.restorePaused(Phase::ShortBreak, 4000, 5000, 1, 25 * 60, 1);
    CHECK(!paused.running());
    CHECK(!paused.fresh());
    CHECK(paused.remainMs(0) == 4000);
    CHECK(paused.totalMs() == 5000);
}

void TestWindowAndTrayUseTheSameDeadline() {
    Clock clock;
    clock.minutes = 1;
    CHECK(clock.NextWakeMs(0, true) == 0);
    clock.Start(400);
    CHECK(clock.NextWakeMs(clock.ElapsedMs(550), true) == 850);
    CHECK(clock.NextWakeMs(clock.ElapsedMs(550), false) == 59850);
    clock.Pause(1650);
    CHECK(clock.NextWakeMs(clock.ElapsedMs(9000), false) == 0);
    CHECK(clock.Seconds(clock.ElapsedMs(9000)) == 59);
    clock.Start(20000);
    CHECK(clock.NextWakeMs(clock.ElapsedMs(20000), true) == 750);
    CHECK(clock.NextWakeMs(clock.ElapsedMs(20000), false) == 58750);
    CHECK(!clock.FinishIfDue(78749));
    CHECK(clock.FinishIfDue(78750));
    CHECK(!clock.FinishIfDue(90000));
    CHECK(clock.NextWakeMs(clock.ElapsedMs(90000), true) == 0);
    CHECK(clock.Seconds(clock.ElapsedMs(90000)) == 0);
    clock.countUp = true;
    CHECK(clock.Seconds(clock.ElapsedMs(90000)) == 60);
    clock.Start(100000);
    clock.Pause(1000000);
    CHECK(clock.mode == Mode::Done);
    clock.Reset();
    CHECK(clock.mode == Mode::Ready && clock.Seconds(clock.ElapsedMs(1000001)) == 0);
}

void TestClockText() {
    wchar_t text[7];
    CHECK(FormatTime(text, 0) == 5 && std::wcscmp(text, L"00:00") == 0);
    CHECK(FormatTime(text, 5999) == 5 && std::wcscmp(text, L"99:59") == 0);
    CHECK(FormatTime(text, 6000) == 6 && std::wcscmp(text, L"100:00") == 0);
    CHECK(FormatTime(text, 180 * 60) == 6 && std::wcscmp(text, L"180:00") == 0);
}

}  // namespace

int main() {
    TestFreshStartUsesFocusDuration();
    TestTickCompletesOnlyAtTheEnd();
    TestPauseKeepsTheRemainingTime();
    TestPauseAtTheDeadlineCompletes();
    TestResetRestoresTheCurrentPhase();
    TestSkipDoesNotCreditAFocus();
    TestFourthFocusOpensALongBreak();
    TestCycleOfOneUsesOnlyLongBreaks();
    TestConfigChangeWaitsForTheNextPhase();
    TestFreshConfigAppliesImmediately();
    TestConfigIsClamped();
    TestRestoreRunningAndPaused();
    TestWindowAndTrayUseTheSameDeadline();
    TestClockText();

    if (g_failed != 0) {
        std::fprintf(stderr, "%d check(s) failed\n", g_failed);
        return 1;
    }
    std::printf("pomodoro tests passed\n");
    return 0;
}
