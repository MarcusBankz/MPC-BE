#pragma once
#include <windows.h>
#include <cstdio>

namespace mpcnx {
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
