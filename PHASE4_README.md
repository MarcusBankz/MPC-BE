# Phase 4 — native packet acquisition and predictive scheduling

Cumulative standalone prototype, not a patch to MPC-NX. Prior phase files and tests are preserved. Source integration references remain the previously verified MPC-NX 1ef3c4e, FrankyRenderer 182d8e6 and GStreamer 9da71ef revisions. No fresh remote inspection or publication was needed for this local work.

## New code

- `predictive_bounce.hpp`: owner-thread A→B→A→B pass scheduler, prefetch of at most two chunks plus one issued frame, one outstanding preparation job, monotonically increasing presentation timestamps, independent source PTS, exact expected-window validation, endpoint deduplication, explicit presentation acknowledgement, failure state and last acknowledged media cursor. Requires at least two indexed pictures. Uses 1× timing and a half-open source range supplied by the host. A selected endpoint is a frame PTS, not an arbitrary seek time. No measured real-time guarantee.
- `predictive_worker.hpp`: one background decoding job, cancellation, nonblocking polling, explicit join. Only a single worker uses the decoder. The host must cancel and retire the worker before replacing the coordinator, source or decoder (request serials are coordinator-local). Destruction may block on a driver or file read; never join on the UI thread. No automatic deadline or playback graph switch. Host must call fail() on deadline miss and use last acknowledged media cursor/direction and existing pass count to enter fallback.
- `native_packet_index.hpp`: native libavformat local file scanner; validates strict zero-start progressive 8-bit avc1 MP4, bounded packet count and per-packet bytes, unique PTS, monotonic DTS, valid AVC NAL lengths, IDR key packets, nonoverlapping presentation groups; records offsets and payload fingerprints. Reads compressed GOP payloads on demand with aggregate packet/dependency budgets, exact offset and fingerprint checks, source size/mtime validation, timestamps in 100ns units, and cancellation checks. Keeps codec extradata through AVCodecParameters. FNV-1a fingerprint is noncryptographic; source must remain immutable. The index is a full metadata scan, not lazy seeking; internal libavformat allocations and packet side-data are not supported by the external budget. Rejects side-data-bearing packets, open GOPs and unsupported formats. Packet-to-frame PTS completeness still requires native decoder validation.
- `persistent_native_d3d11.hpp`: owns one independent libavcodec H.264 context across GOP requests, initialized from codec parameters and host-supplied shared D3D11 AVHWDeviceContext. Selects native D3D11 output only, uses Phase 3 send/receive/drain loop, flushes codec state between independent GOPs (does not re-open the codec for each job), copies selected textures into the bounded Phase 2 pool. No CPU readback in the candidate. Hardware surface counts and dimensions are negotiated by the decoder and not included in the pool's charged byte limit. The existing active graph is untouched.
- `native_index_smoke.cpp` and `native_gpu_smoke.cpp`: optional build targets for native packet readback and same-device hardware texture/sample scheduling. The GPU harness creates a standalone hardware device and explicit shared mutex, assumes 16-pixel padded NV12 surfaces, and fails if the actual format/dimensions are incompatible. It does not present to a renderer, compare GPU pixel hashes or prove frame timing. Its acknowledgement means sample inspection, not display. It runs synchronously to isolate native API correctness before adding asynchronous real-time scheduling.
- `plan_trace.cpp`, `test_predictive.cpp`, `test_phase4_reference.py`: portable ordering, worker cancellation and software-reference checks. The Python reference test drives actual Phase 3 decoder windows from a C++ schedule trace and compares every returned frame against conventional forward decoding; it uses temporary bounded RAM and subprocess decoding, not the native backend. The trace uses mock leases; it is not an integrated hardware pipeline.

## Local evidence

GCC CMake/CTest: five suites pass (inherited queue, GPU model, predictive scheduler/worker, original H.264 reference, predictive reference). Clang: three C++ suites pass. Two 90-frame generated 160x96 H.264 MP4 fixtures with B-frames, one CFR and one VFR; choose a range of 83 frames inside GOPs. Each produces 247 scheduled frame events over A→B→A→B, 24 decoded windows, all source PTS, durations, hashes and presentation clocks match. 494 events across both tests, not 494 unique frames. Tests are offline, not frame-rate benchmarks. See validation logs. No FFmpeg development headers or Windows SDK available: native reader/context/smoke targets remain uncompiled and untested. Prior phase model test results are retained as historical records, not rerun sanitizer evidence for this phase.

## Build

Portable local tests:

```
cmake -S . -B build -DMPCNX_TEST_FFMPEG_REFERENCE=ON
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

For Windows x64, use Visual Studio Developer PowerShell and matching FFmpeg headers/libs (including transitive static dependencies if required). Use the actual MPC `ID3DVideoMemoryConfiguration.h` directory. Example placeholders:

```
cmake -S . -B build-win -A x64 -DMPCNX_BUILD_NATIVE_GPU=ON -DFFMPEG_INCLUDE_DIR=C:/ffmpeg/include '-DFFMPEG_LIBRARIES=C:/ffmpeg/lib/avformat.lib;C:/ffmpeg/lib/avcodec.lib;C:/ffmpeg/lib/avutil.lib' -DMPC_D3D11_INCLUDE=C:/MPC-NX/src/filters/transform/MPCVideoDec/D3D11Decoder
cmake --build build-win --config Release
.\build-win\Release\native_index_smoke.exe C:\fixtures\closed-gop.mp4
.\build-win\Release\native_gpu_smoke.exe C:\fixtures\closed-gop.mp4
```

Use `MPCNX_BUILD_NATIVE_INDEX=ON` alone on a host with matching libavformat/libavcodec/libavutil development files. Neither optional target has been compiled here. Existing `windows_smoke` tests the Phase 2 pool independently. Do not treat successful build as renderer acceptance.

## Integration and validation gates

1. Compile native index and GPU targets against actual MPC FFmpeg build; fix ABI/version/include/layout mismatches. Compare native index PTS, duration, bytes and IDR grouping against Phase 3; verify native decoded hashes on controlled fixtures via test-only readback. Test 1080p/4K, 24/30/60fps, VFR, long GOPs, unsupported/corrupt files, cancel and device loss. Measure actual allocated surfaces, VRAM and RAM, not only pool charges.
2. Confirm D3D11 device and immediate-context synchronization with FrankyRenderer, including decoder/renderer shared mutex lifetime, sample/texture ownership and lock-order constraints. Preserve HDR and field metadata, IMediaSample2 requirements, media-type changes, color range, shader behavior. The existing minimal sample adapter is progressive NV12/P010 only; other formats remain fallback.
3. Bind the scheduler to the actual graph and A/B controller: map source time to renderer clock, prepare before B/A, maintain audio policy (reverse silent), add actual renderer presentation acknowledgement, deadline detection and generation invalidation, preserve A→B→A→B pass accounting and settings. The standalone model does not perform graph handoff or replace the existing reverse-seek fallback. Never count a pass twice on failure. Evaluate variable frame-duration convention and speed scaling before enabling non-1× playback.
4. Compare standalone GStreamer D3D11/NVDEC forward/reverse playback (separate prototype; no dependencies added) using identical fixtures and memory/frame-pacing metrics. Do not replace the native decoder or renderer solely on the basis of offline correctness.
5. Acceptance targets (proposed, not measured): no full-segment RAM cache, bounded GPU storage, no decoder replacement or renderer reinit at direction changes, ≤ one source frame interval boundary gap at 1×, full frame sequence with no unintended duplicate endpoints, unchanged ordinary playback. Report p50/p95/p99 intervals and max gap, actual memory, dropped frames, cancellation latency and renderer compatibility. User Windows runtime validation required.

## Status

Offline predictive scheduling validated; native acquisition and persistent GPU decoding source prepared, compilation and real-time delivery not verified. No app or PMS changes, no build published. GStreamer comparison and existing reverse-seek fallback preserved as design requirements, not implemented by this package.
