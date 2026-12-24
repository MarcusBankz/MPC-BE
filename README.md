# MPC-NX — native GPU Bounce prototype, phase 2

Read-only source baseline: MPC-NX `1ef3c4e647b24d2a766785cad786e9c45a335897`, FrankyRenderer `182d8e6627e19472820430399e91a10bae4cd70b`, GStreamer `9da71ef7ad947075f73583937d7f6ee87d6fb77f`. Local standalone code only; not a player patch. Original phase 1 model and tests retained. GStreamer logic is inspiration, not copied source.

## Contents
- `bounce_queue.hpp`, `test.cpp`: original scheduling model.
- `lease_pool.hpp`: portable bounded reusable-resource pool. Counts allocated slots, not merely queued frames; outstanding leases survive pool close/destruction; completion hook on last lease release, pending fence blocks reuse; failed fence quarantines slot. All operations serialize on pool mutex. Resource factory/poll callbacks must not reenter pool. Budget is a caller-defined charge, not actual VRAM measurements.
- `reverse_gop.hpp`: isolated reader/decoder interface and sealed-window validation. Complete window must be certified by backend; checks ordering, range, duplicates, generation and declared frame count. Does not read compressed packets or decode actual GOPs yet.
- `d3d11_pool.hpp`: Windows-only same-device NV12/P010 GPU-to-GPU texture copy, independent slots, event queries and shared immediate-context mutex. No CPU staging readback. No external dependencies beyond Windows SDK.
- `d3d11_sample.hpp`: minimal COM `IMediaSample` / `IMediaSampleD3D11` adapter retaining texture lease, timestamps and basic flags. Requires real MPC `ID3DVideoMemoryConfiguration.h` (not redistributed).
- `windows_smoke.cpp`: proposed Windows hardware/COM smoke test; not executed or compiled here. Tests copy submission, not pixel correctness or actual rendering.
- `CMakeLists.txt`: portable tests and optional Windows target.

## Validation
GCC and Clang C++17 strict-warning builds passed both portable tests. GCC ASan+UBSan passed the new model tests. Windows SDK, MSVC, GPU hardware and actual renderer were unavailable; Windows-only code is uncompiled and unverified. No claim of functional playback or production integration.

```
cmake -S . -B build
cmake --build build
ctest --test-dir build --output-on-failure
```
On Windows with MPC source checkout and MSVC developer shell, add `-DMPC_D3D11_INCLUDE=C:/path/to/MPC-NX/src/filters/transform/MPCVideoDec/D3D11Decoder` to configure, build with `--config Release`, run ctest with `-C Release`. Hardware NV12 texture support required. Inspect compiler/API errors before making any app changes.

## Integration contract and blockers
1. Existing `CD3D11MediaSample` retains AVFrame/allocator and exposes texture plus slice. `CD3D11Decoder::DeliverFrame` sets sample time, type flags and side data then delivers on output pin. Do not retain arbitrary numbers of decoder samples: the finite allocator pool may starve. Copy to independent same-device textures before releasing original sample; ensure original decoder cannot overwrite the source before the copy executes. Shared immediate context ordering and decoder/renderer mutex contract must be verified against actual host, including native decoder work submission and any cross-context execution.
2. Pool holds all slots (including pending/free/quarantined), so reusable allocations stay bounded for one pool. Charge conservative aligned estimated bytes per texture; actual driver allocations, codec references, renderer memory, query resources and multiple generations are excluded. Do not create a new pool until old outstanding leases and GPU work are drained, or use a shared cross-generation budget. A device-loss/fence error stops reuse; fallback, stop submission, drain/teardown and rebuild only after host confirms safety. Pool destructor is not a GPU-idle barrier. `close` prevents new acquisition only.
3. Last lease release inserts D3D11 EVENT query; slot reusable only after GetData confirms completion. Consumer must retain sample until all uses have been submitted on the same immediate context. `GetD3D11Texture` returns COM reference, but a texture COM reference does not prevent slot reuse. Validate FrankyRenderer backend import and asynchronous queues against this rule; if not satisfied, implement explicit retirement callback/fence from renderer. All pool callbacks acquire shared GPU mutex; never invoke pool acquire/release/close while holding that mutex or from code reentering the pool. Audit lock ordering, avoid blocking render thread, and handle timeouts. Do not submit deferred-context work or external-device textures. No shared-handle import or CUDA interop implemented.
4. Adapter is deliberately minimal, supports a fixed progressive test format only. It does NOT implement `IMediaSample2`, side-data interfaces, HDR/Dolby Vision metadata, dynamic media type or field flags. The actual renderer may require these interfaces; check before any integration. Production adapter should extend existing side-data sample/allocator patterns, preserve stream flags, color/HDR metadata, actual PTS and timing. Start with SDR progressive NV12 local H.264. Renderer must receive negotiated matching media type/device and a single serialized output producer. Do not inject into live graph before these requirements pass.
5. Reverse decoder interface is not a backend. Implement isolated indexed local-file reader, valid random access points, original DTS/dependency order, delayed frame drain, original PTS mapping, open-GOP overlap and cancellation. Bound compressed packet bytes, decode work/time, decoder references and independent output surfaces. Validate complete windows; split/re-decode or use existing fallback on excess dependency length. Model uses half-open windows; actual inclusive A/B policy must be reconciled without duplicate endpoints. No decoder switching at boundaries; separate preparation context only if required. No full-segment RAM cache.
6. Scheduler from phase 1 tracks dequeue, not actual display; requires presentation acknowledgment, deadline/backpressure, rate scaling, media clock mapping, prepared-window handoff and audio mute/resume logic. Keep existing reverse-seek fallback and pass counts; do not remove renderer cache path until validated replacement. Fallback at last confirmed media position, no stale outputs across generation changes.
7. Independent GStreamer comparison remains pending: pinned Windows build, actual positive/negative segment seeks, D3D11 memory caps, appsink sample lifetime, benchmark direction gap and frame pacing. Do not conflate GStreamer native reverse capability with seamless transitions. See PHASE1_README for test matrix. No dependency/license selection finalized.

## Next gate
Build and run Windows smoke test, verify actual renderer accepts the sample contract and releases GPU leases correctly, then implement isolated real H.264 GOP decode and compare against baseline. Only after these pass should a branch patch be reviewed and separately authorized. No remote repository or PMS modifications.

CMake Release configure/build and both CTest targets also passed after correcting an initial reserved target-name error.
