#pragma once
#include <chrono>
#include <cwchar>
#include <string>

struct ReplayTime {
    long frame;
    long long elapsedMs;
    bool operator==(const ReplayTime&) const = default;
    constexpr long long idealMs() const { return (frame * 1000LL + 15) / 30; }
    constexpr long long driftMs() const { return elapsedMs - idealMs(); }
    static std::wstring format(long long ms) {
        wchar_t buf[48];
        swprintf_s(buf, L"%02lld:%02lld.%03lld", ms / 60000, ms / 1000 % 60, ms % 1000);
        return buf;
    }
    std::wstring drift() const {
        const auto d = driftMs();
        return (d < 0 ? L"-" : L"+") + format(d < 0 ? -d : d);
    }
};

struct ReplayClock {
    using Clock = std::chrono::steady_clock;
    Clock::time_point origin{};
    bool started = false, stopped = false;
    ReplayTime end{};
    void start(Clock::time_point now = Clock::now()) {
        origin = now;
        started = true;
        stopped = false;
    }
    ReplayTime sample(long frame, Clock::time_point now = Clock::now()) const {
        if (!started) return {};
        if (stopped) return end;
        return {frame, std::chrono::duration_cast<std::chrono::milliseconds>(now-origin).count()};
    }
    void stop(long frame, Clock::time_point now = Clock::now()) {
        end = sample(frame, now);
        stopped = true;
    }
};
