#include "stdafx.h"
#include "MpcNativeBounceDecoder.h"

namespace mpcnx {
AVPixelFormat MpcNativeBounceDecoder::SelectFormat(AVCodecContext*, const AVPixelFormat* formats)
{
    for (auto p = formats; *p != AV_PIX_FMT_NONE; ++p) {
        if (*p == AV_PIX_FMT_D3D11) return *p;
    }
    return AV_PIX_FMT_NONE;
}

MpcNativeBounceDecoder::MpcNativeBounceDecoder(AVBufferRef* device,
    const AVCodecParameters& parameters, UINT surfaceWidth, UINT surfaceHeight)
{
    if (!device || !device->data || parameters.codec_id != AV_CODEC_ID_H264 ||
        parameters.format != AV_PIX_FMT_YUV420P || parameters.field_order != AV_FIELD_PROGRESSIVE ||
        parameters.width <= 0 || parameters.height <= 0 ||
        !surfaceWidth || !surfaceHeight || surfaceWidth > 16384 || surfaceHeight > 16384 ||
        surfaceWidth < static_cast<UINT>(parameters.width) ||
        surfaceHeight < static_cast<UINT>(parameters.height)) {
        throw std::invalid_argument("unsupported Bounce stream or surface");
    }
    device_.reset(av_buffer_ref(device));
    if (!device_) throw std::bad_alloc();
    auto* hw = reinterpret_cast<AVHWDeviceContext*>(device_->data);
    if (hw->type != AV_HWDEVICE_TYPE_D3D11VA || !hw->hwctx)
        throw std::invalid_argument("native D3D11 device required");
    auto* d = static_cast<AVD3D11VADeviceContext*>(hw->hwctx);
    if (!d->device || !d->device_context || !d->lock_ctx || !d->lock || !d->unlock)
        throw std::invalid_argument("shared device and mutex required");
    auto gate = std::make_shared<DeviceGate>(d->device, d->device_context, static_cast<HANDLE>(d->lock_ctx));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = surfaceWidth; desc.Height = surfaceHeight;
    desc.MipLevels = desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_NV12; desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT; desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    charge_ = static_cast<std::size_t>(surfaceWidth) * surfaceHeight * 2;
    pool_ = std::make_unique<D3D11Pool>(gate, desc, 256ULL * 1024 * 1024, 32, charge_);
    const auto* decoder = avcodec_find_decoder(AV_CODEC_ID_H264);
    if (!decoder) throw std::runtime_error("MPC H264 decoder unavailable");
    codec_.reset(avcodec_alloc_context3(decoder));
    if (!codec_ || avcodec_parameters_to_context(codec_.get(), &parameters) < 0)
        throw std::runtime_error("Bounce codec parameters");
    codec_->hw_device_ctx = av_buffer_ref(device_.get());
    if (!codec_->hw_device_ctx) throw std::bad_alloc();
    codec_->get_format = SelectFormat;
    codec_->pkt_timebase = {1, 10000000};
    codec_->thread_count = 1;
    if (avcodec_open2(codec_.get(), decoder, nullptr) < 0)
        throw std::runtime_error("Bounce codec open failed");
}

MpcNativeBounceDecoder::~MpcNativeBounceDecoder() = default;

Window<D3D11Pool::Lease> MpcNativeBounceDecoder::Decode(const IndexedGop& group,
    const WindowRequest& request, const std::atomic_bool& cancel)
{
    return decode_native_gop(codec_.get(), *pool_, group, request, charge_, cancel);
}
}
