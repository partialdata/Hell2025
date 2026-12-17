$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$runDirectory = Join-Path $root 'Build/Sandbox'
$executable = Join-Path $runDirectory 'Hell.Sandbox.exe'
if (Get-Process -Name Hell.Sandbox -ErrorAction SilentlyContinue | Where-Object Path -eq $executable) {
    throw 'Close the Hell Sandbox window before rebuilding.'
}

$buildTools = & (Join-Path $PSScriptRoot 'Get-Hell2025BuildTools.ps1')
$project = Join-Path $root 'sandbox/Hell.Sandbox.vcxproj'
& $buildTools.MSBuild $project /nologo /m /v:minimal /p:Configuration=Release /p:Platform=x64 "/p:PlatformToolset=$($buildTools.PlatformToolset)"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Push-Location -LiteralPath $runDirectory
try {
    & $executable
    $runExitCode = $LASTEXITCODE
}
finally {
    Pop-Location
}
exit $runExitCode
