# Phase 5 — Windows hardware validation preparation

Cumulative standalone prototype; no MPC-NX application patch or publication. This is not a Windows executable. The existing reverse-seek fallback and independent GStreamer comparison remain requirements; neither is replaced by this harness.

## Source audit (read-only, pinned)

- MPC-NX `1ef3c4e647b24d2a766785cad786e9c45a335897`: `D3D11Decoder.cpp` 640–680 and 720–780, `ID3DVideoMemoryConfiguration.h`, `libavutil/hwcontext_d3d11va.h` 40–140. Native device activation, texture+array slice delivery, side-data, media-type updates, recursive context locking. The MPC fork adds `device_name[256]` to its FFmpeg D3D11 device struct; do not mix headers and binary libraries from different builds. The sample adapter uses the actual MPC interface header rather than redefining COM identifiers.
- FrankyRenderer `182d8e6627e19472820430399e91a10bae4cd70b`: `Filter.cpp` 1837–1875, 2058–2090, 2631–2675. Texture import exists, but input state, sample metadata, type negotiation, temporal effects and presentation scheduling still matter. In particular, file metadata lookup is keyed by sample time; retimestamping must not silently lose source metadata. No actual DirectShow renderer connection is created by this package.
- Prior GStreamer source evidence preserved in Phase 4. No GStreamer dependencies introduced.

## Changes

- `lease_pool.hpp`: external create/fence/poll callbacks no longer execute under bookkeeping mutex. Explicit reservation/creating, fencing and polling states prevent duplicate reuse; stable slot addresses; failed creation rolls back charge. This removes one identifiable lock-order hazard, not a proof of global renderer deadlock freedom. Hooks for distinct slots can run concurrently and must be thread-safe. Same-slot hooks remain exclusive.
- `test_pool_locking.cpp`: tests callbacks accessing accounting, failed reservation rollback, and acquisition while fence hook is blocked. CTest timeout guards against deadlock.
- `d3d11_pool.hpp` and `native_reverse_d3d11.hpp`: explicit mismatch diagnostics for incompatible device/format/texture dimensions; still reject rather than silently crop/copy incompatible hardware surfaces. Surface size may be overridden on native harness CLI. This is not a general solution to codec alignment changes.
- `hardware_metrics.hpp`: test-only NV12 staging readback, hashes visible Y, U, V planes in planar order, excluding pitch padding; bounded polling for map completion. DXGI Adapter3 sampled process local/nonlocal usage and budget, plus process working set/private bytes. Pool charge is a separate estimate, not total GPU allocation.
- `native_gpu_smoke.cpp`: asynchronous single-job preparation, bounded sample queue, separate hash and timed sample-consumption modes; monotonic timestamp traces, direction and sample consumption time, memory snapshots. Timing mode avoids pixel readback. Logs hardware adapter IDs. Does not render or measure actual presentation. Worker shutdown can still block in a driver; Python runner imposes process timeout.
- `validate_hardware.py`: generates CFR/VFR 160x96 H.264 fixtures and 1080p60 fixture (optional 4K60); runs native index smoke and GPU tests. Compares small-fixture FNV-1a checksums against software forward decode, exact PTS/durations/order, queue charge cap, sample-consumption intervals, boundary gaps and sampled memory. Larger fixtures timing only. Produces CSV, stderr logs and JSON summary. FNV is a noncryptographic regression checksum, not a cryptographic proof. Timing target is additional boundary delay no greater than one nominal frame interval; total gap can therefore be up to two intervals. A missed target yields a nonzero exit. Missing DXGI support is reported as null, not zero. Sampling can miss peaks.
- `test_hardware_metrics.py`: five synthetic parser tests (not hardware results).
- `build-windows.ps1`: explicit Visual Studio x64 build with supplied matching FFmpeg headers/libraries and actual MPC interface header; optional hardware run. No downloads or automatic dependency installation. GPU smoke is opt-in. The source package does not contain FFmpeg libraries or DLLs.

## Local evidence

First full GCC release run after pool correction: 6/6 CTest suites passed, including both actual software reference suites (19.93 s). Clang release: 4/4 C++ suites passed. Python trace parser: 5/5 tests passed. A later GCC 7-suite rerun, after registering parser with CTest, was interrupted during predictive_reference; first five suites passed, remaining two not completed in that run. The parser was independently run successfully. See logs. No native Windows compilation, GPU decode, readback, actual VRAM measurements, renderer presentation or real transition measurements occurred here. No Windows SDK, FFmpeg development headers or Windows hardware runtime is available in this environment.

## Windows build and hardware test

From Visual Studio Developer PowerShell, with CMake, Python 3, FFmpeg CLI/ffprobe (libx264 enabled), Windows SDK, and matching FFmpeg x64 development headers/import libraries/runtime DLLs installed:

```powershell
.\build-windows.ps1 -MpcRoot C:\MPC-NX -FFmpegInclude C:\ffmpeg\include -FFmpegLibraries @('C:\ffmpeg\lib\avformat.lib','C:\ffmpeg\lib\avcodec.lib','C:\ffmpeg\lib\avutil.lib') -FFmpegBin C:\ffmpeg\bin -RunHardware
```

Paths are placeholders, supply actual matching libraries and static transitive dependencies where applicable. Stock FFmpeg is acceptable for standalone baseline only when all headers/libraries match; MPC fork ABI test requires matching MPC build products. Add `-UHD` to include 4K60. Results in build-win/hardware-results. Default D3D11 device is the system default hardware adapter; verify logged vendor/device against intended GPU. To investigate geometry mismatch use `native_gpu_smoke.exe file.mp4 hash surfaceWidth surfaceHeight` with actual decoder surface dimensions printed by diagnostic. The minimal prototype currently accepts progressive zero-start 8-bit avc1 MP4 with closed IDR GOPs; other content must remain on existing path.

## Remaining gates

1. Actual Windows x64 compilation, dependency/ABI verification and hardware harness execution. Diagnose unsupported driver/codec configuration and decoder texture alignment using native error logs.
2. Verify correct GPU memory ownership, copy ordering, actual resource allocations, cancellation/device loss, metadata/side-data and sample interface requirements. No production CPU readback. Add explicit format/device generation invalidation and renderer-backed completion acknowledgement.
3. Integrate into MPC-NX's real playback graph only after hardware feasibility; preserve audio policy, pass counting, ordinary playback, shader/renderer settings and fallback. Test real presentation with FrankyRenderer and another compatible renderer, compare actual displayed-frame timing and transition gaps. A successful sample-consumption trace is not equivalent to presentation.
4. Independent GStreamer comparison remains outstanding. Keep it separate from native experiments and compare using identical fixtures and measured GPU/CPU memory and frame pacing.
