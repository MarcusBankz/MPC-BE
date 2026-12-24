#include "persistent_native_d3d11.hpp"
#include "d3d11_sample.hpp"
#include "predictive_worker.hpp"
#include "hardware_metrics.hpp"
extern "C" {
#include <libavutil/hwcontext_d3d11va.h>
}
#include <iostream>
#include <iomanip>
#include <string>
#include <chrono>
#include <thread>
// Standalone hardware validation only. No renderer, graph or presentation acknowledgement.
static void lock_gpu(void* p){auto r=WaitForSingleObject(static_cast<HANDLE>(p),INFINITE);if(r!=WAIT_OBJECT_0)std::terminate();}
static void unlock_gpu(void* p){if(!ReleaseMutex(static_cast<HANDLE>(p)))std::terminate();}
int main(int argc,char** argv){using namespace mpcnx;using Clock=std::chrono::steady_clock;try{
    if(argc!=2&&argc!=3&&argc!=5){std::cerr<<"usage: native_gpu_smoke file [hash|timing [surfaceWidth surfaceHeight]]\n";return 2;}
    const std::string mode=argc>=3?argv[2]:"hash";native_require(mode=="hash"||mode=="timing","invalid mode");const bool hash=mode=="hash";
    std::atomic_bool cancel{false};NativePacketIndex index(argv[1],cancel);
    struct Handle{HANDLE h=CreateMutexW(nullptr,FALSE,nullptr);~Handle(){if(h)CloseHandle(h);}} mutex;native_require(mutex.h!=nullptr,"mutex");
    struct DeviceRef{AVBufferRef* p=nullptr;~DeviceRef(){av_buffer_unref(&p);}} device;
    device.p=av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_D3D11VA);native_require(device.p!=nullptr,"hardware context");
    auto* hw=reinterpret_cast<AVHWDeviceContext*>(device.p->data);auto* d=reinterpret_cast<AVD3D11VADeviceContext*>(hw->hwctx);
    ComPtr<ID3D11Device> dev;ComPtr<ID3D11DeviceContext> context;D3D_FEATURE_LEVEL level{};
    check(D3D11CreateDevice(nullptr,D3D_DRIVER_TYPE_HARDWARE,nullptr,D3D11_CREATE_DEVICE_VIDEO_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&dev,&level,&context));
    ComPtr<IDXGIDevice> dx;ComPtr<IDXGIAdapter> adapter;DXGI_ADAPTER_DESC adapterDesc{};
    if(SUCCEEDED(dev.As(&dx))&&SUCCEEDED(dx->GetAdapter(&adapter))&&SUCCEEDED(adapter->GetDesc(&adapterDesc)))std::cerr<<"GPU vendor="<<std::hex<<adapterDesc.VendorId<<" device="<<adapterDesc.DeviceId<<std::dec<<" dedicatedBytes="<<adapterDesc.DedicatedVideoMemory<<'\n';
    d->device=dev.Get();d->device->AddRef();d->device_context=context.Get();d->device_context->AddRef();d->lock=lock_gpu;d->unlock=unlock_gpu;d->lock_ctx=mutex.h;
    native_require(av_hwdevice_ctx_init(device.p)>=0,"D3D11 init");auto gate=std::make_shared<DeviceGate>(dev.Get(),context.Get(),mutex.h);
    auto* p=index.parameters();D3D11_TEXTURE2D_DESC desc{};desc.Width=argc==5?static_cast<UINT>(std::stoul(argv[3])):static_cast<UINT>((p->width+15)&~15);desc.Height=argc==5?static_cast<UINT>(std::stoul(argv[4])):static_cast<UINT>((p->height+15)&~15);desc.MipLevels=desc.ArraySize=1;desc.Format=DXGI_FORMAT_NV12;desc.SampleDesc.Count=1;desc.Usage=D3D11_USAGE_DEFAULT;desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    native_require(desc.Width>=static_cast<UINT>(p->width)&&desc.Height>=static_cast<UINT>(p->height)&&desc.Width<=16384&&desc.Height<=16384,"surface geometry");
    const auto charge=static_cast<std::size_t>(desc.Width)*desc.Height*2;D3D11Pool pool(gate,desc,256ULL*1024*1024,32,charge);
    const auto baseline=memory_snapshot(dev.Get());PersistentNativeD3D11 decoder(index,pool,charge,device.p);
    auto frames=index.pictures(0,std::numeric_limits<Tick>::max());native_require(frames.size()>=2&&frames.size()<=1000&&frames.back().pts<=1200000000LL&&frames.back().duration<=10000000LL,"fixture requires 2-1000 frames within 120 seconds");
    PredictiveBounce<D3D11Pool::Lease> coordinator(frames,4,120,16*1024*1024,1,0);PredictiveWorker<D3D11Pool::Lease> worker(decoder);FrameReadback reader(gate);std::size_t count=0;bool started=false;Clock::time_point origin{},deadline=Clock::now()+std::chrono::seconds(30);std::optional<Tick> prior;int direction=1;
    std::cout<<"BASE,"<<baseline.dxgi<<','<<baseline.local<<','<<baseline.nonlocal<<','<<baseline.localBudget<<','<<baseline.process<<','<<baseline.workingSet<<','<<baseline.privateBytes<<'\n';
    while(coordinator.state()!=NextState::Complete){
        if(auto j=coordinator.prepare())native_require(worker.submit(*j),"worker busy");
        worker.poll(coordinator);native_require(coordinator.state()!=NextState::Fallback,"window failed",WindowStatus::DecodeError);
        auto f=coordinator.issue();if(!f){if(Clock::now()>deadline){worker.request_cancel();throw std::runtime_error("window timeout");}std::this_thread::sleep_for(std::chrono::milliseconds(1));continue;}
        deadline=Clock::now()+std::chrono::seconds(30);if(!started){origin=Clock::now();started=true;}
        if(!hash)std::this_thread::sleep_until(origin+std::chrono::nanoseconds(f->start*100));
        ComPtr<IMediaSample> sample;check(TextureSample::Create(f->frame.surface,&sample));REFERENCE_TIME start=f->start,stop=f->stop;check(sample->SetTime(&start,&stop));ComPtr<IMediaSampleD3D11> gpu;check(sample.As(&gpu));ComPtr<ID3D11Texture2D> texture;UINT slice=99;check(gpu->GetD3D11Texture(0,&texture,&slice));native_require(texture&&slice==0,"sample texture");
        const auto checksum=hash?reader.hash(texture.Get(),slice,p->width,p->height):0;
        const auto elapsed=std::chrono::duration_cast<std::chrono::microseconds>(Clock::now()-origin).count();
        if(prior)direction=f->frame.pts>*prior?1:-1;prior=f->frame.pts;auto m=memory_snapshot(dev.Get());
        std::cout<<"FRAME,"<<f->frame.pts<<','<<start<<','<<stop<<','<<direction<<','<<elapsed<<','<<std::hex<<checksum<<std::dec<<','<<pool.allocated_bytes()<<','<<m.dxgi<<','<<m.local<<','<<m.nonlocal<<','<<m.localBudget<<','<<m.process<<','<<m.workingSet<<','<<m.privateBytes<<'\n';
        texture.Reset();gpu.Reset();sample.Reset();native_require(coordinator.acknowledge(f->frame.pts),"sample acknowledgement");++count;
    }
    std::cout<<"DONE,"<<count<<'\n';return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
