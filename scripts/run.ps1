param(
    [string]$InputImage = 'samples\aloe.jpg',
    [ValidateSet('Release','Debug')][string]$Configuration = 'Release',
    [float]$Strength = 24,
    [float]$Focus = 0.5,
    [switch]$Wiggle,
    [switch]$NoGui
)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$exe = Join-Path $projectRoot "build\$Configuration\photo_stereo.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw 'Build first: .\scripts\build.ps1' }
Push-Location $projectRoot
try {
    $appArguments = @('--input',$InputImage,'--output','outputs\demo','--strength',$Strength.ToString([Globalization.CultureInfo]::InvariantCulture),'--focus',$Focus.ToString([Globalization.CultureInfo]::InvariantCulture))
    if ($Wiggle) { $appArguments += '--wiggle' }
    if ($NoGui) { $appArguments += '--no-gui' }
    & $exe @appArguments
    if ($LASTEXITCODE -ne 0) { throw 'Photo conversion failed' }
} finally { Pop-Location }
