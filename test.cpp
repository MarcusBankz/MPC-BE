#include "bounce_queue.hpp"
#include <cassert>
#include <iostream>
#include <memory>
using namespace mpcnx;
int main(){
    using S=std::shared_ptr<int>; Queue<S> q(300,3);
    auto f=[](Tick pts,Tick dur=10,std::uint64_t gen=1,std::size_t bytes=100){return Frame<S>{pts,dur,gen,bytes,std::make_shared<int>(1)};};
    q.reset(1,0,40,100);
    assert(q.push(f(20))==Result::Accepted); assert(q.push(f(0))==Result::Accepted); assert(q.push(f(10))==Result::Accepted);
    assert(q.push(f(30))==Result::Full); assert(q.push(f(10))==Result::Duplicate); assert(q.push(f(50))==Result::OutOfRange); assert(q.push(f(30,10,0))==Result::Stale);
    for(Tick p: {0,10,20}){auto x=q.pop(); assert(x && x->frame.pts==p && x->start==100+p && x->stop==110+p);}
    assert(!q.pop()); assert(q.queued_bytes()==0);
    q.turn(Direction::Reverse,20); assert(q.push(f(20))==Result::OutOfRange);
    assert(q.push(f(0,7))==Result::Accepted); assert(q.push(f(10,13))==Result::Accepted);
    auto x=q.pop(); assert(x->frame.pts==10 && x->start==130 && x->stop==143);
    x=q.pop(); assert(x->frame.pts==0 && x->start==143 && x->stop==150);
    q.turn(Direction::Forward,0); assert(q.push(f(0))==Result::OutOfRange); assert(q.push(f(10))==Result::Accepted);
    x=q.pop(); assert(x->start==150 && x->frame.pts==10);
    auto retained=f(20); std::weak_ptr<int> w=retained.surface; assert(q.push(std::move(retained))==Result::Accepted); assert(!w.expired());
    q.reset(2,0,40,0); assert(w.expired()); assert(q.push(f(10))==Result::Stale); assert(q.push(f(10,0,2))==Result::Invalid); assert(q.push(f(10,10,2,301))==Result::Full);
    std::cout<<"PASS: ordering, bounded queue, endpoint exclusion, monotonic timestamps, variable durations, stale generation, reset lifetime, invalid inputs\n";
}
