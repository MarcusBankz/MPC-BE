#pragma once
#ifdef _WIN32
#include "d3d11_pool.hpp"
#include <dxgi1_4.h>
#include <psapi.h>
#include <chrono>
#include <thread>
#include <limits>
namespace mpcnx {
struct MemorySnapshot {std::uint64_t local=0,nonlocal=0,localBudget=0,workingSet=0,privateBytes=0;bool dxgi=false,process=false;};
inline MemorySnapshot memory_snapshot(ID3D11Device* device){
    MemorySnapshot m; ComPtr<IDXGIDevice> dx; ComPtr<IDXGIAdapter> a; ComPtr<IDXGIAdapter3> a3;
    if(SUCCEEDED(device->QueryInterface(IID_PPV_ARGS(&dx))) && SUCCEEDED(dx->GetAdapter(&a)) && SUCCEEDED(a.As(&a3))){
        DXGI_QUERY_VIDEO_MEMORY_INFO l{},n{};
        if(SUCCEEDED(a3->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_LOCAL,&l)) && SUCCEEDED(a3->QueryVideoMemoryInfo(0,DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL,&n))){m.dxgi=true;m.local=l.CurrentUsage;m.nonlocal=n.CurrentUsage;m.localBudget=l.Budget;}
    }
    PROCESS_MEMORY_COUNTERS_EX p{};p.cb=sizeof(p);if(GetProcessMemoryInfo(GetCurrentProcess(),reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&p),sizeof(p))){m.process=true;m.workingSet=p.WorkingSetSize;m.privateBytes=p.PrivateUsage;}
    return m;
}
// Test-only readback. Hash visible Y,U,V bytes in planar order to match FFmpeg yuv420p.
// No padding bytes hashed. Not enabled during timing measurements.
class FrameReadback {
    std::shared_ptr<DeviceGate> gate_;ComPtr<ID3D11Texture2D> staging_;
public:
    explicit FrameReadback(std::shared_ptr<DeviceGate> gate):gate_(std::move(gate)){}
    std::uint64_t hash(ID3D11Texture2D* source,UINT slice,UINT width,UINT height){
        D3D11_TEXTURE2D_DESC d{};source->GetDesc(&d);
        if(d.Format!=DXGI_FORMAT_NV12||!width||!height||width%2||height%2||width>d.Width||height>d.Height||slice>=d.ArraySize||d.MipLevels!=1)throw std::runtime_error("readback requires visible progressive NV12");
        GateLock lock(gate_->mutex);
        if(!staging_){d.ArraySize=1;d.BindFlags=0;d.MiscFlags=0;d.Usage=D3D11_USAGE_STAGING;d.CPUAccessFlags=D3D11_CPU_ACCESS_READ;check(gate_->device->CreateTexture2D(&d,nullptr,&staging_));}
        else{D3D11_TEXTURE2D_DESC old{};staging_->GetDesc(&old);if(old.Width!=d.Width||old.Height!=d.Height)throw std::runtime_error("readback format changed");}
        gate_->context->CopySubresourceRegion(staging_.Get(),0,0,0,0,source,D3D11CalcSubresource(0,slice,1),nullptr);gate_->context->Flush();
        D3D11_MAPPED_SUBRESOURCE map{};auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);HRESULT hr;
        do{hr=gate_->context->Map(staging_.Get(),0,D3D11_MAP_READ,D3D11_MAP_FLAG_DO_NOT_WAIT,&map);if(hr!=DXGI_ERROR_WAS_STILL_DRAWING)break;std::this_thread::sleep_for(std::chrono::milliseconds(1));}while(std::chrono::steady_clock::now()<until);
        check(hr);struct Unmap{ID3D11DeviceContext* c;ID3D11Texture2D* t;~Unmap(){c->Unmap(t,0);}} unmap{gate_->context.Get(),staging_.Get()};
        if(map.RowPitch<width||!map.pData)throw std::runtime_error("invalid staging layout");
        const auto* y=static_cast<const std::uint8_t*>(map.pData);const auto* uv=y+std::size_t(map.RowPitch)*d.Height;
        std::uint64_t h=14695981039346656037ULL;auto add=[&](std::uint8_t b){h^=b;h*=1099511628211ULL;};
        for(UINT r=0;r<height;++r)for(UINT c=0;c<width;++c)add(y[std::size_t(r)*map.RowPitch+c]);
        for(UINT plane=0;plane<2;++plane)for(UINT r=0;r<height/2;++r)for(UINT c=0;c<width/2;++c)add(uv[std::size_t(r)*map.RowPitch+2*c+plane]);
        return h;
    }
};
}
#endif
