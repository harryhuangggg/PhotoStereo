$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$solution = Get-ChildItem -LiteralPath (Join-Path $projectRoot 'build') -Filter 'PhotoStereo.sln*' | Select-Object -First 1
if (-not $solution) { throw 'Generate the solution first: .\scripts\build.ps1' }
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vsRoot = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$devenv = Join-Path $vsRoot 'Common7\IDE\devenv.exe'
Start-Process -FilePath $devenv -ArgumentList ('"' + $solution.FullName + '"')
