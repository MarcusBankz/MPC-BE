#pragma once
#include "reverse_gop.hpp"
#include <deque>
namespace mpcnx {
// Owner-thread model. A worker may prepare the single outstanding request;
// marshal completion to the owner. Decoder and texture pool remain external.
struct IndexedPicture {Tick pts,duration;};
struct PrepJob {WindowRequest request; Direction direction; std::uint64_t serial; std::vector<IndexedPicture> expected;};
enum class NextState {Ready, Waiting, Fallback, Complete};
template<class S> class PredictiveBounce {
    std::vector<IndexedPicture> pictures_; std::deque<Frame<S>> ready_;
    std::optional<PrepJob> pending_; std::optional<Scheduled<S>> issued_;
    std::size_t chunk_,maxDependency_,maxPacket_,planned_=0,consumed_=0;
    std::uint64_t generation_=0,serial_=0; Tick clock_=0; bool failed_=false;
    std::optional<Tick> last_; std::optional<Direction> lastDirection_;
    // A -> B -> A -> B, excluding repeated endpoints. No entire-segment frame cache.
    std::size_t total() const {return 3*pictures_.size()-2;}
    std::pair<std::size_t,Direction> index(std::size_t n) const {
        const auto count=pictures_.size();
        if(n<count)return {n,Direction::Forward};
        if(n<2*count-1)return {2*count-2-n,Direction::Reverse};
        return {n-(2*count-2),Direction::Forward};
    }
public:
    PredictiveBounce(std::vector<IndexedPicture> p,std::size_t chunk,std::size_t maxDep,std::size_t maxPacket,std::uint64_t gen,Tick clock)
    :pictures_(std::move(p)),chunk_(chunk),maxDependency_(maxDep),maxPacket_(maxPacket),generation_(gen),clock_(clock){
        if(pictures_.size()<2||pictures_.size()>std::numeric_limits<std::size_t>::max()/3||!chunk||!maxDep||!maxPacket||clock<0)throw std::invalid_argument("plan");
        for(std::size_t i=0;i<pictures_.size();++i){auto x=pictures_[i];if(x.pts<0||x.duration<=0||x.pts>std::numeric_limits<Tick>::max()-x.duration||(i&&pictures_[i-1].pts>=x.pts))throw std::invalid_argument("picture index");}
    }
    std::optional<PrepJob> prepare(){
        if(failed_||pending_||planned_==total()||ready_.size()>chunk_)return {};
        PrepJob j{{0,0,generation_,maxDependency_,maxPacket_},index(planned_).second,++serial_,{}};
        for(auto n=planned_;n<total()&&j.expected.size()<chunk_&&index(n).second==j.direction;++n)j.expected.push_back(pictures_[index(n).first]);
        const auto lo=std::min(j.expected.front().pts,j.expected.back().pts), hi=std::max(j.expected.front().pts,j.expected.back().pts);
        j.request.lo=lo;j.request.hi=hi+1;pending_=j;return j;
    }
    bool accept(std::uint64_t serial,Window<S> w){
        if(failed_||!pending_||serial!=pending_->serial)return false; // late result: discard only
        const auto j=*pending_;pending_.reset();
        if(!seal(w,j.request)||w.frames.size()!=j.expected.size()){fail();return false;}
        if(j.direction==Direction::Forward)std::reverse(w.frames.begin(),w.frames.end());
        for(std::size_t i=0;i<w.frames.size();++i)if(w.frames[i].pts!=j.expected[i].pts||w.frames[i].duration!=j.expected[i].duration){fail();return false;}
        for(auto& f:w.frames)ready_.push_back(std::move(f));
        planned_+=j.expected.size();return true;
    }
    NextState state() const {if(failed_)return NextState::Fallback;if(issued_)return NextState::Waiting;if(consumed_==total())return NextState::Complete;return ready_.empty()?NextState::Waiting:NextState::Ready;}
    const Scheduled<S>* issue(){
        if(state()!=NextState::Ready)return nullptr;
        auto& f=ready_.front();if(f.duration>std::numeric_limits<Tick>::max()-clock_){fail();return nullptr;}
        issued_=Scheduled<S>{std::move(f),clock_,clock_+f.duration};ready_.pop_front();return &*issued_;
    }
    // Host must acknowledge actual presentation, not merely successful Deliver().
    bool acknowledge(Tick pts){if(failed_||!issued_||issued_->frame.pts!=pts){fail();return false;}
        last_=pts;lastDirection_=index(consumed_).second;clock_=issued_->stop;issued_.reset();++consumed_;return true;}
    void fail(){failed_=true;pending_.reset();ready_.clear();issued_.reset();}
    std::optional<Tick> last_presented()const{return last_;}
    std::optional<Direction> last_direction()const{return lastDirection_;}
    std::size_t acknowledged_count()const{return consumed_;}
    Tick presentation_clock()const{return clock_;}
};
}
