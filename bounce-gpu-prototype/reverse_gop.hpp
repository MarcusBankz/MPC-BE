#pragma once
#include "bounce_queue.hpp"
#include <atomic>
namespace mpcnx {
// Isolated indexed reader + decoder. Implementations must feed dependency/DTS order,
// drain delayed frames, handle open GOPs and return complete windows or explicit failure.
struct WindowRequest {Tick lo, hi; std::uint64_t generation; std::size_t maxFrames; std::size_t maxPacketBytes;}; // [lo,hi)
enum class WindowStatus { Complete, Unsupported, Cancelled, BudgetExceeded, DecodeError };
template<class Surface> struct Window {WindowStatus status=WindowStatus::Unsupported; std::vector<Frame<Surface>> frames;};
template<class Surface> struct ReverseDecoder {
    virtual ~ReverseDecoder()=default;
    virtual Window<Surface> decode(const WindowRequest&,const std::atomic_bool& cancel)=0;
};
// Validate an entire window before exposing it to a scheduler. Completeness is a
// backend contract, not inferred from timestamps (VFR gaps can be legitimate).
template<class S> bool seal(Window<S>& w,const WindowRequest& r){
    if(w.status!=WindowStatus::Complete||r.lo<0||r.hi<=r.lo||!r.maxFrames||!r.maxPacketBytes||w.frames.empty()||w.frames.size()>r.maxFrames)return false;
    std::sort(w.frames.begin(),w.frames.end(),[](const auto& a,const auto& b){return a.pts>b.pts;});
    std::optional<Tick> prev;for(const auto& f:w.frames){if(f.generation!=r.generation||f.pts<r.lo||f.pts>=r.hi||f.duration<=0||!f.bytes||!f.surface||(prev&&*prev==f.pts))return false;prev=f.pts;}return true;
}
}
