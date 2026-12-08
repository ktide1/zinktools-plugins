# Downloads the model files this effect needs into the folder beside its .aex.
# Files you already have (here, or in an installed copy of another ZT effect) are reused, not downloaded again.
param([string]$List = "$PSScriptRoot\models.txt", [string]$Root = (Split-Path $PSScriptRoot -Parent))
$ErrorActionPreference = 'Stop'
$ProgressPreference = 'SilentlyContinue'
$root = $Root
$base = ''; $dest = ''; $find = ''; $bad = 0; $got = 0
function Test-File([string]$path, [int64]$size, [string]$sha) {
    if (-not (Test-Path -LiteralPath $path)) { return $false }
    if ((Get-Item -LiteralPath $path).Length -ne $size) { return $false }
    return ((Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash -eq $sha.ToUpper())
}
function Get-Part([string]$url, [string]$path) {
    & curl.exe -L --fail --silent --show-error --retry 3 -o $path $url
    if ($LASTEXITCODE -ne 0) { throw "download failed: $url" }
}
foreach ($line in Get-Content -LiteralPath $List) {
    if (-not $line -or $line.StartsWith('#')) { continue }
    $p = $line -split '\|'
    if ($p[0] -eq 'base') { $base = $p[1]; continue }
    if ($p[0] -eq 'dest') { $dest = Join-Path $root $p[1]; $find = $p[2]; New-Item -ItemType Directory -Force -Path $dest | Out-Null; continue }
    $name = $p[0]; $size = [int64]$p[1]; $sha = $p[2]
    $parts = @(); if ($p.Count -gt 3 -and $p[3]) { $parts = $p[3] -split ',' }
    $target = Join-Path $dest $name
    if (Test-File $target $size $sha) { "have      $name"; continue }
    $copy = $null
    foreach ($pf in @($env:ProgramFiles, ${env:ProgramFiles(x86)})) {
        if (-not $pf -or $copy) { continue }
        $copy = Get-ChildItem -Path (Join-Path $pf 'Adobe') -Recurse -Filter $name -ErrorAction SilentlyContinue |
            Where-Object { $_.Length -eq $size -and $_.DirectoryName -like "*\$find" } | Select-Object -First 1
    }
    try {
        if ($copy) { Copy-Item -LiteralPath $copy.FullName -Destination $target -Force; "copied    $name  (from your installed copy)" }
        else {
            "download  $name  ($([Math]::Round($size / 1MB, 1)) MB)"
            if ($parts.Count -eq 0) { Get-Part "$base/$name" $target }
            else {
                $out = [IO.File]::Create($target)
                try {
                    foreach ($part in $parts) {
                        $tmp = "$target.$part"
                        Get-Part "$base/$name.$part" $tmp
                        $in = [IO.File]::OpenRead($tmp); try { $in.CopyTo($out) } finally { $in.Close() }
                        Remove-Item -LiteralPath $tmp -Force
                    }
                } finally { $out.Close() }
            }
        }
        if (Test-File $target $size $sha) { $got++ } else { throw "the file did not arrive complete" }
    } catch {
        "FAILED    $name : $($_.Exception.Message)"
        if (Test-Path -LiteralPath $target) { Remove-Item -LiteralPath $target -Force }
        $bad++
    }
}
""
if ($bad) { "$bad file(s) could not be fetched. Check your connection and run Get Models.bat again: finished files are kept." }
else { "All model files are in place."; "Now drag the  Plug-ins\ZinkTools  folder into your After Effects Plug-ins folder (see INSTALL - Windows.txt)." }
