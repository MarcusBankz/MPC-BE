#ifdef _WIN32
#include "d3d11_sample.hpp"
#include <iostream>
#include <stdexcept>
using namespace mpcnx;
int main(){
    try{
        ComPtr<ID3D11Device> device;ComPtr<ID3D11DeviceContext> context;D3D_FEATURE_LEVEL level{};
        check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_VIDEO_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,&level,&context));
        HANDLE mutex=CreateMutexW(nullptr,FALSE,nullptr);if(!mutex)throw std::runtime_error("CreateMutex");
        std::shared_ptr<DeviceGate> gate;try{gate=std::make_shared<DeviceGate>(device.Get(),context.Get(),mutex);}catch(...){CloseHandle(mutex);throw;}CloseHandle(mutex);
        D3D11_TEXTURE2D_DESC desc{};desc.Width=640;desc.Height=360;desc.MipLevels=1;desc.ArraySize=1;desc.Format=DXGI_FORMAT_NV12;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;
        ComPtr<ID3D11Texture2D> src;check(device->CreateTexture2D(&desc,nullptr,&src));
        constexpr std::size_t charge=1024*1024;D3D11Pool pool(gate,desc,charge,1,charge);
        auto lease=pool.copy(src.Get(),0);if(!lease)throw std::runtime_error("copy unavailable");
        ComPtr<IMediaSample> sample;check(TextureSample::Create(std::move(lease),&sample));
        REFERENCE_TIME a=100,b=200;check(sample->SetTime(&a,&b));a=b=0;check(sample->GetTime(&a,&b));if(a!=100||b!=200)throw std::runtime_error("time mismatch");
        ComPtr<IMediaSampleD3D11> gpu;check(sample.As(&gpu));ComPtr<ID3D11Texture2D> texture;UINT slice=99;check(gpu->GetD3D11Texture(0,&texture,&slice));if(slice||!texture||texture.Get()==src.Get())throw std::runtime_error("texture mismatch");
        if(pool.copy(src.Get(),0))throw std::runtime_error("leased slot reused");texture.Reset();gpu.Reset();sample.Reset();
        D3D11Pool::Lease reused;for(int i=0;i<1000&&!reused;++i){reused=pool.copy(src.Get(),0);if(!reused)Sleep(1);}if(!reused)throw std::runtime_error("fence timeout");
        if(pool.allocated_bytes()!=charge)throw std::runtime_error("allocation cap");reused.reset();pool.close();
        std::cout<<"PASS: hardware device, texture copy submission, COM sample query, timestamp, lease cap, fence reuse\n";return 0;
    }catch(const std::exception& e){std::cerr<<"FAIL: "<<e.what()<<'\n';return 1;}
}
#endif
