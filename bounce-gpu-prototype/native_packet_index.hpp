#pragma once
// Standalone native libavformat adapter; local immutable progressive avc1 MP4 only.
#include "predictive_bounce.hpp"
extern "C" {
#include <libavformat/avformat.h>
#include <libavcodec/avcodec.h>
#include <libavutil/common.h>
#include <libavutil/mathematics.h>
#include <libavutil/pixfmt.h>
}
#include <filesystem>
#include <fstream>
#include <map>
#include <memory>
#include <cstring>
namespace mpcnx {
struct PacketFree {void operator()(AVPacket* p)const{av_packet_free(&p);}};
using PacketPtr=std::unique_ptr<AVPacket,PacketFree>;
struct NativeGroup {
    std::vector<PacketPtr> packets;
    std::map<Tick,Tick> expected;
    NativeGroup() = default;
    NativeGroup(const NativeGroup&) = delete;
    NativeGroup& operator=(const NativeGroup&) = delete;
    NativeGroup(NativeGroup&&) = default;
    NativeGroup& operator=(NativeGroup&&) = default;
};
struct NativeIndexError:std::runtime_error {WindowStatus status;NativeIndexError(WindowStatus s,const char* what):std::runtime_error(what),status(s){}};
inline void native_require(bool ok,const char* why,WindowStatus s=WindowStatus::Unsupported){if(!ok)throw NativeIndexError(s,why);}
inline void native_cancel(const std::atomic_bool& c){native_require(!c.load(),"cancelled",WindowStatus::Cancelled);}
class NativePacketIndex {
    struct Entry {Tick pts,dts,duration;std::int64_t pos;int size,flags;std::uint64_t hash;};
    struct Group {std::size_t first,end;Tick lo,hi;};
    struct FormatFree {void operator()(AVFormatContext* f)const{avformat_close_input(&f);}};
    struct ParamsFree {void operator()(AVCodecParameters* p)const{avcodec_parameters_free(&p);}};
    std::filesystem::path path_;std::uintmax_t size_;std::filesystem::file_time_type modified_;
    std::vector<Entry> entries_;std::vector<Group> groups_;std::map<Tick,Tick> durations_;
    std::unique_ptr<AVCodecParameters,ParamsFree> params_;unsigned nalLength_=0;
    static int interrupt(void* opaque){return static_cast<const std::atomic_bool*>(opaque)->load()?1:0;}
    static std::uint64_t digest(const std::uint8_t* p,std::size_t n){std::uint64_t h=14695981039346656037ULL;for(std::size_t i=0;i<n;++i){h^=p[i];h*=1099511628211ULL;}return h;}
    void identity()const{native_require(std::filesystem::file_size(path_)==size_&&std::filesystem::last_write_time(path_)==modified_,"source changed",WindowStatus::DecodeError);}
    void validate_nals(const std::uint8_t* p,std::size_t size,bool key)const{
        std::size_t i=0;bool idr=false,vcl=false;
        while(i<size){native_require(size-i>=nalLength_,"truncated NAL length");std::uint32_t n=0;for(unsigned k=0;k<nalLength_;++k)n=(n<<8)|p[i++];native_require(n&&n<=size-i,"invalid NAL size");unsigned t=p[i]&31;idr|=t==5;vcl|=t==1||t==5;i+=n;}
        native_require(vcl&&(!key||idr),"non-IDR keyframe or nonpicture packet");
    }
public:
    NativePacketIndex(const std::filesystem::path& path,const std::atomic_bool& cancel,std::size_t maxEntries=200000,std::size_t maxPacket=16*1024*1024)
      :path_(std::filesystem::canonical(path)),size_(std::filesystem::file_size(path_)),modified_(std::filesystem::last_write_time(path_)),params_(avcodec_parameters_alloc()){
        native_cancel(cancel);native_require(std::filesystem::is_regular_file(path_)&&maxEntries&&maxPacket&&params_,"invalid source/index limits");
        AVFormatContext* raw=avformat_alloc_context();native_require(raw!=nullptr,"format allocation",WindowStatus::DecodeError);
        raw->interrupt_callback={interrupt,const_cast<std::atomic_bool*>(&cancel)};
        AVDictionary* opts=nullptr;av_dict_set(&opts,"protocol_whitelist","file",0);
        const auto filename=path_.u8string();const int opened=avformat_open_input(&raw,filename.c_str(),nullptr,&opts);av_dict_free(&opts);
        std::unique_ptr<AVFormatContext,FormatFree> f(raw);native_cancel(cancel);native_require(opened>=0&&f,"open failed",WindowStatus::DecodeError);
        native_require(avformat_find_stream_info(f.get(),nullptr)>=0,"stream info");native_cancel(cancel);
        const int stream=av_find_best_stream(f.get(),AVMEDIA_TYPE_VIDEO,-1,-1,nullptr,0);native_require(stream>=0,"no video");auto* s=f->streams[stream];auto* p=s->codecpar;
        native_require(f->iformat&&std::strstr(f->iformat->name,"mp4")&&p->codec_id==AV_CODEC_ID_H264&&p->codec_tag==MKTAG('a','v','c','1')&&p->format==AV_PIX_FMT_YUV420P&&p->field_order==AV_FIELD_PROGRESSIVE&&s->start_time==0&&p->width>0&&p->height>0&&!(p->width%2)&&!(p->height%2),"requires zero-start progressive 8-bit avc1 MP4");
        native_require(p->extradata&&p->extradata_size>=7&&p->extradata[0]==1,"AVC configuration");nalLength_=(p->extradata[4]&3)+1;
        native_require(avcodec_parameters_copy(params_.get(),p)>=0,"copy codec parameters",WindowStatus::DecodeError);
        auto ticks=[&](std::int64_t t){return av_rescale_q(t,s->time_base,AVRational{1,10000000});};
        PacketPtr packet(av_packet_alloc());native_require(bool(packet),"packet allocation",WindowStatus::DecodeError);int rc;
        while((rc=av_read_frame(f.get(),packet.get()))>=0){native_cancel(cancel);auto& q=*packet;if(q.stream_index==stream){
            native_require(entries_.size()<maxEntries&&q.size>0&&static_cast<std::size_t>(q.size)<=maxPacket,"index or packet budget",WindowStatus::BudgetExceeded);
            native_require(q.pts!=AV_NOPTS_VALUE&&q.dts!=AV_NOPTS_VALUE&&q.duration>0&&q.pos>=0&&static_cast<std::uintmax_t>(q.pos)<=size_&&static_cast<std::uintmax_t>(q.size)<=size_-q.pos&&q.side_data_elems==0&&!(q.flags&AV_PKT_FLAG_CORRUPT),"unsupported packet layout");
            const auto pts=ticks(q.pts),dts=ticks(q.dts),duration=ticks(q.duration);native_require(pts>=0&&duration>0&&pts<std::numeric_limits<Tick>::max()&&(!entries_.size()||entries_.back().dts<dts),"timestamp layout");
            native_require(durations_.emplace(pts,duration).second,"duplicate PTS");validate_nals(q.data,q.size,(q.flags&AV_PKT_FLAG_KEY)!=0);
            entries_.push_back({pts,dts,duration,q.pos,q.size,q.flags,digest(q.data,q.size)});
        }av_packet_unref(packet.get());}
        native_cancel(cancel);native_require(rc==AVERROR_EOF,"demux read error",WindowStatus::DecodeError);
        native_require(!entries_.empty()&&(entries_.front().flags&AV_PKT_FLAG_KEY)&&durations_.begin()->first==0,"initial IDR/PTS");
        for(auto it=durations_.begin();it!=durations_.end();++it){auto next=std::next(it);if(next!=durations_.end())it->second=next->first-it->first;}
        for(std::size_t a=0;a<entries_.size();){std::size_t b=a+1;while(b<entries_.size()&&!(entries_[b].flags&AV_PKT_FLAG_KEY))++b;Tick lo=entries_[a].pts,hi=lo;for(auto i=a;i<b;++i){lo=std::min(lo,entries_[i].pts);hi=std::max(hi,entries_[i].pts);}native_require(lo==entries_[a].pts&&(groups_.empty()||groups_.back().hi<lo),"open/overlapping GOP");groups_.push_back({a,b,lo,hi});a=b;}
        identity();
    }
    const AVCodecParameters* parameters()const{return params_.get();}
    std::vector<IndexedPicture> pictures(Tick lo,Tick hi)const{std::vector<IndexedPicture> out;for(auto it=durations_.lower_bound(lo);it!=durations_.end()&&it->first<hi;++it)out.push_back({it->first,it->second});return out;}
    std::vector<NativeGroup> read(const WindowRequest& r,const std::atomic_bool& cancel)const{
        native_cancel(cancel);identity();native_require(r.lo>=0&&r.hi>r.lo&&r.maxFrames&&r.maxPacketBytes,"invalid request");std::size_t count=0,bytes=0;
        for(auto g:groups_)if(g.hi>=r.lo&&g.lo<r.hi){native_require(g.end-g.first<=r.maxFrames-count,"dependency frame budget",WindowStatus::BudgetExceeded);count+=g.end-g.first;for(auto i=g.first;i<g.end;++i){native_require(static_cast<std::size_t>(entries_[i].size)<=r.maxPacketBytes-bytes,"packet budget",WindowStatus::BudgetExceeded);bytes+=entries_[i].size;}}
        native_require(count>0,"empty window");std::ifstream file(path_,std::ios::binary);native_require(bool(file),"file read",WindowStatus::DecodeError);std::vector<NativeGroup> out;
        for(auto g:groups_)if(g.hi>=r.lo&&g.lo<r.hi){NativeGroup group;for(auto i=g.first;i<g.end;++i){native_cancel(cancel);auto e=entries_[i];PacketPtr p(av_packet_alloc());native_require(p&&av_new_packet(p.get(),e.size)>=0,"packet allocation",WindowStatus::DecodeError);file.seekg(e.pos);file.read(reinterpret_cast<char*>(p->data),e.size);native_require(bool(file)&&digest(p->data,e.size)==e.hash,"indexed bytes mismatch",WindowStatus::DecodeError);p->pts=e.pts;p->dts=e.dts;p->duration=e.duration;p->flags=e.flags;p->pos=e.pos;group.expected.emplace(e.pts,durations_.at(e.pts));group.packets.push_back(std::move(p));}out.push_back(std::move(group));}
        identity();native_cancel(cancel);return out;
    }
};
}
