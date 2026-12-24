#pragma once
#include <memory>
#include <mutex>
#include <vector>
#include <functional>
#include <stdexcept>
#include <cstddef>
#include <utility>
#include <optional>
#include <algorithm>
namespace mpcnx {
// Callbacks may run concurrently for distinct slots. Never hold bookkeeping
// mutex during an external GPU callback (renderer may hold its device mutex).
enum class FenceState { Pending, Ready, Failed };
template<class T> class LeasePool {
    enum class Status { Creating, Free, Leased, Fencing, Pending, Polling, Dead };
    struct Slot { std::optional<T> resource; Status status=Status::Creating; };
    struct State {
        std::mutex mutex;std::vector<std::unique_ptr<Slot>> slots;
        std::size_t bytes=0,cap,max;bool closed=false;
        std::function<T()> create;std::function<bool(T&)> fence;std::function<FenceState(T&)> poll;
        State(std::size_t b,std::size_t n,std::function<T()> c,std::function<bool(T&)> f,std::function<FenceState(T&)> p):cap(b),max(n),create(std::move(c)),fence(std::move(f)),poll(std::move(p)){slots.reserve(n);}
    };
    std::shared_ptr<State> state_;std::size_t cost_;
public:
    using Lease=std::shared_ptr<T>;
    LeasePool(std::size_t cap,std::size_t max,std::size_t cost,std::function<T()> create,std::function<bool(T&)> fence,std::function<FenceState(T&)> poll):cost_(cost){
        if(!cap||!max||!cost||!create||!fence||!poll)throw std::invalid_argument("pool configuration");
        state_=std::make_shared<State>(cap,max,std::move(create),std::move(fence),std::move(poll));
    }
    LeasePool(const LeasePool&)=delete;LeasePool& operator=(const LeasePool&)=delete;
    ~LeasePool(){close();}
    Lease acquire(){
        auto s=state_;std::unique_lock<std::mutex> lock(s->mutex);if(s->closed)return {};
        Slot* chosen=nullptr;
        // Snapshot stable pointers for existing slots; creating slots can be removed
        // on failure, so only snapshot slots whose creation already succeeded.
        std::vector<Slot*> candidates;for(auto& x:s->slots)if(x->status==Status::Free||x->status==Status::Pending)candidates.push_back(x.get());
        for(auto* x:candidates){
            if(x->status==Status::Pending){x->status=Status::Polling;lock.unlock();FenceState f=FenceState::Failed;try{f=s->poll(*x->resource);}catch(...){}lock.lock();x->status=f==FenceState::Ready?Status::Free:f==FenceState::Failed?Status::Dead:Status::Pending;}
            if(s->closed)return {};
            if(x->status==Status::Free){chosen=x;break;}
        }
        if(!chosen){
            if(s->slots.size()>=s->max||cost_>s->cap-s->bytes)return {};
            s->slots.push_back(std::make_unique<Slot>());chosen=s->slots.back().get();s->bytes+=cost_;lock.unlock();
            try{chosen->resource.emplace(s->create());}catch(...){lock.lock();s->slots.erase(std::find_if(s->slots.begin(),s->slots.end(),[&](const auto& p){return p.get()==chosen;}));s->bytes-=cost_;throw;}
            lock.lock();if(s->closed){chosen->status=Status::Dead;return {};}
        }
        chosen->status=Status::Leased;
        struct Token{std::shared_ptr<State> s;Slot* x;bool armed=false;Token(std::shared_ptr<State> st,Slot* slot):s(std::move(st)),x(slot){}~Token(){if(!armed)return;{std::lock_guard<std::mutex> g(s->mutex);x->status=Status::Fencing;}bool ok=false;try{ok=s->fence(*x->resource);}catch(...){} {std::lock_guard<std::mutex> g(s->mutex);x->status=ok?Status::Pending:Status::Dead;}}};
        std::shared_ptr<Token> token;try{token=std::make_shared<Token>(s,chosen);}catch(...){chosen->status=Status::Free;throw;}
        token->armed=true;return Lease(token,&*chosen->resource);
    }
    void close(){auto s=state_;std::lock_guard<std::mutex> g(s->mutex);s->closed=true;}
    std::size_t allocated_bytes()const{auto s=state_;std::lock_guard<std::mutex> g(s->mutex);return s->bytes;}
};
}
