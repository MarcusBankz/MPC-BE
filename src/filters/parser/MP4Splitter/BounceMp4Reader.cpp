#include "stdafx.h"
#include "BounceMp4Reader.h"
#include <ExtLib/Bento4/Core/Ap4.h>
#include <ExtLib/Bento4/Core/Ap4File.h>
#include <ExtLib/Bento4/Core/Ap4TrakAtom.h>
#include <ExtLib/Bento4/Core/Ap4SampleEntry.h>
#include <limits>
#include <set>

namespace mpcnx {
namespace {
class LocalStream final : public AP4_ByteStream {
    HANDLE file_ = INVALID_HANDLE_VALUE;
    AP4_Size size_ = 0;
    unsigned refs_ = 1;
public:
    explicit LocalStream(const wchar_t* path) {
        if (!path || !*path) return;
        file_ = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
            OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        LARGE_INTEGER size{};
        if (file_ != INVALID_HANDLE_VALUE &&
            (GetFileType(file_) != FILE_TYPE_DISK || !GetFileSizeEx(file_, &size) || size.QuadPart <= 0)) {
            CloseHandle(file_); file_ = INVALID_HANDLE_VALUE;
        }
        if (file_ != INVALID_HANDLE_VALUE) size_ = size.QuadPart;
    }
    ~LocalStream() { if (file_ != INVALID_HANDLE_VALUE) CloseHandle(file_); }
    bool Valid() const { return file_ != INVALID_HANDLE_VALUE; }
    void AddReference() override { ++refs_; }
    void Release() override { if (!--refs_) delete this; }
    AP4_Result Read(void* buf, AP4_Size count, AP4_Size* read = nullptr) override {
        if (read) *read = 0;
        if (!Valid() || count > MAXDWORD) return AP4_ERROR_INVALID_PARAMETERS;
        DWORD n = 0;
        if (!ReadFile(file_, buf, static_cast<DWORD>(count), &n, nullptr)) return AP4_ERROR_READ_FAILED;
        if (read) *read = n;
        return n == count ? AP4_SUCCESS : AP4_ERROR_EOS;
    }
    AP4_Result Write(const void*, AP4_Size, AP4_Size* n = nullptr) override {
        if (n) *n = 0;
        return AP4_ERROR_PERMISSION_DENIED;
    }
    AP4_Result Seek(AP4_Offset pos) override {
        if (!Valid() || pos > size_) return AP4_ERROR_OUT_OF_RANGE;
        LARGE_INTEGER p{}; p.QuadPart = static_cast<LONGLONG>(pos);
        return SetFilePointerEx(file_, p, nullptr, FILE_BEGIN) ? AP4_SUCCESS : AP4_ERROR_READ_FAILED;
    }
    AP4_Result Tell(AP4_Offset& pos) override {
        LARGE_INTEGER zero{}, p{};
        if (!Valid() || !SetFilePointerEx(file_, zero, &p, FILE_CURRENT)) return AP4_ERROR_READ_FAILED;
        pos = p.QuadPart; return AP4_SUCCESS;
    }
    AP4_Result GetSize(AP4_Size& size) override { size = size_; return Valid() ? AP4_SUCCESS : AP4_FAILURE; }
};
struct ReleaseStream { void operator()(LocalStream* s) const { if (s) s->Release(); } };
bool ToTicks(std::uint64_t v, unsigned scale, std::int64_t& out) {
    constexpr std::uint64_t units = 10000000;
    if (!scale || v > (std::numeric_limits<std::uint64_t>::max)() / units) return false;
    const auto n = v * units;
    const auto q = n / scale + ((n % scale) * 2 >= scale);
    if (q > static_cast<std::uint64_t>((std::numeric_limits<std::int64_t>::max)())) return false;
    out = static_cast<std::int64_t>(q); return true;
}
// Strict AVCC framing; the first VCL NAL of a sync sample must be IDR.
// Reject mixed IDR/non-IDR VCL in one access unit and unsupported partitioned slices.
bool VerifyAccessUnit(const std::vector<unsigned char>& b, unsigned width, bool sync) {
    std::size_t p = 0; bool idr = false, ordinary = false;
    while (p < b.size()) {
        if (b.size() - p < width) return false;
        std::uint32_t n = 0;
        for (unsigned i = 0; i < width; ++i) n = (n << 8) | b[p++];
        if (!n || n > b.size() - p || (b[p] & 0x80)) return false;
        const auto type = b[p] & 31;
        if (type == 5) idr = true;
        else if (type == 1) ordinary = true;
        else if (type != 6 && type != 7 && type != 8 && type != 9 && type != 12) return false;
        p += n;
    }
    return sync ? idr && !ordinary : ordinary && !idr;
}
}

struct BounceMp4Reader::Impl {
    std::unique_ptr<LocalStream, ReleaseStream> stream;
    std::unique_ptr<AP4_File> file;
    AP4_Track* track = nullptr;
    unsigned nalLength = 0;
    unsigned scale = 0;
};
BounceMp4Reader::BounceMp4Reader(const wchar_t* path, unsigned trackId, unsigned nalLengthSize)
    : impl_(std::make_unique<Impl>()) {
    if (!trackId || (nalLengthSize != 1 && nalLengthSize != 2 && nalLengthSize != 4)) return;
    impl_->stream.reset(new LocalStream(path));
    if (!impl_->stream->Valid()) return;
    impl_->file = std::make_unique<AP4_File>(*impl_->stream, false);
    auto* movie = impl_->file->GetMovie();
    if (!movie || movie->HasFragments() || movie->HasFragmentsIndex()) return;
    auto* track = movie->GetTrack(static_cast<AP4_UI32>(trackId));
    if (!track || track->GetType() != AP4_Track::TYPE_VIDEO || !track->GetSampleCount()) return;
    auto* trak = track->GetTrakAtom();
    if (!trak || trak->GetChild(AP4_ATOM_TYPE_EDTS)) return; // timeline mapping not implemented
    auto* desc = track->GetSampleDescription(0);
    if (!desc || desc->GetType() != AP4_SampleDescription::TYPE_UNKNOWN) return;
    auto* entry = static_cast<AP4_UnknownSampleDescription*>(desc)->GetSampleEntry();
    if (!entry || entry->GetType() != AP4_ATOM_TYPE('a','v','c','1') ||
        entry->GetDataReferenceIndex() != 1 || !entry->GetChild(AP4_ATOM_TYPE('a','v','c','C'))) return;
    impl_->scale = track->GetMediaTimeScale();
    if (!impl_->scale) return;
    impl_->nalLength = nalLengthSize; impl_->track = track;
}
BounceMp4Reader::~BounceMp4Reader() = default;
bool BounceMp4Reader::Ready() const noexcept { return impl_ && impl_->track; }
PacketReadResult BounceMp4Reader::ReadGroup(std::int64_t mediaTime, std::size_t maxFrames,
    std::size_t maxBytes, const std::atomic_bool& cancel, BouncePacketGroup& out) {
    out.packets.clear();
    if (cancel.load()) return PacketReadResult::Cancelled;
    if (!Ready() || mediaTime < 0 || !maxFrames || maxFrames > 512 || !maxBytes || maxBytes > 64ULL*1024*1024)
        return PacketReadResult::Unsupported;
    auto* track = impl_->track;
    AP4_Ordinal first = 0;
    if (AP4_FAILED(track->GetSampleIndexForRefTime(mediaTime, first))) return PacketReadResult::Unsupported;
    AP4_Sample sample;
    if (AP4_FAILED(track->GetSample(first, sample)) || !sample.IsSync()) return PacketReadResult::Unsupported;
    BouncePacketGroup group;
    std::set<std::int64_t> timestamps;
    std::size_t used = 0;
    std::int64_t prior = -1, firstPts = -1, end = -1;
    try {
        for (AP4_Ordinal i = first; i < track->GetSampleCount(); ++i) {
            if (cancel.load()) return PacketReadResult::Cancelled;
            if (AP4_FAILED(track->GetSample(i, sample))) return PacketReadResult::ReadError;
            if (i != first && sample.IsSync()) {
                std::int64_t nextPts = 0;
                if (sample.GetCts() < 0 || !ToTicks(sample.GetCts(), impl_->scale, nextPts) ||
                    nextPts < end || mediaTime >= nextPts) return PacketReadResult::Unsupported;
                // Check that the next boundary is also an IDR, without retaining the next GOP.
                if (!sample.GetSize() || sample.GetSize() > maxBytes - used) return PacketReadResult::BudgetExceeded;
                AP4_DataBuffer next;
                if (AP4_FAILED(sample.ReadData(next)) || next.GetDataSize() != sample.GetSize()) return PacketReadResult::ReadError;
                std::vector<unsigned char> bytes(next.GetData(), next.GetData() + static_cast<std::size_t>(next.GetDataSize()));
                if (!VerifyAccessUnit(bytes, impl_->nalLength, true)) return PacketReadResult::Unsupported;
                break;
            }
            if (group.packets.size() >= maxFrames || !sample.GetSize() || sample.GetSize() > maxBytes - used)
                return PacketReadResult::BudgetExceeded;
            if (sample.GetDescriptionIndex() != 0 || sample.GetCts() < 0) return PacketReadResult::Unsupported;
            BouncePacket p;
            if (!ToTicks(sample.GetCts(), impl_->scale, p.pts) || !ToTicks(sample.GetDts(), impl_->scale, p.dts) ||
                !ToTicks(sample.GetDuration(), impl_->scale, p.duration) || p.duration <= 0 ||
                p.dts <= prior || p.pts > (std::numeric_limits<std::int64_t>::max)() - p.duration ||
                !timestamps.insert(p.pts).second) return PacketReadResult::Unsupported;
            if (i == first) firstPts = p.pts;
            if (p.pts < firstPts) return PacketReadResult::Unsupported;
            p.key = sample.IsSync();
            AP4_DataBuffer data;
            if (AP4_FAILED(sample.ReadData(data)) || data.GetDataSize() != sample.GetSize()) return PacketReadResult::ReadError;
            p.bytes.assign(data.GetData(), data.GetData() + static_cast<std::size_t>(data.GetDataSize()));
            if (!VerifyAccessUnit(p.bytes, impl_->nalLength, p.key)) return PacketReadResult::Unsupported;
            prior = p.dts; end = (std::max)(end, p.pts + p.duration); used += p.bytes.size();
            group.packets.push_back(std::move(p));
        }
    } catch (...) { return PacketReadResult::ReadError; }
    if (cancel.load()) return PacketReadResult::Cancelled;
    if (group.packets.empty() || mediaTime < firstPts || mediaTime >= end) return PacketReadResult::Unsupported;
    out = std::move(group);
    return PacketReadResult::Complete;
}
}
