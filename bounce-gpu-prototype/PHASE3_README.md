# MPC-NX Bounce prototype — Phase 3

## Scope and evidence
Local standalone source package, not an MPC-NX patch or Windows build. Phase 1/2 source and tests are retained. No remote repository modifications. Native integration is pinned conceptually to MPC-NX 1ef3c4e647b24d2a766785cad786e9c45a335897 and FrankyRenderer 182d8e6627e19472820430399e91a10bae4cd70b; GStreamer reverse algorithm reference 9da71ef7ad947075f73583937d7f6ee87d6fb77f. These were verified during the preceding investigation, not newly queried in this phase.

## Implemented and locally exercised
`reverse_h264.py` is a Python 3 reference backend using FFprobe and FFmpeg executables. It probes the selected video stream and builds a bounded packet index (PTS, DTS, byte position, size, duration, key flags). It selects only independent groups intersecting a requested half-open window [lo,hi), reads the actual compressed bytes at indexed offsets, converts AVC length-prefixed NAL units to Annex B, prepends SPS/PPS, requires an IDR at each selected GOP start, decodes in DTS order through FFmpeg and drains at EOF. It maps display-order frames to sorted indexed PTS, checks decoded frame count and returns selected frames descending by PTS, with generation and source duration. Cancellation terminates an active subprocess, rejects partial results and checks source identity. No decoded temporary files are created.

Test input is restricted to local, zero-start, progressive, 8-bit YUV420P avc1 MP4 with independent IDR GOPs, one picture per packet and unique PTS. Overlapping GOP presentation ranges and non-IDR random access are unsupported. Frame count matching alone does not prove packet-to-picture timestamp association on arbitrary malformed or unusual streams. No claim of support for MKV, open GOP, recovery points, H.264 field pictures, HDR, HEVC, AV1, edit-list complexities, midstream parameter changes or corrupt streams. Treat unsupported inputs as fallback candidates. Indexing scans packet metadata across the file; it is not a lazy production keyframe index. Input must remain immutable during the operation; size/mtime/inode checks are not a cryptographic content guarantee.

### Resource controls
Default limits: 8 MiB per ffprobe JSON output, 120 dependency frames per request, 16 MiB conservative Annex B packet payload estimate, 256 MiB conservative raw frame payload budget (2x total dependency-frame payload for decoded scratch and retained copies). Individual GOP outputs and subprocess stderr are bounded, and subprocesses have cancellation/timeout controls. These limits are NOT a hard process RSS cap: Python object overhead, buffer growth, FFmpeg internal decoder buffers, driver allocations and process memory are excluded. The software reference does use temporary system RAM for bounded decoded frames; it is an oracle and not the intended production memory architecture. It avoids full-segment RAM caching by requesting limited windows, but a short segment may fit within one window. Caller must release each returned window before accumulating another; there is no cross-window global Python memory accounting. Subprocesses are relaunched per GOP, which is inappropriate for seamless production direction changes.

### Run
Dependencies: Python 3, FFmpeg/FFprobe with libx264 for fixture creation, C++17 compiler and CMake for inherited tests. No Python packages needed.

```
python test_reverse_h264.py
cmake -S . -B build -DMPCNX_TEST_FFMPEG_REFERENCE=ON
cmake --build build
ctest --test-dir build --output-on-failure
```

Tests create temporary CFR, VFR and open-GOP fixtures. Each of 90 CFR and 90 VFR decoded frames is compared by SHA-256 with conventional forward decode, including B-frame reordering and partial-GOP windows. Tests also check byte/frame/index budget rejection, pre-cancellation, in-flight child cancellation, open-GOP rejection and source-change rejection. In-flight test verifies subprocess cancellation specifically, not Windows hardware cancellation. Logs in validation/.

## Native D3D11 candidate (uncompiled)
`native_reverse_d3d11.hpp` provides an in-process libavcodec send/receive/drain loop for a dedicated preconfigured D3D11 H.264 decoder context. It accepts verified indexed GOP packets with timestamps rescaled to 100ns ticks and an expected PTS/duration map. It verifies decoder output PTS, copies selected AV_PIX_FMT_D3D11 texture slices into the Phase 2 same-device bounded texture pool, releases decoder-owned AVFrames promptly, and seals a complete reverse window. The scheduler and sample adapter can then deliver leases with monotonic presentation timestamps while retaining source PTS separately. It is intentionally not attached to the running graph. The header is not compiled in Linux; FFmpeg development headers and Windows SDK are absent. It requires a host adapter to construct and configure the codec context, read and validate the indexed packet groups, preserve codec extradata, synchronize device access and supply accurate duration metadata. It does not yet implement production asynchronous cancellation of a blocking driver call or hardware resource recovery.

## Integration gates
1. Build native candidate in a Windows x64 test target against the exact MPC FFmpeg version and D3D11 headers. Validate same-device textures and sample lifetime until actual GPU completion, including flush, cancellation and device loss. Existing Phase 2 sample lacks IMediaSample2 and full metadata. Verify renderer import does not retain the texture beyond sample lease or use a different/deferred context without synchronization.
2. Implement native container reader/index adapter (initial MP4 AVC, IDR only); test exact PTS and pixels vs software oracle. Validate actual decoded frame order and metadata. Avoid global graph seek/negative SetRate.
3. Integrate persistent preparation context, bounded prefetch, active generation, monotonically increasing graph presentation time, A/B source cursor and audio behavior (retain current reverse silence unless user explicitly approves another mode). Do not change normal playback or pass accounting. On unsupported codec, budget exhaustion, deadline miss or renderer/device failure, revert to the existing reverse-seek implementation from the current media cursor, without double-counting a pass. This fallback is a design requirement, not implemented in this standalone package.
4. Windows acceptance: 1080p and 4K H.264 CFR/VFR, short/long GOP, 24/30/60fps; compare actual presented source PTS and hashes; measure p50/p95/p99 frame interval, max boundary gap, dropped/repeated frames, RAM/VRAM high-water marks, queue stalls, and seek/stop/close cancellation. Confirm native playback, shader path, A/B counts and settings unaffected. Do not infer runtime acceptance from compilation.
5. Keep GStreamer independent comparison: test negative rate on GStreamer D3D11 hardware pipeline and measure equivalent frame pacing and memory, then assess adapter to IMediaSampleD3D11. No GStreamer source copied, dependency added or comparison executed in Phase 3.

## Status
Reference packet decoding tested; native D3D11 code prepared but not built; integration and GStreamer comparison pending. No portable MPC-NX application artifact produced.
