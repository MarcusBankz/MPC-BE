// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <cstddef>
#include <deque>

// One presenter, one continuous segment. Times are absolute media PTS (100 ns).
template<class Surface>
class BounceCache {
	using Time = std::int64_t;
	struct Frame {
		Time pts;
		Surface pixels;
	};
	std::deque<Frame> frames;
	Time start = 0, end = 0, shown = -1;
	std::size_t capacity = 0;

public:
	void range(Time a, Time b) {
		if (a != start || b != end) {
			clear();
			start = a;
			end = b;
		}
	}

	void clear() {
		frames.clear();
		shown = -1;
		capacity = 0;
	}

	// Once replay starts, sample() removes only newer frames. The
	// oldest retained timestamp is the next window's exclusive end.
	Time leadBoundary(std::size_t bytes) const {
		if (!bytes || frames.empty() || frames.size() > 8 ||
				frames.size() > (64u * 1024 * 1024) / bytes) return -1;
		return frames.front().pts;
	}

	bool accepts(Time pts) const {
		return start < pts && pts < end && (frames.empty() || pts > frames.back().pts);
	}

	// Recycle the oldest allocation before acquiring another surface.
	Surface acquire() {
		if (frames.empty() || frames.size() < capacity) return {};
		auto pixels = frames.front().pixels;
		frames.pop_front();
		return pixels;
	}

	bool append(Time pts, const Surface& pixels, std::size_t bytes) {
		constexpr std::size_t budget = 256u * 1024 * 1024;
		if (!bytes || bytes > budget / 2 || !accepts(pts)) return false;
		const std::size_t slots = budget / bytes;
		if (capacity && capacity != slots) return false;
		capacity = slots;
		if (frames.size() >= capacity) return false;
		frames.push_back({pts, pixels});
		return true;
	}

	// Drop overdue frames on late ticks. Never paint the same PTS twice.
	bool sample(Time target, Surface& pixels, Time& pts) {
		if (frames.empty() || target < frames.front().pts || target >= end) return false;
		while (frames.back().pts > target) frames.pop_back();
		pts = frames.back().pts;
		if (shown != pts) {
			pixels = frames.back().pixels;
			shown = pts;
		}
		return true;
	}
};
