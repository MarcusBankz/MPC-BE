#pragma once
// Experimental decoder-side adapter. No graph delivery or activation yet.
// This header uses only the MPC-linked libavcodec/libavutil, not libavformat.
#include "../../../../../bounce-gpu-prototype/native_reverse_d3d11.hpp"
#include "../../../parser/MP4Splitter/BounceMp4Reader.h"
#include <dshow.h>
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
        const WindowRequest& request, const std::atomic_bool& cancel);
    #endif
    // Creates a lease-backed sample; the graph coordinator owns delivery.
    static HRESULT CreateOutputSample(const Scheduled<D3D11Pool::Lease>& frame,
        std::uint64_t generation, Tick previousStop, bool discontinuity, IMediaSample** out);
    Window<D3D11Pool::Lease> Decode(const IndexedGop& group,
        const WindowRequest& request, const std::atomic_bool& cancel);
};
}
