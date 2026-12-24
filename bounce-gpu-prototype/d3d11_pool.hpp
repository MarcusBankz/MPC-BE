#pragma once
#ifdef _WIN32
#include <d3d11.h>
#include <wrl/client.h>
#include <windows.h>
#include <system_error>
#include <string>
#include <cstdint>
#include "lease_pool.hpp"
namespace mpcnx {
using Microsoft::WRL::ComPtr;
struct GpuSlot {ComPtr<ID3D11Texture2D> texture; ComPtr<ID3D11Query> fence;};
// Host supplies the SAME mutex used by decoder and renderer. Handle duplicated
// to outlive outstanding leases. Only one immediate context; no deferred work.
struct DeviceGate {
    ComPtr<ID3D11Device> device; ComPtr<ID3D11DeviceContext> context; HANDLE mutex=nullptr;
    DeviceGate(ID3D11Device* d,ID3D11DeviceContext* c,HANDLE m):device(d),context(c){
        if(!d||!c||!m||c->GetType()!=D3D11_DEVICE_CONTEXT_IMMEDIATE)throw std::invalid_argument("device/context/mutex");
        ComPtr<ID3D11Device> cd;c->GetDevice(&cd);if(cd.Get()!=d)throw std::invalid_argument("different device");
        if(!DuplicateHandle(GetCurrentProcess(),m,GetCurrentProcess(),&mutex,0,FALSE,DUPLICATE_SAME_ACCESS))throw std::runtime_error("duplicate mutex");
    }
    ~DeviceGate(){if(mutex)CloseHandle(mutex);} DeviceGate(const DeviceGate&)=delete;
};
struct GateLock {HANDLE m; explicit GateLock(HANDLE h):m(h){auto r=WaitForSingleObject(h,5000);if(r==WAIT_ABANDONED){ReleaseMutex(h);throw std::runtime_error("abandoned GPU mutex");}if(r!=WAIT_OBJECT_0)throw std::runtime_error("GPU mutex timeout");}~GateLock(){ReleaseMutex(m);} GateLock(const GateLock&)=delete;};
inline void check(HRESULT hr){if(FAILED(hr))throw std::runtime_error("D3D11 operation failed");}
class D3D11Pool {
    std::shared_ptr<DeviceGate> gate_; D3D11_TEXTURE2D_DESC desc_; LeasePool<GpuSlot> pool_;
    static std::size_t cost(const D3D11_TEXTURE2D_DESC& d,std::size_t charged){
        if(!d.Width||!d.Height||d.Width%2||d.Height%2||d.ArraySize!=1||d.MipLevels!=1||d.SampleDesc.Count!=1||d.SampleDesc.Quality||d.Usage!=D3D11_USAGE_DEFAULT||d.CPUAccessFlags||d.MiscFlags||(d.Format!=DXGI_FORMAT_NV12&&d.Format!=DXGI_FORMAT_P010))throw std::invalid_argument("unsupported texture format");
        const auto raw=std::uint64_t(d.Width)*d.Height*(d.Format==DXGI_FORMAT_P010?3:1); const auto min=d.Format==DXGI_FORMAT_NV12?raw+raw/2:raw;
        if(charged<min)throw std::invalid_argument("charge below raw payload");return charged;
    }
public:
    using Lease=LeasePool<GpuSlot>::Lease;
    D3D11Pool(std::shared_ptr<DeviceGate> gate,D3D11_TEXTURE2D_DESC desc,std::size_t cap,std::size_t max,std::size_t charged):gate_(std::move(gate)),desc_(desc),pool_(cap,max,cost(desc,charged),
      [g=gate_,desc]{GateLock lock(g->mutex);GpuSlot s;check(g->device->CreateTexture2D(&desc,nullptr,&s.texture));D3D11_QUERY_DESC q{D3D11_QUERY_EVENT,0};check(g->device->CreateQuery(&q,&s.fence));return s;},
      [g=gate_](GpuSlot& s){GateLock lock(g->mutex);if(FAILED(g->device->GetDeviceRemovedReason()))return false;g->context->End(s.fence.Get());return true;},
      [g=gate_](GpuSlot& s){GateLock lock(g->mutex);BOOL done=FALSE;auto hr=g->context->GetData(s.fence.Get(),&done,sizeof(done),0);return FAILED(hr)?FenceState::Failed:hr==S_OK&&done?FenceState::Ready:FenceState::Pending;}) {if(!gate_)throw std::invalid_argument("null gate");}
    Lease copy(ID3D11Texture2D* src,UINT slice){
        if(!src)return {};ComPtr<ID3D11Device> d;src->GetDevice(&d);D3D11_TEXTURE2D_DESC sd{};src->GetDesc(&sd);
        if(d.Get()!=gate_->device.Get()||sd.Format!=desc_.Format||sd.MipLevels!=1||sd.SampleDesc.Count!=1||sd.SampleDesc.Quality||slice>=sd.ArraySize)throw std::runtime_error("incompatible decoder texture/device");
        if(sd.Width!=desc_.Width||sd.Height!=desc_.Height)throw std::runtime_error("decoder texture dimensions "+std::to_string(sd.Width)+"x"+std::to_string(sd.Height)+" differ from pool "+std::to_string(desc_.Width)+"x"+std::to_string(desc_.Height));
        auto lease=pool_.acquire();if(!lease)return {};{GateLock lock(gate_->mutex);check(gate_->device->GetDeviceRemovedReason());gate_->context->CopySubresourceRegion(lease->texture.Get(),0,0,0,0,src,D3D11CalcSubresource(0,slice,1),nullptr);}return lease;
    }
    void close(){pool_.close();}std::size_t allocated_bytes() const{return pool_.allocated_bytes();}
};
}
#endif
