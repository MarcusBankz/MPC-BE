#pragma once
#include <memory>
#include <vector>
#include <cstdint>
#include <atomic>

namespace mpcnx {
struct BouncePacket {
    std::int64_t pts = 0, dts = 0, duration = 0;
    bool key = false;
    std::vector<unsigned char> bytes;
};
struct BouncePacketGroup {
    std::vector<BouncePacket> packets;
};
enum class PacketReadResult { Complete, Unsupported, Cancelled, BudgetExceeded, ReadError };

// Worker-owned local file reader. Never shares the active splitter or its cursor.
// Track ID and AVCC length size must be supplied by the negotiated stream.
class BounceMp4Reader final {
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    BounceMp4Reader(const wchar_t* path, unsigned trackId, unsigned nalLengthSize);
    ~BounceMp4Reader();
    BounceMp4Reader(const BounceMp4Reader&) = delete;
    BounceMp4Reader& operator=(const BounceMp4Reader&) = delete;
    bool Ready() const noexcept;
    // Locate an entire closed group containing media time (100 ns).
    PacketReadResult ReadGroup(std::int64_t mediaTime, std::size_t maxFrames,
        std::size_t maxBytes, const std::atomic_bool& cancel, BouncePacketGroup& out);
};
}
