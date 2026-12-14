param(
    [Parameter(Mandatory = $true)][string]$SourceDirectory,
    [Parameter(Mandatory = $true)][string]$RunDirectory
)

$ErrorActionPreference = 'Stop'

function Get-AssetFiles([string]$Directory) {
    $files = @{}
    $pending = [Collections.Generic.Stack[string]]::new()
    $pending.Push($Directory)
    while ($pending.Count -gt 0) {
        foreach ($entry in Get-ChildItem -LiteralPath $pending.Pop() -Force) {
            if ($entry.Attributes -band [IO.FileAttributes]::ReparsePoint) {
                throw "Asset staging cannot write through a link at $($entry.FullName)."
            }
            if ($entry.PSIsContainer) {
                $pending.Push($entry.FullName)
            }
            else {
                $relativePath = $entry.FullName.Substring($Directory.Length + 1)
                $files[$relativePath] = $entry
            }
        }
    }
    return $files
}

function Get-AssetStamp([IO.FileInfo]$File) {
    return "$($File.Length):$($File.LastWriteTimeUtc.Ticks)"
}

function Get-BackupPath([string]$RelativePath) {
    $path = Join-Path $backupDirectory $RelativePath
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($path)) | Out-Null
    return $path
}

$sourceRoot = Get-Item -LiteralPath $SourceDirectory -Force
$runRoot = Get-Item -LiteralPath $RunDirectory -Force
$destination = Join-Path $runRoot.FullName 'res'
$backupRoot = Join-Path $runRoot.FullName 'asset-backups'
$manifest = Join-Path $runRoot.FullName 'staged-assets.json'
foreach ($path in @($sourceRoot.FullName, $runRoot.FullName, $destination, $backupRoot, $manifest)) {
    $item = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "Asset staging cannot write through a link at $path."
    }
}

[IO.Directory]::CreateDirectory($destination) | Out-Null
$backupDirectory = Join-Path $backupRoot ([guid]::NewGuid().ToString('N'))
$sourceFiles = Get-AssetFiles $sourceRoot.FullName
$runFiles = Get-AssetFiles $destination
if ($sourceFiles.Count -eq 0) { throw "No source assets were found in $SourceDirectory." }

$previous = @{}
$hasManifest = [IO.File]::Exists($manifest)
if ($hasManifest) {
    $saved = Get-Content -LiteralPath $manifest -Raw | ConvertFrom-Json
    if ($null -eq $saved -or $saved -isnot [pscustomobject]) {
        throw "Invalid asset manifest at $manifest."
    }
    foreach ($property in $saved.PSObject.Properties) {
        $previous[$property.Name] = $property.Value
    }
}

# Retire these known pre-manifest copies when the archived model is present in the checkout.
if (-not $hasManifest -and $sourceFiles.ContainsKey('models\old\AKS74U.model')) {
    $previous['models\AKS74U.model'] = $null
    $previous['models\bvh\AKS74U.bvh'] = $null
}

$retired = 0
foreach ($path in $previous.Keys) {
    if ($sourceFiles.ContainsKey($path) -or -not $runFiles.ContainsKey($path)) { continue }
    [IO.File]::Move($runFiles[$path].FullName, (Get-BackupPath $path))
    ++$retired
}

$current = @{}
$updated = 0
$temp = Join-Path $runRoot.FullName ('.asset-stage-' + [guid]::NewGuid().ToString('N'))
try {
    foreach ($path in $sourceFiles.Keys) {
        $source = $sourceFiles[$path]
        $stamp = Get-AssetStamp $source
        $current[$path] = $stamp
        $existing = $runFiles[$path]
        if ($existing -and ($previous[$path] -eq $stamp -or (Get-AssetStamp $existing) -eq $stamp)) { continue }

        $target = Join-Path $destination $path
        $targetParent = [IO.Path]::GetDirectoryName($target)
        [IO.Directory]::CreateDirectory($targetParent) | Out-Null
        if ([IO.Directory]::Exists($target)) {
            try {
                [IO.Directory]::Delete($target)
            }
            catch {
                throw "Cannot stage $path because the run directory contains a folder there. Move that folder out of res and retry."
            }
        }

        [IO.File]::Copy($source.FullName, $temp)
        [IO.File]::SetLastWriteTimeUtc($temp, $source.LastWriteTimeUtc)
        if ($existing) {
            $backup = if ((Get-AssetStamp $existing) -ne $previous[$path]) {
                Get-BackupPath $path
            }
            else {
                [NullString]::Value
            }
            [IO.File]::Replace($temp, $target, $backup)
        }
        else {
            [IO.File]::Move($temp, $target)
        }
        ++$updated
    }

    # Publish the manifest only after all files have staged successfully.
    $current | ConvertTo-Json -Compress | Set-Content -LiteralPath $temp -Encoding UTF8
    if ([IO.File]::Exists($manifest)) {
        [IO.File]::Replace($temp, $manifest, [NullString]::Value)
    }
    else {
        [IO.File]::Move($temp, $manifest)
    }
}
finally {
    [IO.File]::Delete($temp)
}

Write-Host "Asset staging updated $updated file(s) and retired $retired file(s)."
if ([IO.Directory]::Exists($backupDirectory)) {
    Write-Host "Previous run copies are in $backupDirectory."
}
