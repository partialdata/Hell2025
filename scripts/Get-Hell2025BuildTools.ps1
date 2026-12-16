$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) {
    throw 'Visual Studio Installer was not found. Install Visual Studio Build Tools with Desktop development with C++.'
}

$msbuild = $null
$toolset = $null
$installations = & $vswhere -products '*' -requires Microsoft.Component.MSBuild -sort -property installationPath
foreach ($installation in $installations) {
    $buildTool = Join-Path $installation 'MSBuild/Current/Bin/MSBuild.exe'
    if (-not (Test-Path -LiteralPath $buildTool)) { continue }

    $versions = Join-Path $installation 'VC/Auxiliary/Build/Microsoft.VCToolsVersion.v14*.default.txt'
    $toolsets = @(Get-ChildItem -Path $versions -File -ErrorAction SilentlyContinue | ForEach-Object {
        if ($_.Name -match '^Microsoft\.VCToolsVersion\.(v14\d)\.default\.txt$') { $Matches[1] }
    })
    if ($toolsets.Count -eq 0) { continue }

    $msbuild = $buildTool
    $toolset = if ($toolsets -contains 'v143') { 'v143' } else { $toolsets | Sort-Object -Descending | Select-Object -First 1 }
    break
}
if (-not $msbuild) {
    throw 'No supported MSVC toolset was found. Add the x64/x86 MSVC build tools in Visual Studio Installer.'
}

[pscustomobject]@{ MSBuild = $msbuild; PlatformToolset = $toolset }
