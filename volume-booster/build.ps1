param(
    [string]$NativeUrl = "https://local.sunbird/volume-booster.dll",
    [string]$OutDir = "",
    [switch]$NoDeploy
)

$ErrorActionPreference = "Stop"

$projDir   = $PSScriptRoot
$commonDir = [IO.Path]::GetFullPath((Join-Path $projDir "..\common"))
$sbData    = "$env:LOCALAPPDATA\DiscordPhoenix\sunbird"
$nativeDir = Join-Path $sbData "native"
$pluginDir = Join-Path $sbData "plugins"

$parentDumps = [IO.Path]::GetFullPath((Join-Path $projDir "..\..\dumps"))
if (-not $NoDeploy -and (Test-Path $parentDumps)) {
    $dumpDir = $parentDumps
} else {
    $dumpDir = Join-Path $projDir ".logs"
}
$logPath = Join-Path $dumpDir "vb_build_log.txt"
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

$cPath   = Join-Path $projDir "volume_booster.c"
$dllPath = Join-Path $projDir "volume_booster.dll"
Remove-Item $dllPath -Force -ErrorAction SilentlyContinue

$testSrc = Join-Path $projDir "test_volume_booster.c"
$testExe = Join-Path $projDir "test_volume_booster.exe"
$testPdb = Join-Path $projDir "test_volume_booster.pdb"
Remove-Item $testExe, $testPdb -Force -ErrorAction SilentlyContinue

Write-Host "Compiling and running volume-booster unit tests..." -ForegroundColor Cyan
$ErrorActionPreference = "Continue"
$testCcOut = & $zig cc -O2 -Wall -Wextra -target x86_64-windows-gnu $testSrc -o $testExe 2>&1
$testCcCode = $LASTEXITCODE
$testRunOut = @()
$testRunCode = -1
if ($testCcCode -eq 0 -and (Test-Path $testExe)) {
    $testRunOut = & $testExe 2>&1
    $testRunCode = $LASTEXITCODE
}
$ErrorActionPreference = "Stop"
Remove-Item $testExe, $testPdb -Force -ErrorAction SilentlyContinue
Write-Host "Compiling volume_booster.dll..." -ForegroundColor Cyan
$ErrorActionPreference = "Continue"
$ccOut = & $zig cc -target x86_64-windows-gnu -shared -O2 -Wall -Wextra -I $commonDir -o $dllPath $cPath 2>&1
$ccCode = $LASTEXITCODE
$ErrorActionPreference = "Stop"

@(
    "=== ZIG CC UNIT TEST (exit=$testCcCode) ==="
    $testCcOut
    "=== RUN UNIT TEST (exit=$testRunCode) ==="
    $testRunOut
    "=== ZIG CC DLL (exit=$ccCode) ==="
    $ccOut
) | Out-File -FilePath $logPath -Encoding utf8

if ($testCcCode -ne 0 -or $testRunCode -ne 0) {
    Write-Host "Unit tests failed! Log: $logPath" -ForegroundColor Red
    $testCcOut | Write-Host -ForegroundColor Yellow
    $testRunOut | Write-Host -ForegroundColor Yellow
    exit 1
}
if ($ccCode -ne 0 -or -not (Test-Path $dllPath)) {
    Write-Host "DLL build failed! Log: $logPath" -ForegroundColor Red
    $ccOut | Write-Host -ForegroundColor Yellow
    exit 1
}

Remove-Item (Join-Path $projDir "volume_booster.lib"), (Join-Path $projDir "volume_booster.pdb") -Force -ErrorAction SilentlyContinue

$sha256 = (Get-FileHash $dllPath -Algorithm SHA256).Hash.ToLower()
if ($sha256.Length -ne 64) { throw "Invalid SHA-256: $sha256" }

$tpl = Get-Content (Join-Path $projDir "volume-booster.template.js") -Raw -Encoding UTF8
$jsCode = $tpl.Replace("__SHA256__", $sha256).Replace("__NATIVE_URL__", $NativeUrl)

if ($OutDir) {
    New-Item -ItemType Directory -Force $OutDir | Out-Null
    $outDll = Join-Path $OutDir "volume-booster-windows-x86_64.dll"
    $outJs  = Join-Path $OutDir "volume-booster.js"
    Copy-Item $dllPath $outDll -Force
    [IO.File]::WriteAllText($outJs, $jsCode, [Text.UTF8Encoding]::new($false))
}

if (-not $NoDeploy) {
    New-Item -ItemType Directory -Force $nativeDir, $pluginDir | Out-Null
    $destDll = Join-Path $nativeDir "$sha256.dll"
    if (-not (Test-Path $destDll) -or ((Get-FileHash $destDll -Algorithm SHA256).Hash.ToLower() -ne $sha256)) {
        Copy-Item $dllPath $destDll -Force
    }
    $jsLocal = Join-Path $projDir "volume-booster.js"
    $jsDest  = Join-Path $pluginDir "volume-booster.js"
    [IO.File]::WriteAllText($jsLocal, $jsCode, [Text.UTF8Encoding]::new($false))
    [IO.File]::WriteAllText($jsDest, $jsCode, [Text.UTF8Encoding]::new($false))
    Write-Host "`nBuilt and deployed volume-booster!" -ForegroundColor Green
    Write-Host "  TEST: $($testRunOut -join ' ')"
    Write-Host "  JS:  $jsDest"
    Write-Host "  DLL: $destDll"
    Write-Host "  SHA: $sha256"
    Write-Host "  LOG: $logPath"
} else {
    Write-Host "`nBuilt volume-booster (NoDeploy)!" -ForegroundColor Green
    Write-Host "  TEST: $($testRunOut -join ' ')"
    Write-Host "  SHA: $sha256"
    Write-Host "  LOG: $logPath"
}
