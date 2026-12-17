param([switch]$Benchmark, [switch]$BenchmarkFlashlight, [switch]$StandaloneScene)

$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$runBenchmark = $Benchmark -or $BenchmarkFlashlight
if ($StandaloneScene -and $runBenchmark) {
    throw 'Choose the standalone scene or a benchmark mode.'
}
$runDirectory = Join-Path $root $(if ($runBenchmark) { 'Build/Benchmark' } else { 'Build/Run' })
$intermediateDirectory = Join-Path $root $(if ($runBenchmark) { 'Build/Intermediate/Benchmark' } else { 'Build/Intermediate/VSCode' })
$executable = Join-Path $runDirectory 'Hell2025.exe'

if (Get-Process -Name Hell2025 -ErrorAction SilentlyContinue | Where-Object Path -eq $executable) {
    throw 'Close the Unloved window launched by this task before rebuilding.'
}

$buildTools = & (Join-Path $PSScriptRoot 'Get-Hell2025BuildTools.ps1')

$buildArgs = @(
    (Join-Path $root 'Hell2025.sln')
    '/nologo', '/m', '/v:minimal', '/p:Configuration=Release', '/p:Platform=x64'
    "/p:PlatformToolset=$($buildTools.PlatformToolset)", "/p:OutDir=$runDirectory/", "/p:IntDir=$intermediateDirectory/"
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
    Write-Host "Building Hell2025 Release x64 with MSVC $($buildTools.PlatformToolset)."
    & $buildTools.MSBuild @buildArgs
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
        elseif ($StandaloneScene) {
            & $executable --standalone-scene
            $gameExitCode = $LASTEXITCODE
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
