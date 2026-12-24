# Phase 8A — MPC-native decoder adapter

Hardware gate: user results archive results-20261224-011712-309.zip, build 51539043296, 5 runs x 268 samples, zero reported failures. 1080p60 sampled local memory 111104000 bytes; pool charge 50135040 bytes; turns 15428/15345 us. No actual presentation or HD hash test.

The player bundles libavcodec 63.25.102 with MPC-specific D3D11 device fields and no libavformat tree. The standalone packet-indexer cannot link unchanged. The new MpcNativeBounceDecoder translation unit is built by MPCVideoDec.vcxproj using the existing static FFmpeg project reference, not stock DLLs. It accepts prevalidated GOPs from a future splitter adapter, creates a separate H264 codec, retains the shared device context, and uses the validated bounded pool and native GOP code.

This is a compile/integration substrate only. No live caller, no packet reader, no renderer delivery, no activation UI or change to UpdateBounce. The experimental Compact x64 artifact is labelled ABI-Compile-Only; it must not be represented as a GPU Bounce-enabled player. Static-library compilation is not proof that the unreferenced adapter is linked or operational. Subsequent work must verify linkage, the fork's hardware decode path, actual device mutex lifetime, source packet indexing, generation cancellation, renderer ownership and side-data, and presentation acknowledgement. Preserve existing reverse-seek fallback and pass counting.

The experimental branch's Compact workflow builds portable x64 only and excludes mpc-be64.ini. Original development branch remains untouched.
