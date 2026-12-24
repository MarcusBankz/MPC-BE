param([switch]$UHD)
$ErrorActionPreference = 'Stop'
Set-Location -LiteralPath $PSScriptRoot
$env:Path = "$PSScriptRoot;$PSScriptRoot\python;$env:Path"
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss-fff'
$out = Join-Path $PSScriptRoot "results-$stamp"
New-Item -ItemType Directory -Path $out | Out-Null
$rc = 1
try {
    foreach ($f in @('python\python.exe','ffmpeg.exe','ffprobe.exe','native_gpu_smoke.exe','native_index_smoke.exe','validate_hardware.py','reverse_h264.py')) {
        if (!(Test-Path -LiteralPath $f -PathType Leaf)) { throw "Missing package file: $f" }
    }
    $extra = @()
    if ($UHD) { $extra += '--uhd' }
    & .\python\python.exe -u .\validate_hardware.py --exe .\native_gpu_smoke.exe --out $out @extra 2>&1 | Tee-Object -FilePath (Join-Path $out 'console.txt')
    $rc = $LASTEXITCODE
} catch {
    $_ | Out-String | Add-Content (Join-Path $out 'launcher-error.txt')
    Write-Host $_
} finally {
    "ExitCode=$rc" | Set-Content (Join-Path $out 'exit-code.txt')
    if (Test-Path .\BUILD-INFO.txt) { Copy-Item .\BUILD-INFO.txt $out }
    $zip = "$out.zip"
    Compress-Archive -Path (Join-Path $out '*') -DestinationPath $zip
    Write-Host "Results archive: $zip"
}
exit $rc
