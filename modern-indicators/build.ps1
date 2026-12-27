param(
    [string]$NativeUrl = "https://local.sunbird/modern-indicators.dll",
    [string]$OutDir = "",
    [switch]$NoDeploy,
    [int]$ChRetKind = 1,
    [int]$DmRetKind = 1
)

$ErrorActionPreference = "Stop"

$projDir   = $PSScriptRoot
$sbData    = "$env:LOCALAPPDATA\DiscordPhoenix\sunbird"
$nativeDir = Join-Path $sbData "native"
$pluginDir = Join-Path $sbData "plugins"

$parentDumps = [IO.Path]::GetFullPath((Join-Path $projDir "..\..\dumps"))
if (-not $NoDeploy -and (Test-Path $parentDumps)) {
    $dumpDir = $parentDumps
} else {
    $dumpDir = Join-Path $projDir ".logs"
}
$logPath = Join-Path $dumpDir "mi_build_log.txt"
New-Item -ItemType Directory -Force $dumpDir | Out-Null

$zig = $null
if ($env:ZIG_EXE -and (Test-Path $env:ZIG_EXE)) {
    $zig = $env:ZIG_EXE
}
if (-not $zig) {
    $localZig = [IO.Path]::GetFullPath((Join-Path $projDir "..\..\zig\zig.exe"))
    if (Test-Path $localZig) { $zig = $localZig }
}
if (-not $zig) {
    $localZigDir = [IO.Path]::GetFullPath((Join-Path $projDir "..\..\zig"))
    if (Test-Path $localZigDir) {
        $zig = (Get-ChildItem $localZigDir -Filter "zig.exe" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1).FullName
    }
}
if (-not $zig) {
    $cmd = Get-Command zig -ErrorAction SilentlyContinue
    if ($cmd) { $zig = $cmd.Source }
}
if (-not $zig) { throw "zig.exe not found!" }

$exePath = "$env:LOCALAPPDATA\DiscordPhoenix\app\Discord.exe"
if (-not (Test-Path $exePath)) {
    $exePath = "$env:LOCALAPPDATA\DiscordPhoenix\app\DiscordDevelopment.exe"
}
$locPath = Join-Path $sbData "locators.json"
$chRetKindVal = $ChRetKind
$dmRetKindVal = $DmRetKind
$probeOut = "skipped (using defaults: chRetKind=$chRetKindVal, dmRetKind=$dmRetKindVal)"
if (-not $NoDeploy -and (Test-Path $exePath) -and (Test-Path $locPath)) {
    $probeOut = (& node (Join-Path $projDir "_ret_probe.js") $exePath $locPath 2>&1) -join "`n"
    $probe = $probeOut | ConvertFrom-Json
    $chRetKindVal = [int]$probe.ch.kind
    $dmRetKindVal = [int]$probe.dm.kind
    Write-Host "ABI probe: chRetKind=$chRetKindVal ($($probe.ch.note)) | dmRetKind=$dmRetKindVal ($($probe.dm.note))" -ForegroundColor Cyan
} else {
    Write-Host "ABI probe skipped: chRetKind=$chRetKindVal | dmRetKind=$dmRetKindVal" -ForegroundColor Yellow
}
$cPath   = Join-Path $projDir "modern_indicators.c"
$dllPath = Join-Path $projDir "modern_indicators.dll"
Remove-Item $dllPath -Force -ErrorAction SilentlyContinue

Write-Host "Compiling modern_indicators.dll..." -ForegroundColor Cyan
$ErrorActionPreference = "Continue"
$commonDir = [IO.Path]::GetFullPath((Join-Path $projDir "..\common"))
$ccOut = & $zig cc -shared -O2 -Wall -Wextra -target x86_64-windows-gnu -I $commonDir "-DCH_RET_KIND=$chRetKindVal" "-DDM_RET_KIND=$dmRetKindVal" $cPath -o $dllPath 2>&1
$ccCode = $LASTEXITCODE
$ErrorActionPreference = "Stop"

@(
    "=== PROBE ==="
    $probeOut
    "=== ZIG CC DLL (exit=$ccCode) ==="
    $ccOut
) | Out-File -FilePath $logPath -Encoding utf8

if ($ccCode -ne 0 -or -not (Test-Path $dllPath)) {
    Write-Host "DLL build failed! Log: $logPath" -ForegroundColor Red
    $ccOut | Write-Host -ForegroundColor Yellow
    exit 1
}

Remove-Item (Join-Path $projDir "modern_indicators.lib"), (Join-Path $projDir "modern_indicators.pdb") -Force -ErrorAction SilentlyContinue

$sha256 = (Get-FileHash $dllPath -Algorithm SHA256).Hash.ToLower()
if ($sha256.Length -ne 64) { throw "Invalid SHA-256: $sha256" }

$tpl = Get-Content (Join-Path $projDir "modern-indicators.template.js") -Raw -Encoding UTF8
$jsCode = $tpl.Replace("__SHA256__", $sha256).Replace("__NATIVE_URL__", $NativeUrl)

if ($OutDir) {
    New-Item -ItemType Directory -Force $OutDir | Out-Null
    $outDll = Join-Path $OutDir "modern-indicators-windows-x86_64.dll"
    $outJs  = Join-Path $OutDir "modern-indicators.js"
    Copy-Item $dllPath $outDll -Force
    [IO.File]::WriteAllText($outJs, $jsCode, [Text.UTF8Encoding]::new($false))
}

if (-not $NoDeploy) {
    New-Item -ItemType Directory -Force $nativeDir, $pluginDir | Out-Null
    $destDll = Join-Path $nativeDir "$sha256.dll"
    if (-not (Test-Path $destDll) -or ((Get-FileHash $destDll -Algorithm SHA256).Hash.ToLower() -ne $sha256)) {
        Copy-Item $dllPath $destDll -Force
    }
    $jsLocal = Join-Path $projDir "modern-indicators.js"
    $jsDest  = Join-Path $pluginDir "modern-indicators.js"
    [IO.File]::WriteAllText($jsLocal, $jsCode, [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText($jsDest, $jsCode, [Text.UTF8Encoding]::new($false))
    Write-Host "`nBuilt and deployed modern-indicators!" -ForegroundColor Green
    Write-Host "  JS:  $jsDest"
    Write-Host "  DLL: $destDll"
    Write-Host "  SHA: $sha256"
    Write-Host "  LOG: $logPath"
} else {
    Write-Host "`nBuilt modern-indicators (NoDeploy)!" -ForegroundColor Green
    Write-Host "  SHA: $sha256"
    Write-Host "  LOG: $logPath"
}
