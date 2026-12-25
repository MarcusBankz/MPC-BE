#include "stdafx.h"
#include "MpcNativeBounceDecoder.h"
#include "../../../../../bounce-gpu-prototype/d3d11_sample.hpp"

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

HRESULT MpcNativeBounceDecoder::CreateOutputSample(const Scheduled<D3D11Pool::Lease>& scheduled,
    std::uint64_t generation, Tick previousStop, bool discontinuity, IMediaSample** out)
{
    if (!out) return E_POINTER;
    *out = nullptr;
    const auto& f = scheduled.frame;
    if (!f.surface || f.generation != generation || f.pts < 0 || f.duration <= 0 ||
        previousStop < 0 || scheduled.start < previousStop || scheduled.stop <= scheduled.start)
        return E_INVALIDARG;
    CComPtr<IMediaSample> sample;
    HRESULT hr = TextureSample::Create(f.surface, &sample);
    if (FAILED(hr)) return hr;
    REFERENCE_TIME start = scheduled.start, stop = scheduled.stop;
    if (FAILED(hr = sample->SetTime(&start, &stop))) return hr;
    if (FAILED(hr = sample->SetMediaTime(nullptr, nullptr))) return hr;
    if (FAILED(hr = sample->SetDiscontinuity(discontinuity))) return hr;
    if (FAILED(hr = sample->SetSyncPoint(TRUE))) return hr;
    if (FAILED(hr = sample->SetPreroll(FALSE))) return hr;
    *out = sample.Detach();
    return S_OK;
}


Window<D3D11Pool::Lease> MpcNativeBounceDecoder::Decode(const IndexedGop& group,
    const WindowRequest& request, const std::atomic_bool& cancel)
{
    return decode_native_gop(codec_.get(), *pool_, group, request, charge_, cancel);
}
 
#ifdef _LIB
Window<D3D11Pool::Lease> MpcNativeBounceDecoder::DecodeAt(BounceMp4Reader& reader,
    Tick mediaTime, const WindowRequest& request, const std::atomic_bool& cancel, Tick& groupStart, bool withCache)
{
    using W = Window<D3D11Pool::Lease>;
    if (cancel.load()) return W{WindowStatus::Cancelled, {}};
    if (request.lo < 0 || request.hi <= request.lo ||
        mediaTime < request.lo || mediaTime >= request.hi ||
        !request.maxFrames || !request.maxPacketBytes)
        return W{WindowStatus::Unsupported, {}};
    BouncePacketGroup source;
    try {
        switch (reader.ReadGroup(mediaTime, request.maxFrames, request.maxPacketBytes, cancel, source)) {
        case PacketReadResult::Complete: break;
        case PacketReadResult::Cancelled: return W{WindowStatus::Cancelled, {}};
        case PacketReadResult::BudgetExceeded: return W{WindowStatus::BudgetExceeded, {}};
        case PacketReadResult::Unsupported: return W{WindowStatus::Unsupported, {}};
        default: return W{WindowStatus::DecodeError, {}};
        }
        struct FreePacket { void operator()(AVPacket* p) const { av_packet_free(&p); } };
        std::vector<std::unique_ptr<AVPacket, FreePacket>> owners;
        IndexedGop group;
        owners.reserve(source.packets.size());
        group.packets.reserve(source.packets.size());
        for (auto& item : source.packets) {
            if (cancel.load()) return W{WindowStatus::Cancelled, {}};
            if (item.bytes.empty() || item.bytes.size() > static_cast<size_t>(INT_MAX) ||
                !group.expected.emplace(item.pts, item.duration).second)
                return W{WindowStatus::Unsupported, {}};
            std::unique_ptr<AVPacket, FreePacket> p(av_packet_alloc());
            if (!p || av_new_packet(p.get(), static_cast<int>(item.bytes.size())) < 0)
                return W{WindowStatus::DecodeError, {}};
            memcpy(p->data, item.bytes.data(), item.bytes.size());
            p->pts = item.pts;
            p->dts = item.dts;
            p->duration = item.duration;
            if (item.key) p->flags |= AV_PKT_FLAG_KEY;
            // av_new_packet supplies FFmpeg's required zero input padding.
            group.packets.push_back(p.get());
            owners.push_back(std::move(p));
            std::vector<unsigned char>().swap(item.bytes);
        }
        if (!source.packets.empty()) groupStart = source.packets.front().pts;
        // The first overlapping request shares 256 MiB and 32 slots with
        // at most 64 MiB / 8 cached frames. Check actual indexed VFR counts
        // before allocating any GPU output. Limit retained frames before allocation.
        auto output = request;
        if (withCache) {
            // Keep the newest contiguous suffix. Decode all dependencies, then
            // continue strictly below the lowest retained PTS on the next refill.
            const auto limit = (std::min)(std::size_t{24}, std::size_t{192 * 1024 * 1024} / charge_);
            if (!limit) return W{WindowStatus::BudgetExceeded, {}};
            auto it = group.expected.lower_bound(request.hi);
            for (std::size_t count = 0; count < limit && it != group.expected.begin(); ++count) {
                --it;
                if (it->first <= request.lo) break;
                if (count + 1 == limit) output.lo = it->first;
            }
        }
        return Decode(group, output, cancel);
    } catch (...) {
        return W{WindowStatus::DecodeError, {}};
    }
}
NativeBounceWorker::NativeBounceWorker(const wchar_t* path, unsigned track,
    unsigned nalLength, AVBufferRef* device, const AVCodecParameters& parameters,
    UINT width, UINT height)
{
    if (!path || !*path || !track || nalLength < 1 || nalLength > 4 || !device)
        throw std::invalid_argument("invalid Bounce source");
    std::wstring file(path);
    struct FreeDevice { void operator()(AVBufferRef* p) const { av_buffer_unref(&p); } };
    struct FreeParams { void operator()(AVCodecParameters* p) const { avcodec_parameters_free(&p); } };
    std::unique_ptr<AVBufferRef, FreeDevice> retained(av_buffer_ref(device));
    std::unique_ptr<AVCodecParameters, FreeParams> params(avcodec_parameters_alloc());
    if (!retained || !params || avcodec_parameters_copy(params.get(), &parameters) < 0)
        throw std::runtime_error("Bounce worker snapshot");
    thread_ = std::thread([this, file = std::move(file), track, nalLength, width, height,
        retained = std::move(retained), params = std::move(params)]() mutable {
        try {
            BounceMp4Reader reader(file.c_str(), track, nalLength);
            if (!reader.Ready()) throw std::runtime_error("unsupported Bounce MP4");
            MpcNativeBounceDecoder decoder(retained.get(), *params, width, height);
            Tick previousGroup = -1;
            for (;;) {
                Tick target;
                bool withCache;
                WindowRequest request;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    wake_.wait(lock, [this] { return cancel_.load() || queued_; });
                    if (cancel_.load()) break;
                    target = target_; request = request_; withCache = withCache_; queued_ = false;
                }
                Tick groupStart = -1;
                const auto started = GetTickCount64();
                auto result = decoder.DecodeAt(reader, target, request, cancel_, groupStart, withCache);
                const auto elapsed = GetTickCount64() - started;
                {
                    std::lock_guard<std::mutex> lock(mutex_);
                    if (cancel_.load()) break;
                    workMs_ = elapsed;
                    repeatedGroup_ = groupStart >= 0 && groupStart == previousGroup;
                    previousGroup = groupStart;
                    result_ = std::move(result);
                    ready_ = true;
                }
            }
        } catch (...) {
            std::lock_guard<std::mutex> lock(mutex_);
            failed_ = true;
            if (busy_ && !cancel_.load()) {
                result_ = Result{WindowStatus::DecodeError, {}};
                ready_ = true;
            }
        }
    });
}

NativeBounceWorker::~NativeBounceWorker()
{
    Cancel();
    if (thread_.joinable()) thread_.join();
}

void NativeBounceWorker::Cancel() noexcept
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        cancel_.store(true);
    }
    wake_.notify_all();
}

bool NativeBounceWorker::Request(Tick target, const WindowRequest& request, bool withCache)
{
    if (request.lo < 0 || request.hi <= request.lo || target < request.lo ||
        target >= request.hi || !request.generation || !request.maxFrames ||
        request.maxFrames > 512 || !request.maxPacketBytes ||
        request.maxPacketBytes > 64ULL * 1024 * 1024) return false;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cancel_.load() || failed_ || busy_) return false;
        workMs_ = 0;
        repeatedGroup_ = false;
        target_ = target; request_ = request; withCache_ = withCache;
        busy_ = queued_ = true;
    }
    wake_.notify_one();
    return true;
}

bool NativeBounceWorker::Poll(Result& result)
{
    // Move ownership without releasing the caller's old GPU leases under mailbox lock.
    Result local{WindowStatus::Cancelled, {}};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (cancel_.load() || !ready_) return false;
        if (auto* stats = BounceScope::Current()) {
            stats->refillMs = workMs_;
            if (workMs_ > stats->maxRefillMs) stats->maxRefillMs = workMs_;
            if (repeatedGroup_) ++stats->repeatedGroups;
        }
        local = std::move(result_);
        ready_ = busy_ = false;
    }
    result = std::move(local);
    return true;
}

NativeBounceSession::NativeBounceSession(std::unique_ptr<NativeBounceWorker> worker,
    IMpcBouncePresentation* sink, Tick a, Tick b, std::uint64_t generation,
    Tick windowSpan, double rate, ULONGLONG slotLimit)
    : worker_(std::move(worker)), sink_(sink), a_(a), hi_(b), span_(windowSpan),
      last_(b), generation_(generation), rate_(rate), slotLimit_(slotLimit)
{
    if (!worker_ || !sink_ || a < 0 || b <= a || !generation ||
        windowSpan <= 0 || windowSpan > 10000000 || !(rate >= 0.125 && rate <= 8.0))
        throw std::invalid_argument("invalid Bounce session");
}

NativeBounceSession::~NativeBounceSession()
{
    mpcnx::BounceTrace("[Bounce] generation=%llu windows=%llu retained_frames=%llu "
        "demand_wait_ms=%llu max_demand_wait_ms=%llu last_pts=%lld overlaps=%llu stalls=%llu\n",
        static_cast<ULONGLONG>(generation_), windows_, decoded_, refillMs_, longestRefillMs_, last_, overlapped_, stalls_);
    Cancel();
}

HRESULT NativeBounceSession::Begin()
{
    if (active_ || ended_) return VFW_E_WRONG_STATE;
    const HRESULT hr = sink_->BeginBounce(generation_);
    if (hr != S_OK) return Fail(FAILED(hr) ? hr : E_FAIL);
    CComQIPtr<IMpcBounceLead> lead(sink_.p);
    lead_ = lead;
    active_ = true;
    return S_OK;
}

void NativeBounceSession::Cancel() noexcept
{
    // Signal first. Release renderer sample and queued leases before worker join.
    // Worker destructor joins outside all graph, renderer and GPU locks.
    if (worker_) worker_->Cancel();
    if (active_ && sink_) sink_->EndBounce(generation_);
    active_ = false;
    ended_ = true;
    frames_.clear();
    worker_.reset();
    lead_.Release();
    sink_.Release();
}

HRESULT NativeBounceSession::Fail(HRESULT hr) noexcept
{
    Cancel();
    return FAILED(hr) ? hr : E_FAIL;
}

HRESULT NativeBounceSession::RequestWindow(ULONGLONG now)
{
    if (hi_ <= a_) {
        ended_ = true;
        return S_END;
    }
    // Bound decoded textures by the time window and the worker's hard pool cap.
    // Entire dependency GOP may contain up to 512 packets; retained output is
    // only the intersection of this window and the selected GOP.
    request_ = {hi_ - (std::min)(hi_ - a_, span_), hi_, generation_,
                512, 64ULL * 1024 * 1024};
    if (!worker_->Request(hi_ - 1, request_, !!lead_)) {
        if (lead_) {
            leadRequestFailed_ = true;
            return S_FALSE;
        }
        return Fail(BounceError(generation_, "worker-request", E_FAIL));
    }
    prefetched_ = lead_ || index_ < frames_.size();
    if (prefetched_) ++overlapped_;
    requestedAt_ = now;
    waiting_ = true;
    return S_FALSE;
}

HRESULT NativeBounceSession::TickPlayback(ULONGLONG now, Tick* acknowledgedPts)
{
    if (!acknowledgedPts) return E_POINTER;
    *acknowledgedPts = last_;
    if (!active_) return VFW_E_WRONG_STATE;
    if (ended_) return S_END;
    try {
        auto* stats = BounceScope::Current();
        if (lead_) {
            if (!leadStarted_) {
                leadStart_ = now;
                leadUpper_ = hi_;
                leadStarted_ = true;
            }
            const double travel = double(now - leadStart_) * rate_ * 10000.0;
            const Tick target = travel >= double(leadUpper_ - a_) ? a_ :
                leadUpper_ - (std::max)(Tick{1}, static_cast<Tick>(travel));
            REFERENCE_TIME confirmed = last_, boundary = -1;
            const HRESULT hr = lead_->PlayBounceLead(generation_, target, &confirmed, &boundary);
            if (confirmed < a_ || confirmed > last_)
                return Fail(BounceError(generation_, "cache-order", E_FAIL));
            *acknowledgedPts = last_ = confirmed;
            if (stats) stats->cacheLead = hr == S_OK;
            if (hr == S_OK) {
                if (!waiting_ && !leadRequestFailed_ && boundary > a_ && boundary <= last_ && boundary < leadUpper_) {
                    hi_ = boundary;
                    return RequestWindow(now);
                }
                return S_FALSE;
            }
            lead_.Release();
            if (hr != S_FALSE) return Fail(BounceError(generation_, "cache-transfer", hr));
            if (target == a_) {
                ended_ = true;
                return S_END;
            }
            // Keep the final confirmed PTS exclusive even for VFR streams.
            hi_ = last_;
        }
        // Leave two slots for presentation and fences plus the normal
        // half-pool request. Start refilling sooner on larger pools.
        const auto remaining = frames_.size() - index_;
        const auto spare = slotLimit_ >= 4 ? slotLimit_ / 2 - 2 : 0;
        if (!waiting_ && hi_ > a_ && remaining && index_ &&
                (remaining <= spare || remaining <= frames_.size() / 2)) {
            const HRESULT hr = RequestWindow(now);
            if (FAILED(hr)) return hr;
        }
        bool acknowledged = false;
        if (pending_ >= 0) {
            const HRESULT hr = sink_->PollBounce(generation_, pending_);
            if (hr == S_FALSE) {
                return now - pendingAt_ > 500 ? Fail(BounceError(generation_, "ack-timeout", E_FAIL)) : S_FALSE;
            }
            if (hr != S_OK) return Fail(BounceError(generation_, "renderer-poll", hr));
            if (stats) {
                stats->ackMs = now - pendingAt_;
                if (stats->ackMs > stats->maxAckMs) stats->maxAckMs = stats->ackMs;
                ++stats->acknowledgements;
            }
            last_ = pending_;
            pending_ = -1;
            *acknowledgedPts = last_;
            acknowledged = true;
        }
        const HRESULT idle = acknowledged ? S_OK : S_FALSE;
        if (index_ >= frames_.size()) {
            frames_.clear();
            index_ = 0;
            if (!waiting_) {
                const HRESULT hr = RequestWindow(now);
                return FAILED(hr) ? hr : idle;
            }
            NativeBounceWorker::Result result;
            if (!worker_->Poll(result)) {
                // Slow playback may have queued a window seconds in advance.
                // Only time out after its consumer actually needs it.
                if (!blocked_) {
                    blocked_ = true;
                    blockedAt_ = prefetched_ ? now : requestedAt_;
                    if (clock_ != 0) ++stalls_;
                    if (stats) {
                        stats->waiting = true;
                        stats->stalls = stalls_;
                    }
                }
                if (stats && now - blockedAt_ > stats->maxWaitMs) stats->maxWaitMs = now - blockedAt_;
                return now - blockedAt_ > 2000 ? Fail(BounceError(generation_, "window-timeout", E_FAIL)) : idle;
            }
            waiting_ = false;
            if (stats) stats->waiting = false;
            if (prefetched_ && (request_.hi != hi_ || result.status == WindowStatus::BudgetExceeded)) {
                // Late cache redraws may miss the predicted boundary. Rebase
                // on the last confirmed PTS instead of skipping the gap.
                // Dense VFR output may exceed spare slots. Retry once with the
                // old queue drained, without advancing the exclusive boundary.
                if (stats) ++stats->retries;
                blocked_ = false;
                const HRESULT hr = RequestWindow(now);
                return FAILED(hr) ? hr : idle;
            }
            if (!seal(result, request_)) return Fail(BounceError(generation_, "decode-or-seal", E_FAIL));
            // seal orders descending PTS. The lowest actual timestamp becomes
            // the exclusive upper limit of the next dependency window.
            if (result.frames.front().pts >= last_ ||
                result.frames.back().pts >= hi_) return Fail(BounceError(generation_, "window-order", E_FAIL));
            hi_ = result.frames.back().pts;
            const auto elapsed = blocked_ ? now - blockedAt_ : (prefetched_ ? 0ULL : now - requestedAt_);
            blocked_ = false;
            ++windows_;
            decoded_ += result.frames.size();
            refillMs_ += elapsed;
            if (elapsed > longestRefillMs_) longestRefillMs_ = elapsed;
            frames_ = std::move(result.frames);
            if (stats) {
                stats->windows = windows_;
                if (longestRefillMs_ > stats->maxWaitMs) stats->maxWaitMs = longestRefillMs_;
                stats->queued = frames_.size();
            }
        }
        // Schedule the next descending source PTS, including across GOPs.
        // A completed redraw may share this tick with one new submission.
        const Tick next = frames_[index_].pts;
        if (next < a_ || next >= last_) return Fail(BounceError(generation_, "next-pts", E_FAIL));
        double target = double(now);
        if (clock_ != 0) {
            const double gap = double(last_ - next) / (rate_ * 10000.0);
            target = deadline_ + gap;
            // Limit catch-up after delayed callbacks without accumulating
            // ordinary timer rounding error on every frame.
            const double earliest = double(submittedAt_) + gap * 0.5;
            if (double(now) < target || double(now) < earliest) return idle;
            if (double(now) - target > gap) target = double(now);
        }
        // PerformABRepeat seeks to A on return. Let forward playback own
        // that exact frame instead of presenting it twice at the turn.
        if (next == a_) {
            if (acknowledged) return idle;
            ended_ = true;
            return S_END;
        }
        auto frame = std::move(frames_[index_++]);
        if (stats) stats->queued = frames_.size() - index_;
        if (frame.pts < a_ || frame.pts >= last_ || frame.duration <= 0)
            return Fail(BounceError(generation_, "frame-order-or-duration", E_FAIL));
        const auto duration = static_cast<Tick>(frame.duration / rate_);
        if (duration <= 0 || duration > (std::numeric_limits<Tick>::max)() - clock_)
            return Fail(BounceError(generation_, "clock-range", E_FAIL));
        Scheduled<D3D11Pool::Lease> scheduled{std::move(frame), clock_, clock_ + duration};
        CComPtr<IMediaSample> sample;
        const HRESULT create = MpcNativeBounceDecoder::CreateOutputSample(
            scheduled, generation_, clock_, clock_ == 0, &sample);
        if (FAILED(create)) return Fail(BounceError(generation_, "sample", create));
        const Tick pts = scheduled.frame.pts;
        const HRESULT submit = sink_->SubmitBounce(generation_, sample, pts);
        if (submit != S_OK && submit != S_FALSE) return Fail(BounceError(generation_, "submit", submit));
        clock_ = scheduled.stop;
        deadline_ = target;
        submittedAt_ = now;
        if (submit == S_FALSE) {
            pending_ = pts;
            pendingAt_ = now;
            return idle;
        }
        last_ = pts;
        *acknowledgedPts = last_;
        return S_OK;
    } catch (...) {
        return Fail(BounceError(generation_, "tick-exception", E_FAIL));
    }
}
#endif
}
