#pragma once
#include <windows.h>
#include <cstdio>
#include <cstring>

namespace mpcnx {
// One snapshot per player. The internal decoder and host run the control
// calls on the same thread. The worker publishes data only via its mailbox.
struct BounceMetrics {
    char source[160]{};
    ULONGLONG slots = 0, queued = 0, windows = 0, stalls = 0;
    ULONGLONG refillMs = 0, maxRefillMs = 0, maxWaitMs = 0;
    ULONGLONG ackMs = 0, maxAckMs = 0, acknowledgements = 0;
    ULONGLONG repeatedGroups = 0, retries = 0;
    const char* reason = nullptr;
    bool waiting = false, cacheMiss = false, cacheLead = false, usedSnapshot = false;
};

class BounceScope {
    static inline thread_local BounceMetrics* current_ = nullptr;
    BounceMetrics* previous_;
public:
    explicit BounceScope(BounceMetrics& metrics) noexcept : previous_(current_) { current_ = &metrics; }
    ~BounceScope() { current_ = previous_; }
    BounceScope(const BounceScope&) = delete;
    BounceScope& operator=(const BounceScope&) = delete;
    static BounceMetrics* Current() noexcept { return current_; }
};

// Enable before launching the player. No filenames or persistent log files.
inline bool BounceTraceEnabled() noexcept
{
    static const bool enabled = [] {
        wchar_t value[2]{};
        return GetEnvironmentVariableW(L"MPCNX_BOUNCE_TRACE", value, 2) == 1 && value[0] == L'1';
    }();
    return enabled;
}

template<class... Args>
inline void BounceTrace(const char* format, Args... args) noexcept
{
    if (!BounceTraceEnabled()) return;
    char line[512]{};
    const int size = std::snprintf(line, sizeof(line), format, args...);
    if (size > 0 && static_cast<size_t>(size) < sizeof(line)) OutputDebugStringA(line);
}

inline HRESULT BounceError(ULONGLONG generation, const char* stage, HRESULT hr) noexcept
{
    if (auto* metrics = BounceScope::Current()) {
        if (!metrics->reason) metrics->reason = stage;
    }
    BounceTrace("[Bounce] generation=%llu stage=%s hr=0x%08lX\n",
        generation, stage, static_cast<unsigned long>(hr));
    return hr;
}

// One bounded histogram per reverse leg. Timestamp acknowledgements on the
// player thread. Neither an acknowledgement nor a redraw proves scan-out.
struct BounceTiming {
    ULONGLONG count = 0, previous = 0, maxGap = 0;
    ULONGLONG gaps[251]{}; // final bin includes all gaps >= 250 ms

    void Record(ULONGLONG now) noexcept
    {
        if (count++) {
            const auto gap = now - previous;
            if (gap > maxGap) maxGap = gap;
            ++gaps[gap < 250 ? gap : 250];
        }
        previous = now;
    }

    unsigned Percentile(unsigned percent) const noexcept
    {
        if (count < 2) return 0;
        auto rank = ((count - 1) * percent + 99) / 100;
        for (unsigned ms = 0; ms < 250; ++ms) {
            if (rank <= gaps[ms]) return ms;
            rank -= gaps[ms];
        }
        return 250;
    }
};
}
