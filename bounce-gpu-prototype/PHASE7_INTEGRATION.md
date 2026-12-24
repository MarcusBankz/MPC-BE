# Phase 7 — player integration preparation (not enabled)

Baseline application revision: 1ef3c4e647b24d2a766785cad786e9c45a335897.
Standalone Windows compile evidence: 1a8fed767842aa140b40ef0b6c5cc988a17495de,
Actions run 51525560775; four model tests passed. Hardware results pending.

## Verified integration points

- src/apps/mplayerc/MainFrm.cpp: ReleaseBounceCache, ResetBounce and UpdateBounce
  around lines 23190–23305. Current cache-first, reverse-seek fallback and Return
  phase are preserved. Existing second-B handling controls pass counting.
- src/filters/transform/MPCVideoDec/D3D11Decoder/D3D11Decoder.cpp: PostConnect
  activates same-device renderer sharing; AdditionaDecoderInit configures the
  existing decoder's custom hardware context; DeliverFrame sets timestamps,
  reconnects media type as necessary, adds frame side data and delivers samples.
- ID3DVideoMemoryConfiguration.h: sample lifetime controls texture reuse.
  The current prototype TextureSample lacks IMediaSample2 and MPC side data.

## Integration sequence and gates

1. Obtain real GPU harness traces; reject unsupported source/device/geometry,
   check hashes, timing and memory. Do not promote a compile-only result.
2. Build against the actual MPC fork FFmpeg headers and libraries. Do not load
   stock FFmpeg DLLs into the player or replace its active codec context.
   Validate a separate native decode context sharing the active D3D11 device
   and lock, including actual texture format/geometry and resource lifetime.
3. Add an opt-in internal controller with generation-based cancellation and
   readiness status. Prepare windows during forward playback; keep normal
   graph delivery until ownership is transferred at B. Avoid UI-thread decode
   and avoid concurrent delivery on the same output pin.
4. Establish renderer-backed completion and source/presentation timestamp
   mapping, media type and side-data compatibility. Restrict initial feature
   to verified progressive 8-bit H264 MP4. Unsupported inputs retain fallback.
   Do not treat IMediaSample release or Deliver success as actual presentation.
5. Integrate at UpdateBounce only after readiness, with bounded failure handling,
   cancellation on seek/range change/stop/device reset, and return to existing
   reverse-seek path at the current media position. Preserve audio/rate settings,
   A-B-A-B counting and playlist handoff.
6. Enable a dedicated Compact x64 portable workflow only once player code is
   ready. Existing compact-x64.yml uses build.bat Build x64 Release VS2022 Zip
   NoWait; adapt on experimental branch with explicit no-installer and no
   mpc-be64.ini checks. Never replace development branch artifacts.
7. Compare actual displayed frames and transition gaps with FrankyRenderer and
   another supported renderer; preserve separate GStreamer alternative.

No application source changes are included in this preparation.
