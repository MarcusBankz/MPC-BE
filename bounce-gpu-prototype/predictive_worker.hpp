#pragma once
#include "predictive_bounce.hpp"
#include <future>
#include <chrono>
namespace mpcnx {
// Single worker job; no concurrent codec calls. Destruction waits for outstanding
// work. Driver calls are not guaranteed interruptible; host must not join on UI thread.
template<class S> class PredictiveWorker {
    ReverseDecoder<S>& decoder_;std::atomic_bool cancel_{false};std::future<Window<S>> result_;std::uint64_t serial_=0;
public:
    explicit PredictiveWorker(ReverseDecoder<S>& d):decoder_(d){}
    ~PredictiveWorker(){cancel_and_join();}
    bool submit(const PrepJob& j){if(result_.valid())return false;cancel_.store(false);serial_=j.serial;
        result_=std::async(std::launch::async,[this,r=j.request]{try{return decoder_.decode(r,cancel_);}catch(...){return Window<S>{WindowStatus::DecodeError,{}};}});return true;}
    bool poll(PredictiveBounce<S>& coordinator){if(!result_.valid()||result_.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;auto w=result_.get();if(cancel_.load())w={WindowStatus::Cancelled,{}};coordinator.accept(serial_,std::move(w));return true;}
    void request_cancel(){cancel_.store(true);}
    void cancel_and_join(){request_cancel();if(result_.valid())result_.wait();if(result_.valid())try{result_.get();}catch(...){}}
};
}
