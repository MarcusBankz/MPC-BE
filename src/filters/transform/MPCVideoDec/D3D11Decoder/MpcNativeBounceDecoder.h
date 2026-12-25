#pragma once
// Experimental decoder-side adapter. No graph delivery or activation yet.
// This header uses only the MPC-linked libavcodec/libavutil, not libavformat.
#include "../../../../../bounce-gpu-prototype/native_reverse_d3d11.hpp"
#include "../../../parser/MP4Splitter/BounceMp4Reader.h"
#include <dshow.h>
#ifdef _LIB
#include <thread>
#include <mutex>
#include <condition_variable>
#include <string>
#include "IMpcBouncePresentation.h"
#include "BounceDiagnostics.h"
#endif
extern "C" {
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_d3d11va.h>
}
namespace mpcnx {
class MpcNativeBounceDecoder final {
    struct FreeCodec { void operator()(AVCodecContext* c) const { avcodec_free_context(&c); } };
    struct FreeBuffer { void operator()(AVBufferRef* b) const { av_buffer_unref(&b); } };
    // Retain the actual MPC device context until after codec and texture pool destruction.
    std::unique_ptr<AVBufferRef, FreeBuffer> device_;
    std::unique_ptr<AVCodecContext, FreeCodec> codec_;
    std::unique_ptr<D3D11Pool> pool_;
    std::size_t charge_ = 0;
    static AVPixelFormat SelectFormat(AVCodecContext*, const AVPixelFormat* formats);
public:
    // Construct and use on a dedicated worker, with a stable host device reference.
    MpcNativeBounceDecoder(AVBufferRef* device, const AVCodecParameters& parameters,
                           UINT surfaceWidth, UINT surfaceHeight);
    ~MpcNativeBounceDecoder();
    MpcNativeBounceDecoder(const MpcNativeBounceDecoder&) = delete;
    MpcNativeBounceDecoder& operator=(const MpcNativeBounceDecoder&) = delete;
    #ifdef _LIB
    // Worker-side bridge; no live graph delivery. Reader and codec stay on the same worker.
    Window<D3D11Pool::Lease> DecodeAt(BounceMp4Reader& reader, Tick mediaTime,
        const WindowRequest& request, const std::atomic_bool& cancel, Tick& groupStart, bool withCache);
    #endif
    // Creates a lease-backed sample; the graph coordinator owns delivery.
    static HRESULT CreateOutputSample(const Scheduled<D3D11Pool::Lease>& frame,
        std::uint64_t generation, Tick previousStop, bool discontinuity, IMediaSample** out);
    Window<D3D11Pool::Lease> Decode(const IndexedGop& group,
        const WindowRequest& request, const std::atomic_bool& cancel);
};
#ifdef _LIB
// Single-window mailbox: worker owns reader/codec; controller owns returned leases.
// Stop must be called outside graph receive, renderer and device locks.
class NativeBounceWorker final {
public:
    using Result = Window<D3D11Pool::Lease>;
    NativeBounceWorker(const wchar_t* path, unsigned track, unsigned nalLength,
        AVBufferRef* device, const AVCodecParameters& parameters, UINT width, UINT height);
    ~NativeBounceWorker();
    NativeBounceWorker(const NativeBounceWorker&) = delete;
    NativeBounceWorker& operator=(const NativeBounceWorker&) = delete;
    bool Request(Tick target, const WindowRequest& request, bool withCache);
    bool Poll(Result& result);
    void Cancel() noexcept;
private:
    std::mutex mutex_;
    std::condition_variable wake_;
    std::atomic_bool cancel_{false};
    bool busy_ = false, queued_ = false, ready_ = false, failed_ = false;
    ULONGLONG workMs_ = 0;
    bool repeatedGroup_ = false, withCache_ = false;
    Tick target_ = 0;
    WindowRequest request_{};
    Result result_{WindowStatus::Cancelled, {}};
    std::thread thread_;
};

// Controller-thread-only session. Owns the independent worker and renderer
// endpoint, never an active decoder pointer. Call outside graph/device locks.
// S_FALSE = waiting, S_OK = acknowledged frame, S_END = range exhausted.
// Acknowledgment is renderer GPU submission, not verified swap-chain Present.
class NativeBounceSession final {
public:
    static constexpr HRESULT S_END = MAKE_HRESULT(SEVERITY_SUCCESS, FACILITY_ITF, 0x201);
    NativeBounceSession(std::unique_ptr<NativeBounceWorker> worker,
        IMpcBouncePresentation* sink, Tick a, Tick b, std::uint64_t generation,
        Tick windowSpan, double rate, ULONGLONG slotLimit = 0);
    ~NativeBounceSession();
    NativeBounceSession(const NativeBounceSession&) = delete;
    NativeBounceSession& operator=(const NativeBounceSession&) = delete;
    HRESULT Begin();
    HRESULT TickPlayback(ULONGLONG now, Tick* acknowledgedPts);
    void Cancel() noexcept;
private:
    HRESULT RequestWindow(ULONGLONG now);
    HRESULT Fail(HRESULT hr) noexcept;
    std::unique_ptr<NativeBounceWorker> worker_;
    CComPtr<IMpcBouncePresentation> sink_;
    CComPtr<IMpcBounceLead> lead_;
    ULONGLONG leadStart_ = 0;
    Tick leadUpper_ = 0;
    bool leadStarted_ = false, leadRequestFailed_ = false;
    std::vector<Frame<D3D11Pool::Lease>> frames_;
    WindowRequest request_{};
    Tick a_, hi_, span_, clock_ = 0, last_, pending_ = -1;
    std::uint64_t generation_;
    double rate_;
    ULONGLONG slotLimit_;
    // Fractional millisecond deadlines preserve source cadence across callbacks.
    double deadline_ = 0;
    ULONGLONG submittedAt_ = 0, requestedAt_ = 0, pendingAt_ = 0;
    ULONGLONG blockedAt_ = 0, stalls_ = 0, overlapped_ = 0;
    bool prefetched_ = false, blocked_ = false;
    ULONGLONG windows_ = 0, refillMs_ = 0, longestRefillMs_ = 0, decoded_ = 0;
    std::size_t index_ = 0;
    bool active_ = false, waiting_ = false, ended_ = false;
};
#endif
}
