#include "lease_pool.hpp"
#include "reverse_gop.hpp"
#include <cassert>
#include <iostream>
#include <thread>
using namespace mpcnx;
struct Slot {int id;};
int main(){
    int made=0, fences=0; FenceState ready=FenceState::Pending;
    LeasePool<Slot> p(200,3,100,[&]{return Slot{++made};},[&](Slot&){++fences;return true;},[&](Slot&){return ready;});
    auto a=p.acquire(), b=p.acquire(); assert(a&&b&&a->id!=b->id&&p.allocated_bytes()==200);assert(!p.acquire());
    auto downstream=a; a.reset();assert(fences==0&&!p.acquire());downstream.reset();assert(fences==1&&!p.acquire());
    ready=FenceState::Ready;auto c=p.acquire();assert(c&&c->id==1&&made==2);c.reset();ready=FenceState::Failed;assert(!p.acquire());
    p.close();b.reset();assert(!p.acquire());assert(p.allocated_bytes()==200);
    std::shared_ptr<Slot> orphan; int released=0; {LeasePool<Slot> q(100,1,100,[]{return Slot{7};},[&](Slot&){++released;return true;},[](Slot&){return FenceState::Ready;});orphan=q.acquire();}assert(orphan->id==7&&released==0);orphan.reset();assert(released==1);
    {LeasePool<Slot> q(100,1,100,[]{return Slot{1};},[](Slot&){return false;},[](Slot&){return FenceState::Ready;});auto x=q.acquire();x.reset();assert(!q.acquire());}
    using S=std::shared_ptr<int>;auto f=[](Tick pts,std::uint64_t gen=3){return Frame<S>{pts,10,gen,100,std::make_shared<int>(1)};};
    WindowRequest r{0,30,3,3,1024};Window<S> w{WindowStatus::Complete,{f(0),f(20),f(10)}};assert(seal(w,r)&&w.frames[0].pts==20&&w.frames[2].pts==0);w.frames[0]=f(10);assert(!seal(w,r));w.frames[0]=f(30);assert(!seal(w,r));w.frames[0]=f(20,2);assert(!seal(w,r));w.frames[0]=f(20);w.status=WindowStatus::BudgetExceeded;assert(!seal(w,r));w.status=WindowStatus::Complete;w.frames.clear();assert(!seal(w,r));
    // Exercise concurrent acquire/release. Callbacks for each slot are exclusive.
    LeasePool<Slot> t(100,1,100,[]{return Slot{1};},[](Slot&){return true;},[](Slot&){return FenceState::Ready;});
    std::atomic<int> inside{0},completed{0};auto worker=[&]{for(int i=0;i<1000;++i){auto l=t.acquire();if(!l){std::this_thread::yield();continue;}assert(inside.fetch_add(1)==0);assert(inside.fetch_sub(1)==1);++completed;}};std::thread x(worker),y(worker);x.join();y.join();assert(completed>0&&t.allocated_bytes()==100);
    std::cout<<"PASS: allocation cap, in-flight lease, pending fence, recycling, failed fence quarantine, close/lifetime, sealed GOP validation, concurrent lease exclusivity\n";
}
