#pragma once
#ifdef _WIN32
#include "d3d11_pool.hpp"
#include <dshow.h>
#include <atomic>
#include <new>
// Use the actual MPC header (include directory supplied by host project).
#include "ID3DVideoMemoryConfiguration.h"
namespace mpcnx {
// Minimal COM sample for controlled progressive NV12/P010 experiments.
// Does NOT expose IMediaSample2 or MPC side-data interfaces. Do not use for
// HDR/Dolby Vision/interlaced/format-change playback until these are implemented.
// Consumer must retain sample until all texture use has been submitted on the
// shared immediate context; a raw texture AddRef alone is NOT a pool lease.
class TextureSample final : public IMediaSample, public IMediaSampleD3D11 {
    std::atomic<ULONG> refs_{1}; D3D11Pool::Lease lease_;
    REFERENCE_TIME start_=0,stop_=0; LONGLONG mediaStart_=0,mediaStop_=0;
    bool time_=false,media_=false,sync_=true,preroll_=false,discont_=false;
    explicit TextureSample(D3D11Pool::Lease l):lease_(std::move(l)){}
    ~TextureSample()=default;
public:
    static HRESULT Create(D3D11Pool::Lease l,IMediaSample** out){if(!out)return E_POINTER;*out=nullptr;if(!l||!l->texture)return E_INVALIDARG;auto* s=new(std::nothrow) TextureSample(std::move(l));if(!s)return E_OUTOFMEMORY;*out=static_cast<IMediaSample*>(s);return S_OK;}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID id,void** out) override {if(!out)return E_POINTER;*out=nullptr;if(id==IID_IUnknown||id==IID_IMediaSample)*out=static_cast<IMediaSample*>(this);else if(id==__uuidof(IMediaSampleD3D11))*out=static_cast<IMediaSampleD3D11*>(this);else return E_NOINTERFACE;AddRef();return S_OK;}
    ULONG STDMETHODCALLTYPE AddRef() override{return ++refs_;}
    ULONG STDMETHODCALLTYPE Release() override{auto n=--refs_;if(!n)delete this;return n;}
    HRESULT STDMETHODCALLTYPE GetD3D11Texture(int view,ID3D11Texture2D** out,UINT* slice) override {if(!out||!slice)return E_POINTER;*out=nullptr;*slice=0;if(view!=0)return E_INVALIDARG;*out=lease_->texture.Get();(*out)->AddRef();return S_OK;}
    HRESULT STDMETHODCALLTYPE GetPointer(BYTE** p) override{if(!p)return E_POINTER;*p=nullptr;return E_NOTIMPL;}
    long STDMETHODCALLTYPE GetSize() override{return 0;}
    HRESULT STDMETHODCALLTYPE GetTime(REFERENCE_TIME* a,REFERENCE_TIME* b) override{if(!a||!b)return E_POINTER;if(!time_)return VFW_E_SAMPLE_TIME_NOT_SET;*a=start_;*b=stop_;return S_OK;}
    HRESULT STDMETHODCALLTYPE SetTime(REFERENCE_TIME* a,REFERENCE_TIME* b) override{if(!a&&!b){time_=false;return S_OK;}if(!a||!b||*b<=*a)return E_INVALIDARG;start_=*a;stop_=*b;time_=true;return S_OK;}
    HRESULT STDMETHODCALLTYPE IsSyncPoint() override{return sync_?S_OK:S_FALSE;}
    HRESULT STDMETHODCALLTYPE SetSyncPoint(BOOL b) override{sync_=b!=FALSE;return S_OK;}
    HRESULT STDMETHODCALLTYPE IsPreroll() override{return preroll_?S_OK:S_FALSE;}
    HRESULT STDMETHODCALLTYPE SetPreroll(BOOL b) override{preroll_=b!=FALSE;return S_OK;}
    long STDMETHODCALLTYPE GetActualDataLength() override{return 0;}
    HRESULT STDMETHODCALLTYPE SetActualDataLength(long n) override{return n==0?S_OK:E_INVALIDARG;}
    HRESULT STDMETHODCALLTYPE GetMediaType(AM_MEDIA_TYPE** p) override{if(!p)return E_POINTER;*p=nullptr;return S_FALSE;}
    HRESULT STDMETHODCALLTYPE SetMediaType(AM_MEDIA_TYPE* p) override{return p?E_NOTIMPL:S_OK;}
    HRESULT STDMETHODCALLTYPE IsDiscontinuity() override{return discont_?S_OK:S_FALSE;}
    HRESULT STDMETHODCALLTYPE SetDiscontinuity(BOOL b) override{discont_=b!=FALSE;return S_OK;}
    HRESULT STDMETHODCALLTYPE GetMediaTime(LONGLONG* a,LONGLONG* b) override{if(!a||!b)return E_POINTER;if(!media_)return VFW_E_MEDIA_TIME_NOT_SET;*a=mediaStart_;*b=mediaStop_;return S_OK;}
    HRESULT STDMETHODCALLTYPE SetMediaTime(LONGLONG* a,LONGLONG* b) override{if(!a&&!b){media_=false;return S_OK;}if(!a||!b||*b<=*a)return E_INVALIDARG;mediaStart_=*a;mediaStop_=*b;media_=true;return S_OK;}
};
}
#endif
