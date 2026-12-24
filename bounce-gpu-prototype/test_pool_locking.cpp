#include "lease_pool.hpp"
#include <cassert>
#include <future>
#include <iostream>
#include <atomic>
using namespace mpcnx;
int main(){
    using P=LeasePool<int>;P* ref=nullptr;std::atomic<int> calls{0};
    P pool(100,1,100,[&]{assert(ref->allocated_bytes()==100);++calls;return 42;},[&](int&){assert(ref->allocated_bytes()==100);++calls;return true;},[&](int&){assert(ref->allocated_bytes()==100);++calls;return FenceState::Ready;});ref=&pool;
    auto a=pool.acquire();assert(a&&*a==42);a.reset();auto b=pool.acquire();assert(b&&calls==3);b.reset();
    bool bad=true;P rollback(100,1,100,[&]{if(bad)throw std::runtime_error("create");return 3;},[](int&){return true;},[](int&){return FenceState::Ready;});try{rollback.acquire();assert(false);}catch(const std::runtime_error&){}assert(rollback.allocated_bytes()==0);bad=false;assert(rollback.acquire());
    std::promise<void> entered,release;auto go=release.get_future().share();P pending(100,1,100,[]{return 9;},[&](int&){entered.set_value();go.wait();return true;},[](int&){return FenceState::Ready;});auto c=pending.acquire();auto t=std::async(std::launch::async,[v=std::move(c)]()mutable{v.reset();});entered.get_future().wait();assert(!pending.acquire());assert(pending.allocated_bytes()==100);release.set_value();t.get();auto recycled=pending.acquire();assert(recycled); // second fence may throw; quarantine safely
    std::cout<<"PASS: unlocked hooks, reservation rollback, concurrent fence exclusion\n";
}
