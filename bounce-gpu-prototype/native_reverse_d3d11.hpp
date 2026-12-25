#pragma once
#ifdef _WIN32
// Experimental in-process integration candidate. Requires MPC's FFmpeg build,
// a dedicated preconfigured native D3D11 AVCodecContext and same-device pool.
#include "d3d11_pool.hpp"
#include "reverse_gop.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/frame.h>
}
#include <map>
#include <memory>
#include <cerrno>
#include <cstdio>
namespace mpcnx {
struct IndexedGop {
    // Borrowed, immutable packets, complete verified IDR dependency group in DTS order.
    // PTS/DTS rescaled to 100ns ticks by source adapter before calling.
    std::vector<const AVPacket*> packets;
    std::map<Tick,Tick> expected; // ALL display PTS and durations of this GOP
};
// Deliberately not called from the active decoder. Only worker owns ctx; no concurrent flush.
inline Window<D3D11Pool::Lease> decode_native_gop(AVCodecContext* ctx,D3D11Pool& pool,
    const IndexedGop& g,const WindowRequest& request,std::size_t chargedBytes,const std::atomic_bool& cancel) {
    using W=Window<D3D11Pool::Lease>;
    auto fail=[](WindowStatus s){return W{s,{}};};
    if(cancel.load())return fail(WindowStatus::Cancelled);
    if(!ctx||!avcodec_is_open(ctx)||ctx->codec_id!=AV_CODEC_ID_H264||ctx->pkt_timebase.num!=1||ctx->pkt_timebase.den!=10000000||request.lo<0||request.hi<=request.lo||!request.maxFrames||!request.maxPacketBytes||!chargedBytes||g.packets.empty()||g.expected.empty())return fail(WindowStatus::Unsupported);
    if(g.expected.size()>request.maxFrames)return fail(WindowStatus::BudgetExceeded);
    std::size_t compressed=0; Tick previous=std::numeric_limits<Tick>::min();
    for(const auto* p:g.packets){
        if(!p||p->size<=0||p->dts==AV_NOPTS_VALUE||p->pts==AV_NOPTS_VALUE||p->dts<=previous)return fail(WindowStatus::Unsupported);
        if(static_cast<std::size_t>(p->size)>request.maxPacketBytes-compressed)return fail(WindowStatus::BudgetExceeded);
        compressed+=static_cast<std::size_t>(p->size);previous=p->dts;
    }
    if(!(g.packets.front()->flags&AV_PKT_FLAG_KEY))return fail(WindowStatus::Unsupported); // index adapter must independently verify IDR
    if(std::any_of(g.expected.begin(),g.expected.end(),[](const auto& x){return x.first<0||x.second<=0;}))return fail(WindowStatus::Unsupported);
    avcodec_flush_buffers(ctx);
    struct Flush {AVCodecContext* c;~Flush(){avcodec_flush_buffers(c);}} flush{ctx};
    struct FreeFrame {void operator()(AVFrame* p) const {av_frame_free(&p);}};
    std::unique_ptr<AVFrame,FreeFrame> frame(av_frame_alloc()); if(!frame)return fail(WindowStatus::DecodeError);
    W result{WindowStatus::Complete,{}}; auto remaining=g.expected;
    WindowStatus error=WindowStatus::Complete;
    auto receive=[&]()->int {
        for(;;){
            if(cancel.load()){error=WindowStatus::Cancelled;return AVERROR_EXIT;}
            int rc=avcodec_receive_frame(ctx,frame.get());if(rc<0)return rc;
            const auto pts=frame->best_effort_timestamp;
            auto it=remaining.find(pts);
            if(it==remaining.end() || frame->format!=AV_PIX_FMT_D3D11 || !frame->data[0] ||
               (frame->flags & AV_FRAME_FLAG_INTERLACED) ||
               (frame->colorspace != AVCOL_SPC_UNSPECIFIED && frame->colorspace != AVCOL_SPC_BT709) ||
               (frame->color_range != AVCOL_RANGE_UNSPECIFIED && frame->color_range != AVCOL_RANGE_MPEG)){error=WindowStatus::Unsupported;return AVERROR_INVALIDDATA;}
            if(pts>=request.lo&&pts<request.hi){
                auto slice=reinterpret_cast<std::intptr_t>(frame->data[1]);
                if(slice<0||static_cast<std::uint64_t>(slice)>std::numeric_limits<UINT>::max()){error=WindowStatus::Unsupported;return AVERROR_INVALIDDATA;}
                auto lease=pool.copy(reinterpret_cast<ID3D11Texture2D*>(frame->data[0]),static_cast<UINT>(slice));
                if(!lease){error=WindowStatus::BudgetExceeded;return AVERROR(ENOMEM);}
                result.frames.push_back({pts,it->second,request.generation,chargedBytes,std::move(lease)});
            }
            remaining.erase(it);av_frame_unref(frame.get());
        }
    };
    try {
        for(const auto* p:g.packets){
            if(cancel.load())return fail(WindowStatus::Cancelled);
            int rc=avcodec_send_packet(ctx,p);
            if(rc==AVERROR(EAGAIN)){const auto n=remaining.size();int rr=receive();if(rr!=AVERROR(EAGAIN)||remaining.size()==n)return fail(error==WindowStatus::Complete?WindowStatus::DecodeError:error);rc=avcodec_send_packet(ctx,p);}
            if(rc<0)return fail(WindowStatus::DecodeError);
            int rr=receive();if(rr!=AVERROR(EAGAIN))return fail(error==WindowStatus::Complete?WindowStatus::DecodeError:error);
        }
        int rc=avcodec_send_packet(ctx,nullptr);if(rc<0)return fail(WindowStatus::DecodeError);
        if(receive()!=AVERROR_EOF||!remaining.empty())return fail(error==WindowStatus::Complete?WindowStatus::DecodeError:error);
    }catch(const std::exception& e){std::fprintf(stderr,"native GOP: %s\n",e.what());return fail(WindowStatus::DecodeError);}catch(...){return fail(WindowStatus::DecodeError);}
    if(cancel.load())return fail(WindowStatus::Cancelled);
    if(!seal(result,request))return fail(WindowStatus::DecodeError);
    return result;
}
}
#endif
