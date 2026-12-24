#pragma once
#ifdef _WIN32
#include "native_reverse_d3d11.hpp"
#include "native_packet_index.hpp"
extern "C" {
#include <libavutil/hwcontext.h>
}
namespace mpcnx {
// Worker-thread only. Host supplies a D3D11 AVHWDeviceContext using the same
// device, immediate context and mutex as the renderer/pool. Never borrow active codec state.
class PersistentNativeD3D11 final:public ReverseDecoder<D3D11Pool::Lease>{
    struct FreeCodec{void operator()(AVCodecContext* c)const{avcodec_free_context(&c);}};
    NativePacketIndex& index_; D3D11Pool& pool_;std::size_t charge_;std::unique_ptr<AVCodecContext,FreeCodec> ctx_;
    static AVPixelFormat select(AVCodecContext*,const AVPixelFormat* formats){for(auto p=formats;*p!=AV_PIX_FMT_NONE;++p)if(*p==AV_PIX_FMT_D3D11)return *p;return AV_PIX_FMT_NONE;}
public:
    PersistentNativeD3D11(NativePacketIndex& index,D3D11Pool& pool,std::size_t charge,AVBufferRef* device)
      :index_(index),pool_(pool),charge_(charge),ctx_(avcodec_alloc_context3(avcodec_find_decoder(AV_CODEC_ID_H264))){
        native_require(ctx_&&device&&charge&&reinterpret_cast<AVHWDeviceContext*>(device->data)->type==AV_HWDEVICE_TYPE_D3D11VA,"D3D11 context required");
        native_require(avcodec_parameters_to_context(ctx_.get(),index.parameters())>=0,"codec parameters",WindowStatus::DecodeError);
        ctx_->hw_device_ctx=av_buffer_ref(device);native_require(ctx_->hw_device_ctx!=nullptr,"device reference",WindowStatus::DecodeError);
        ctx_->get_format=select;ctx_->pkt_timebase={1,10000000};ctx_->thread_count=1;
        native_require(avcodec_open2(ctx_.get(),avcodec_find_decoder(AV_CODEC_ID_H264),nullptr)>=0,"open D3D11 codec",WindowStatus::DecodeError);
    }
    Window<D3D11Pool::Lease> decode(const WindowRequest& r,const std::atomic_bool& cancel) override{
        using W=Window<D3D11Pool::Lease>;try{W all{WindowStatus::Complete,{}};auto groups=index_.read(r,cancel);
            for(auto& group:groups){native_cancel(cancel);IndexedGop g;g.expected=group.expected;for(auto& p:group.packets)g.packets.push_back(p.get());
                auto w=decode_native_gop(ctx_.get(),pool_,g,r,charge_,cancel);if(w.status!=WindowStatus::Complete)return {w.status,{}};
                for(auto& frame:w.frames)all.frames.push_back(std::move(frame));}
            native_cancel(cancel);if(!seal(all,r))return {WindowStatus::DecodeError,{}};return all;
        }catch(const NativeIndexError& e){return {e.status,{}};}catch(...){return {WindowStatus::DecodeError,{}};}
    }
};
}
#endif
