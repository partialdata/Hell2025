$ErrorActionPreference = 'Stop'

$root = Split-Path -Parent $PSScriptRoot
$buildTools = & (Join-Path $PSScriptRoot 'Get-Hell2025BuildTools.ps1')
$project = Join-Path $root 'tests/Hell2025.Tests.vcxproj'
$executable = Join-Path $root 'Build/Tests/x64/Release/Hell2025.Tests.exe'

Write-Host "Building Hell2025.Tests Release x64 with MSVC $($buildTools.PlatformToolset)."
& $buildTools.MSBuild $project /nologo /m /v:minimal /p:Configuration=Release /p:Platform=x64 "/p:PlatformToolset=$($buildTools.PlatformToolset)"
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $executable @args
exit $LASTEXITCODE
