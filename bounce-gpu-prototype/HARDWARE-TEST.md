# MPC-NX Bounce GPU hardware validation — portable x64

Extract the entire ZIP into a writable folder. Double-click Run-Hardware-Test.cmd.
No installation, Python installation, FFmpeg installation, administrator rights or
MPC-NX configuration changes are intended. Windows 10/11 x64 and a hardware
D3D11-capable GPU/driver are required. The Microsoft VC++ runtime is bundled
if needed by the compiled binaries. This is a console test, not a media player.

The harness creates synthetic H.264 MP4 fixtures (160x96 CFR/VFR and 1080p60),
checks native indexing, verifies small-frame hashes, records sample timing and
sampled process/GPU memory, and produces results-*.zip beside the launcher.
Send the ZIP even if the test fails. Optional 4K60: Run-Hardware-Test.cmd -UHD.
The default adapter is selected by Windows; adapter vendor/device is logged.
Close other GPU-intensive programs for repeatable results.

No personal videos are read. No network access is needed during the test.
The launcher does not upload results. Test scope is GPU sample consumption,
not actual renderer presentation. A successful test does not prove full-player
integration, HDR support or compatibility with MPC's modified FFmpeg ABI.
Known limitation: decoder surface alignment can differ from the initial pool
geometry; mismatch diagnostics are collected rather than silently ignored.
