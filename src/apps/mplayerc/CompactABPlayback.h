#pragma once

// Saved A/B playback model. Times are milliseconds; repeat count is total passes.
// No graph/UI dependencies: the player adapter owns seeking and speed changes.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <limits>
#include <vector>
#include <string>
#include <utility>

namespace CompactAB {

using Time = std::int64_t;
// Retain the v2 disk convention for older MPC-NX installations.
// The same involution converts in either direction. Legacy zero meant infinite.
constexpr int swapPassCodes(int value) {
    return value == 0 ? -1 : value == -1 ? 0 : value;
}
constexpr int readPasses(int value, bool legacy) {
    return legacy && value == 0 ? 0 : swapPassCodes(value);
}
struct Segment {
    Time start = 0;
    Time end = 0;
    double rate = 1.0;
    int repeats = 1; // 0 infinite, -1 skips playback
    std::wstring name;
    int beforeSkip = 1;
    bool allowBounce = true;
    void adjustPasses(int delta) {
        if (!delta) {
            if (repeats == -1) repeats = beforeSkip;
            else { beforeSkip = repeats; repeats = -1; }
        } else if (repeats >= 0) {
            repeats = std::clamp(repeats + delta, 0, 100000);
        }
    }
    bool valid() const {
        return start >= 0 && end > start && std::isfinite(rate) && rate > 0 && repeats >= -1 && repeats <= 100000;
    }
};

struct SavedList {
    std::vector<Segment> segments;
    bool chronological = false;
    std::vector<std::size_t> order(bool continuous) const {
        std::vector<std::size_t> result;
        for (std::size_t i = 0; i < segments.size(); ++i)
            if (segments[i].valid() && segments[i].repeats != -1) result.push_back(i);
        if (continuous || chronological)
            std::stable_sort(result.begin(), result.end(), [&](auto a, auto b) {
                return segments[a].start < segments[b].start;
            });
        return result;
    }
};

struct Playlist {
    std::uint64_t id = 0;
    std::wstring name;
    SavedList list;
    bool autoplay = false;
};

struct Playlists {
    std::vector<Playlist> items;
    std::uint64_t selected = 0, nextId = 1, defaultId = 0;
    Playlist* current() {
        for (auto& p : items) if (p.id == selected) return &p;
        return nullptr;
    }
    const Playlist* current() const {
        for (const auto& p : items) if (p.id == selected) return &p;
        return nullptr;
    }
};

// Per-media Pan & Scan snapshot; independent of saved segment playlists.
struct VideoTransform {
    bool stored = false;
    bool enabled = false;
    double zoomX = 1.0, zoomY = 1.0, posX = 0.5, posY = 0.5;
    int rotation = 0;
    bool valid() const {
        return stored && std::isfinite(zoomX) && std::isfinite(zoomY) &&
            std::isfinite(posX) && std::isfinite(posY) &&
            zoomX >= 0.2 && zoomX <= 5.0 && zoomY >= 0.2 && zoomY <= 5.0 &&
            posX >= 0.0 && posX <= 1.0 && posY >= 0.0 && posY <= 1.0 &&
            rotation >= 0 && rotation < 360 && rotation % 90 == 0;
    }
};

enum class Boundary { none, repeat, advance };
struct PassState {
    int completed = 0;
    bool infiniteOverride = false;
    bool finishCurrent = false;

    void reset() { completed = 0; infiniteOverride = false; finishCurrent = false; }
    void toggleInfinite() {
        infiniteOverride = !infiniteOverride;
        completed = 0;
        finishCurrent = false;
    }
    void finish() { finishCurrent = true; }
    Boundary atEnd(const Segment& segment) {
        if (finishCurrent) { reset(); return Boundary::advance; }
        if (segment.repeats < 0) { reset(); return Boundary::advance; }
        if (infiniteOverride || segment.repeats == 0) return Boundary::repeat;
        if (completed < std::numeric_limits<int>::max()) ++completed;
        if (completed < segment.repeats) return Boundary::repeat;
        reset();
        return Boundary::advance;
    }
};

struct TemporaryMarkers {
    Time a = 0, b = 0;
    bool hasA = false, hasB = false;
    void setA(Time position) {
        if (position < 0) return;
        a = position; hasA = true;
        if (hasB && b <= a) clearB();
    }
    void setB(Time position) {
        if (position <= 0 || (hasA && position <= a)) return;
        b = position; hasB = true;
    }
    void clearA() { a = 0; hasA = false; }
    void clearB() { b = 0; hasB = false; }
    void clear() { clearA(); clearB(); }
    bool complete() const { return hasA && hasB && b > a; }
};

struct Playback {
    bool enabled = true;
    bool automatic = false;
    bool segmentsOnly = false;
    bool autoSession = false;
    std::vector<std::size_t> completedSegments;
    bool hiddenMarkers = false;
    bool hiddenA = false, hiddenB = false;
    TemporaryMarkers markers;
    SavedList saved;
    Playlists playlists;
    PassState pass;
    std::size_t active = std::numeric_limits<std::size_t>::max();
    std::size_t navigationIndex = std::numeric_limits<std::size_t>::max();

    bool hasActive() const { return active < saved.segments.size(); }
    void suspend() { enabled = false; }
    void resume() { enabled = true; }
    void resetMedia() { enabled = true; autoSession = false; completedSegments.clear(); hiddenMarkers = hiddenA = hiddenB = false; markers.clear(); saved = {}; playlists = {}; pass.reset(); active = navigationIndex = std::numeric_limits<std::size_t>::max(); }
    bool saveMarkers(double rate, int repeats) {
        if (!markers.complete()) return false;
        Segment segment{markers.a, markers.b, rate, repeats};
        if (!segment.valid()) return false;
        saved.segments.push_back(segment);
        return true;
    }
    bool activate(std::size_t index) {
        if (index >= saved.segments.size() || !saved.segments[index].valid() || saved.segments[index].repeats < 0) return false;
        active = navigationIndex = index; pass.reset(); return true;
    }
    Boundary boundary(Time position) {
        if (!enabled || !automatic || !hasActive() || position < saved.segments[active].end)
            return Boundary::none;
        return pass.atEnd(saved.segments[active]);
    }
};

} // namespace CompactAB
