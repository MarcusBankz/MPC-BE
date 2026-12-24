param(
 [Parameter(Mandatory=$true)][string]$MpcRoot,
 [Parameter(Mandatory=$true)][string]$FFmpegInclude,
 [Parameter(Mandatory=$true)][string[]]$FFmpegLibraries,
 [string]$FFmpegBin="",
 [string]$BuildDir="build-win",
 [switch]$RunHardware,
 [switch]$UHD
)
$ErrorActionPreference='Stop'
Set-Location $PSScriptRoot
$mpc=(Resolve-Path $MpcRoot).Path
$include=(Resolve-Path $FFmpegInclude).Path
$libs=($FFmpegLibraries | ForEach-Object {(Resolve-Path $_).Path}) -join ';'
$iface=Join-Path $mpc 'src/filters/transform/MPCVideoDec/D3D11Decoder'
if (!(Test-Path (Join-Path $iface 'ID3DVideoMemoryConfiguration.h'))) {throw 'MPC interface header missing'}
if ($FFmpegBin) {$env:Path=(Resolve-Path $FFmpegBin).Path+';'+$env:Path}
function CheckExit {if ($LASTEXITCODE -ne 0) {throw "Command failed with exit $LASTEXITCODE"}}
cmake -S . -B $BuildDir -A x64 -DMPCNX_BUILD_NATIVE_GPU=ON -DMPCNX_TEST_FFMPEG_REFERENCE=ON "-DFFMPEG_INCLUDE_DIR=$include" "-DFFMPEG_LIBRARIES=$libs" "-DMPC_D3D11_INCLUDE=$iface"
CheckExit
cmake --build $BuildDir --config Release --parallel
CheckExit
ctest --test-dir $BuildDir -C Release --output-on-failure
CheckExit
if ($RunHardware) {
 & (Join-Path $BuildDir 'Release/windows_smoke.exe')
 CheckExit
 $exe=Join-Path $BuildDir 'Release/native_gpu_smoke.exe'
 $extra=@();if ($UHD) {$extra+= '--uhd'}
 python validate_hardware.py --exe $exe --out (Join-Path $BuildDir 'hardware-results') @extra
 CheckExit
}
