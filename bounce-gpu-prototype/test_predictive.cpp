#include "predictive_worker.hpp"
#include <thread>
#include <cassert>
#include <memory>
#include <iostream>
using namespace mpcnx;
using S=std::shared_ptr<int>;
Window<S> make(const PrepJob& j){Window<S> w{WindowStatus::Complete,{}};for(auto x:j.expected)w.frames.push_back({x.pts,x.duration,j.request.generation,1,std::make_shared<int>(1)});return w;}
struct FakeDecoder:ReverseDecoder<S>{Window<S> decode(const WindowRequest&,const std::atomic_bool& cancel) override {while(!cancel.load())std::this_thread::yield();return {WindowStatus::Cancelled,{}};}};
int main(){std::vector<IndexedPicture> p{{0,3},{3,5},{8,2},{10,7},{17,4}};
 for(std::size_t chunk=1;chunk<8;++chunk){PredictiveBounce<S> b(p,chunk,20,100,7,40);std::vector<Tick> out;Tick t=40;
 while(b.state()!=NextState::Complete){if(auto j=b.prepare()){assert(!b.prepare());assert(b.accept(j->serial,make(*j)));}auto f=b.issue();assert(f&&f->start==t);out.push_back(f->frame.pts);t=f->stop;assert(b.acknowledge(f->frame.pts));}
 assert((out==std::vector<Tick>{0,3,8,10,17,10,8,3,0,3,8,10,17}));assert(b.presentation_clock()==t);}
 PredictiveBounce<S> b(p,2,20,100,7,0);auto j=*b.prepare();assert(!b.accept(j.serial+1,make(j)));assert(b.accept(j.serial,make(j)));auto f=b.issue();assert(f&&b.acknowledge(f->frame.pts));auto j2=*b.prepare();auto w=make(j2);w.frames.pop_back();assert(!b.accept(j2.serial,std::move(w)));assert(b.state()==NextState::Fallback&&b.last_presented()==0);assert(!b.accept(j2.serial,make(j2)));
 PredictiveBounce<S> c(p,2,20,100,7,0);auto k=*c.prepare();assert(c.accept(k.serial,make(k)));assert(c.issue());assert(!c.acknowledge(999));assert(!c.last_presented());
 FakeDecoder decoder;PredictiveBounce<S> d(p,2,20,100,7,0);PredictiveWorker<S> worker(decoder);auto job=*d.prepare();assert(worker.submit(job));assert(!worker.submit(job));worker.request_cancel();while(!worker.poll(d))std::this_thread::yield();assert(d.state()==NextState::Fallback);
 std::cout<<"predictive ordering, prefetch, acknowledgement, stale completion and failure tests passed\n";
}
