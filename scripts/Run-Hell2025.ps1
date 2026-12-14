param([switch]$Benchmark, [switch]$BenchmarkFlashlight)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$runBenchmark = $Benchmark -or $BenchmarkFlashlight
$runDirectory = Join-Path $root $(if ($runBenchmark) { 'Build/Benchmark' } else { 'Build/Run' })
$intermediateDirectory = Join-Path $root $(if ($runBenchmark) { 'Build/Intermediate/Benchmark' } else { 'Build/Intermediate/VSCode' })
$executable = Join-Path $runDirectory 'Hell2025.exe'

if (Get-Process -Name Hell2025 -ErrorAction SilentlyContinue | Where-Object Path -eq $executable) {
    throw 'Close the Unloved window launched by this task before rebuilding.'
}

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

$buildArgs = @(
    (Join-Path $root 'Hell2025.sln')
    '/nologo', '/m', '/v:minimal', '/p:Configuration=Release', '/p:Platform=x64'
    "/p:PlatformToolset=$toolset", "/p:OutDir=$runDirectory/", "/p:IntDir=$intermediateDirectory/"
    '/p:SkipPostBuildShaderCopy=true'
)
foreach ($path in @((Join-Path $root 'Build'), $runDirectory, (Join-Path $runDirectory '.run.lock'))) {
    $item = Get-Item -LiteralPath $path -Force -ErrorAction SilentlyContinue
    if ($item.Attributes -band [IO.FileAttributes]::ReparsePoint) {
        throw "The run task cannot write through a link at $path."
    }
}
[IO.Directory]::CreateDirectory($runDirectory) | Out-Null
try {
    $runLock = [IO.File]::Open((Join-Path $runDirectory '.run.lock'), 'OpenOrCreate', 'ReadWrite', 'None')
}
catch [IO.IOException] {
    throw "Could not lock $runDirectory. Close any other build or launch from this task and retry. $($_.Exception.Message)"
}
try {
    Write-Host "Building Hell2025 Release x64 with MSVC $toolset."
    & $msbuild @buildArgs
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    if (-not (Test-Path -LiteralPath $executable -PathType Leaf)) {
        throw "MSBuild did not produce $executable."
    }

    Write-Host "Syncing game assets into $runDirectory/res."
    & (Join-Path $PSScriptRoot 'Sync-Hell2025Assets.ps1') -SourceDirectory (Join-Path $root 'res') -RunDirectory $runDirectory

    Push-Location -LiteralPath $runDirectory
    try {
        if ($runBenchmark) {
            foreach ($mode in 'on', 'off') {
                Write-Host "Benchmarking OpenGL with the static shadow cache $mode."
                $benchmarkArgs = @("--benchmark-cache-$mode")
                if ($BenchmarkFlashlight) { $benchmarkArgs += '--benchmark-flashlight' }
                & $executable @benchmarkArgs
                if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
            }
            $gameExitCode = 0
        }
        else {
            & $executable
            $gameExitCode = $LASTEXITCODE
        }
    }
    finally {
        Pop-Location
    }
}
finally {
    $runLock.Dispose()
}
exit $gameExitCode
