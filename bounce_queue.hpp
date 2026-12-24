#pragma once
#include <algorithm>
#include <cstdint>
#include <limits>
#include <optional>
#include <stdexcept>
#include <utility>
#include <vector>

// Standalone scheduling model. All times are 100 ns units.
// Surface must own an independent reusable texture lease, not a borrowed
// decoder surface. Single-threaded; serialize access in the eventual adapter.
namespace mpcnx {
using Tick = std::int64_t;
enum class Direction { Forward, Reverse };
enum class Result { Accepted, OutOfRange, Stale, Full, Duplicate, Invalid };
template<class Surface> struct Frame {
    Tick pts, duration;
    std::uint64_t generation;
    std::size_t bytes;
    Surface surface;
};
template<class Surface> struct Scheduled {
    Frame<Surface> frame;
    Tick start, stop;
};
template<class Surface> class Queue {
    std::vector<Frame<Surface>> frames_;
    std::size_t bytes_ = 0, cap_, count_;
    std::uint64_t generation_ = 0;
    Tick a_ = 0, b_ = 0, next_ = 0;
    std::optional<Tick> last_;
    Direction direction_ = Direction::Forward;
public:
    Queue(std::size_t cap, std::size_t count) : cap_(cap), count_(count) {
        if (!cap || !count) throw std::invalid_argument("zero capacity");
    }
    // A generation is invalidated on seek, stop, media/format/device change.
    void reset(std::uint64_t generation, Tick a, Tick b, Tick clock) {
        if (a < 0 || b <= a || clock < 0) throw std::invalid_argument("range/clock");
        frames_.clear(); bytes_ = 0; generation_ = generation;
        a_ = a; b_ = b; next_ = clock; last_.reset(); direction_ = Direction::Forward;
    }
    // Caller supplies a COMPLETE dependency window, then seals it externally.
    // This model does not infer whether the next window has been fully decoded.
    Result push(Frame<Surface> f) {
        if (f.generation != generation_) return Result::Stale;
        if (f.duration <= 0 || !f.bytes) return Result::Invalid;
        if (f.pts < a_ || f.pts > b_) return Result::OutOfRange;
        if (last_ && ((direction_ == Direction::Reverse && f.pts >= *last_) ||
                     (direction_ == Direction::Forward && f.pts <= *last_))) return Result::OutOfRange;
        if (std::any_of(frames_.begin(), frames_.end(), [&](const auto& x){return x.pts == f.pts;})) return Result::Duplicate;
        if (frames_.size() >= count_ || f.bytes > cap_ - bytes_) return Result::Full;
        auto size = f.bytes;
        frames_.push_back(std::move(f)); bytes_ += size; return Result::Accepted;
    }
    // No endpoint duplication; caller supplies actual last presented media PTS.
    // Discard prepared data from the wrong leg rather than reuse stale frames.
    void turn(Direction d, Tick lastPresented) {
        frames_.clear(); bytes_ = 0; direction_ = d; last_ = lastPresented;
    }
    std::optional<Scheduled<Surface>> pop() {
        if (frames_.empty()) return std::nullopt;
        auto cmp = [](const auto& a,const auto& b){ return a.pts < b.pts; };
        auto it = direction_ == Direction::Forward ? std::min_element(frames_.begin(), frames_.end(), cmp)
                                                    : std::max_element(frames_.begin(), frames_.end(), cmp);
        if (it->duration > std::numeric_limits<Tick>::max() - next_) throw std::overflow_error("clock");
        Tick stop = next_ + it->duration;
        Scheduled<Surface> s{std::move(*it),next_,stop};
        bytes_ -= s.frame.bytes; frames_.erase(it); last_ = s.frame.pts; next_ = stop;
        return s;
    }
    std::size_t queued_bytes() const { return bytes_; }
    std::size_t size() const { return frames_.size(); }
};
}
