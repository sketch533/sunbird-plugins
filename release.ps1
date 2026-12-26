param(
    [Parameter(Mandatory = $true)][string]$Tag,
    [string]$Repo = "",
    [switch]$All,
    [string[]]$Only = @(),
    [string]$OutDir = ""
)

$ErrorActionPreference = "Stop"

$manifestPath = Join-Path $PSScriptRoot "plugins.json"
if (-not (Test-Path $manifestPath)) {
    throw "plugins.json not found at $manifestPath"
}
$manifest = Get-Content $manifestPath -Raw -Encoding UTF8 | ConvertFrom-Json

if (-not $Repo) {
    $Repo = [string]$manifest.repo
}
$Repo = $Repo.Trim()
if ($Repo -notmatch '^[A-Za-z0-9._-]+/[A-Za-z0-9._-]+$') {
    throw "Invalid GitHub repo format '$Repo' (expected owner/repo)"
}

$Tag = $Tag.Trim()
if (-not $Tag -or $Tag -match '\s') {
    throw "Invalid release tag '$Tag'"
}

if (-not $OutDir) {
    $OutDir = Join-Path $PSScriptRoot "dist\$Tag"
}
if (Test-Path $OutDir) {
    Remove-Item $OutDir -Recurse -Force
}
New-Item -ItemType Directory -Force $OutDir | Out-Null

$allPlugins = @($manifest.plugins)
if ($Only.Count -gt 0) {
    $selected = @()
    foreach ($name in $Only) {
        $found = $allPlugins | Where-Object { $_.name -eq $name } | Select-Object -First 1
        if (-not $found) {
            throw "Unknown plugin '$name' in -Only"
        }
        $selected += $found
    }
} elseif ($All) {
    $selected = $allPlugins
} else {
    $selected = @($allPlugins | Where-Object { $_.publish -eq $true })
}

if ($selected.Count -eq 0) {
    throw "No plugins selected for release!"
}

$nodeCmd = Get-Command node -ErrorAction SilentlyContinue
if (-not $nodeCmd) {
    throw "node not found in PATH!"
}

$entries = @()
$summary = @()

foreach ($p in $selected) {
    $name = [string]$p.name
    if ($name -notmatch '^[A-Za-z0-9_-]{1,64}$') {
        throw "Invalid plugin name '$name' (Sunbird repos.rs requires ^[A-Za-z0-9_-]{1,64}$)"
    }
    $pluginDir = Join-Path $PSScriptRoot ([string]$p.dir)
    if (-not (Test-Path $pluginDir)) {
        throw "Plugin directory not found: $pluginDir"
    }

    Write-Host "`n=== Building $name ($($p.kind)) ===" -ForegroundColor Cyan

    $dllAsset = $null
    $dllSha = ""
    $nativeUrl = $null

    if ($p.kind -eq "native") {
        $dllAsset = "$name-windows-x86_64.dll"
        $nativeUrl = "https://github.com/$Repo/releases/download/$Tag/$dllAsset"
        $buildScript = Join-Path $pluginDir "build.ps1"
        if (-not (Test-Path $buildScript)) {
            throw "build.ps1 not found for native plugin '$name'"
        }
        & $buildScript -NativeUrl $nativeUrl -OutDir $OutDir -NoDeploy
        if ($LASTEXITCODE -ne 0) {
            throw "Build failed for '$name' (exit=$LASTEXITCODE)"
        }
        $dllOutPath = Join-Path $OutDir $dllAsset
        if (-not (Test-Path $dllOutPath)) {
            throw "Expected DLL artifact missing: $dllOutPath"
        }
        $dllSha = (Get-FileHash $dllOutPath -Algorithm SHA256).Hash.ToLower()
    } elseif ($p.kind -eq "js") {
        $entryFile = [string]$p.entry
        $srcJs = Join-Path $pluginDir $entryFile
        if (-not (Test-Path $srcJs)) {
            throw "JS entry not found: $srcJs"
        }
        Copy-Item $srcJs (Join-Path $OutDir "$name.js") -Force
    } else {
        throw "Unknown plugin kind '$($p.kind)' for '$name'"
    }

    $outJsPath = Join-Path $OutDir "$name.js"
    if (-not (Test-Path $outJsPath)) {
        throw "Expected JS artifact missing: $outJsPath"
    }

    # Syntax check
    $ErrorActionPreference = "Continue"
    $nodeOut = & $nodeCmd.Source --check $outJsPath 2>&1
    $nodeCode = $LASTEXITCODE
    $ErrorActionPreference = "Stop"
    if ($nodeCode -ne 0) {
        throw "node --check failed for $outJsPath`: $nodeOut"
    }

    $jsText = Get-Content $outJsPath -Raw -Encoding UTF8

    # Parse metadata headers from top comments
    $headers = @{}
    foreach ($line in ($jsText -split "`r?`n" | Select-Object -First 30)) {
        if ($line -match '^//\s*@([A-Za-z0-9_-]+)\s+(.*)$') {
            $headers[$Matches[1].ToLower()] = $Matches[2].Trim()
        }
    }

    $desc = [string]$headers["description"]
    $ver = [string]$headers["version"]
    $platRaw = [string]$headers["platform"]
    $warn = [string]$headers["warning"]

    if (-not $desc) {
        throw "Missing // @description header in $name.js"
    }
    if ($ver -notmatch '^\d+\.\d+\.\d+(-[0-9A-Za-z.-]+)?$') {
        throw "Invalid or missing semver // @version '$ver' in $name.js (Sunbird requires semver for repo updates)"
    }

    if ($p.kind -eq "native") {
        if ($jsText.Contains("__SHA256__") -or $jsText.Contains("__NATIVE_URL__")) {
            throw "Unreplaced template placeholder found in $outJsPath"
        }
        if ($jsText -notmatch 'const\s+NATIVE_SHA256\s*=\s*"([0-9a-fA-F]{64})"') {
            throw "Could not verify NATIVE_SHA256 in $outJsPath"
        }
        $jsEmbeddedSha = $Matches[1].ToLower()
        if ($jsEmbeddedSha -ne $dllSha) {
            throw "NATIVE_SHA256 mismatch in $name.js (embedded=$jsEmbeddedSha, actual_dll=$dllSha)"
        }
        if ($jsText -notmatch 'const\s+NATIVE_URL\s*=\s*"([^"]+)"') {
            throw "Could not verify NATIVE_URL in $outJsPath"
        }
        $jsEmbeddedUrl = $Matches[1]
        if ($jsEmbeddedUrl -ne $nativeUrl) {
            throw "NATIVE_URL mismatch in $name.js (embedded=$jsEmbeddedUrl, expected=$nativeUrl)"
        }
    }

    $jsSha = (Get-FileHash $outJsPath -Algorithm SHA256).Hash.ToLower()
    $jsUrl = "https://github.com/$Repo/releases/download/$Tag/$name.js"

    $entry = [ordered]@{
        name        = $name
        description = $desc
    }
    if ($platRaw) {
        $plats = @($platRaw.Split(',') | ForEach-Object { $_.Trim() } | Where-Object { $_ })
        if ($plats.Count -gt 0) {
            $entry["platform"] = $plats
        }
    }
    if ($warn) {
        $entry["warning"] = $warn
    }
    $entry["url"] = $jsUrl
    $entry["sha256"] = $jsSha

    $entries += $entry
    $summary += [PSCustomObject]@{
        Plugin  = $name
        Version = $ver
        Kind    = [string]$p.kind
        JsSha   = $jsSha.Substring(0, 12) + "..."
        DllSha  = if ($dllSha) { $dllSha.Substring(0, 12) + "..." } else { "-" }
    }
}

$externalPath = Join-Path $OutDir "external.json"
$json = ConvertTo-Json -InputObject @($entries) -Depth 5
[IO.File]::WriteAllText($externalPath, $json + "`n", [Text.UTF8Encoding]::new($false))

# Validate external.json strictly against Sunbird repos.rs rules
$extItem = Get-Item $externalPath
if ($extItem.Length -gt 1048576) {
    throw "external.json exceeds 1 MiB limit ($($extItem.Length) bytes)"
}
$extRaw = Get-Content $externalPath -Raw -Encoding UTF8
if (-not $extRaw.TrimStart().StartsWith("[")) {
    throw "external.json must be a JSON array!"
}
$parsed = @($extRaw | ConvertFrom-Json)
if ($parsed.Count -ne $selected.Count) {
    throw "external.json count mismatch (got $($parsed.Count), expected $($selected.Count))"
}
$seen = @{}
foreach ($item in $parsed) {
    if ($item.name -notmatch '^[A-Za-z0-9_-]{1,64}$') { throw "Bad name in external.json: $($item.name)" }
    if ($seen.ContainsKey($item.name)) { throw "Duplicate name in external.json: $($item.name)" }
    $seen[$item.name] = $true
    if (-not ($item.url -match '^https://')) { throw "Non-HTTPS url for $($item.name): $($item.url)" }
    if ($item.sha256 -notmatch '^[0-9a-f]{64}$') { throw "Bad sha256 for $($item.name): $($item.sha256)" }
    $assetFile = Join-Path $OutDir "$($item.name).js"
    $actualSha = (Get-FileHash $assetFile -Algorithm SHA256).Hash.ToLower()
    if ($actualSha -ne $item.sha256) { throw "sha256 mismatch for $($item.name).js in external.json" }
}

Write-Host "`n=== Release $Tag built & verified ($OutDir) ===" -ForegroundColor Green
$summary | Format-Table -AutoSize
Write-Host "external.json: $externalPath ($($extItem.Length) bytes, $($parsed.Count) plugins)" -ForegroundColor Green
