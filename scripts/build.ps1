param(
    [ValidateSet('Release','Debug')][string]$Configuration = 'Release',
    [string]$OpenCVDir,
    [string]$OnnxRuntimeRoot,
    [switch]$CoreOnly
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
if (-not (Test-Path -LiteralPath $vswhere)) { throw 'Visual Studio Installer/vswhere not found' }
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vsRoot) { throw 'Install the Desktop development with C++ workload in Visual Studio' }
$cmake = Join-Path $vsRoot 'Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = Join-Path (Split-Path $cmake -Parent) 'ctest.exe'
$msbuild = Join-Path $vsRoot 'MSBuild\Current\Bin\MSBuild.exe'
if (-not $OpenCVDir) {
    if ($env:OpenCV_DIR) { $OpenCVDir = $env:OpenCV_DIR }
    elseif ($env:opencv) { $OpenCVDir = Join-Path $env:opencv 'lib' }
    else { throw 'Pass -OpenCVDir with the directory containing OpenCVConfig.cmake' }
}
if (-not $OnnxRuntimeRoot) { $OnnxRuntimeRoot = Join-Path $projectRoot '_deps\onnxruntime' }
$buildDir = Join-Path $projectRoot 'build'
$tempDir = Join-Path $buildDir 'temp'
New-Item -ItemType Directory -Path $tempDir -Force | Out-Null
$oldTemp = $env:TEMP
$oldTmp = $env:TMP
$env:TEMP = $tempDir
$env:TMP = $tempDir
Push-Location $projectRoot
try {
    $generator = if (Test-Path -LiteralPath (Join-Path $vsRoot 'VC\Auxiliary\Build\Microsoft.VCToolsVersion.v145.default.txt')) { 'Visual Studio 18 2026' } else { 'Visual Studio 17 2022' }
    $buildApp = if ($CoreOnly) { 'OFF' } else { 'ON' }
    & $cmake -S . -B $buildDir -G $generator -A x64 "-DOpenCV_DIR=$OpenCVDir" "-DONNXRUNTIME_ROOT=$OnnxRuntimeRoot" "-DBUILD_DEPTH_APP=$buildApp"
    if ($LASTEXITCODE -ne 0) { throw 'CMake configuration failed' }
    $solution = Get-ChildItem -LiteralPath $buildDir -Filter 'PhotoStereo.sln*' | Select-Object -First 1
    if (-not $solution) { throw 'Visual Studio solution was not generated' }
    # Single MSBuild node avoids the sandbox's MSBuild worker-node communication issue.
    & $msbuild $solution.FullName "/p:Configuration=$Configuration" /p:Platform=x64 /m:1 /nr:false /v:minimal 2>&1 |
        Tee-Object -FilePath (Join-Path $buildDir "build-$Configuration.log")
    if ($LASTEXITCODE -ne 0) { throw 'Visual Studio build failed' }
    & $ctest --test-dir $buildDir -C $Configuration --output-on-failure
    if ($LASTEXITCODE -ne 0) { throw 'CTest failed' }
    Write-Output "Built with Visual Studio: $($solution.FullName)"
} finally {
    $env:TEMP = $oldTemp
    $env:TMP = $oldTmp
    Pop-Location
}
