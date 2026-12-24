param([string]$Configuration = 'Release')
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
Push-Location $projectRoot
try {
    $exe = Join-Path $projectRoot "build\$Configuration\photo_stereo.exe"
    if (-not (Test-Path -LiteralPath $exe)) { throw 'photo_stereo.exe has not been built' }
    $outputDir = Join-Path $projectRoot 'outputs\verification'
    & $exe --input samples/aloe.jpg --model models/depth_anything_v2_small.onnx --output $outputDir --strength 24 --no-gui
    if ($LASTEXITCODE -ne 0) { throw 'Real model inference failed' }
    $expected = @{
        'original.png' = @(640, 554)
        'depth.png' = @(640, 554)
        'depth_color.png' = @(640, 554)
        'left.png' = @(640, 554)
        'right.png' = @(640, 554)
        'anaglyph.png' = @(640, 554)
        'sbs.png' = @(1280, 554)
        'comparison.png' = @(1280, 1108)
    }
    foreach ($file in $expected.Keys) {
        $path = Join-Path $outputDir $file
        if (-not (Test-Path -LiteralPath $path)) { throw "Missing output: $file" }
        $bytes = [IO.File]::ReadAllBytes($path)
        if ($bytes.Length -lt 24 -or $bytes[0] -ne 137 -or $bytes[1] -ne 80) { throw "Invalid PNG: $file" }
        $width = ([int]$bytes[16] * 16777216) + ([int]$bytes[17] * 65536) + ([int]$bytes[18] * 256) + $bytes[19]
        $height = ([int]$bytes[20] * 16777216) + ([int]$bytes[21] * 65536) + ([int]$bytes[22] * 256) + $bytes[23]
        if ($width -ne $expected[$file][0] -or $height -ne $expected[$file][1]) { throw "Wrong PNG dimensions: $file ($width x $height)" }
    }
    $stats = Get-Content -LiteralPath (Join-Path $outputDir 'run.json') -Raw | ConvertFrom-Json
    if ($stats.depth_max -le $stats.depth_min -or $stats.nonfinite_depth -ne 0 -or $stats.left_right_l1 -le 0) { throw 'Invalid depth or stereo statistics' }
    $baselineLeft = (Get-FileHash -LiteralPath (Join-Path $outputDir 'left.png') -Algorithm SHA256).Hash
    & $exe --input samples/aloe.jpg --output outputs/verification-focus --focus 0.8 --no-gui
    if ($LASTEXITCODE -ne 0) { throw 'Focus option failed' }
    $focusStats = Get-Content -LiteralPath 'outputs/verification-focus/run.json' -Raw | ConvertFrom-Json
    if ([math]::Abs($focusStats.focus - 0.8) -gt 0.00001) { throw 'Focus was not saved' }
    if ((Get-FileHash -LiteralPath 'outputs/verification-focus/left.png' -Algorithm SHA256).Hash -eq $baselineLeft) { throw 'Changing focus did not change the view' }
    foreach ($invalidFocus in @('-0.1','1.1','NaN')) {
        & $exe --input samples/aloe.jpg --focus $invalidFocus --no-gui 2>&1 | Out-Null
        if ($LASTEXITCODE -eq 0) { throw "Invalid focus accepted: $invalidFocus" }
    }
    & $exe --input samples/does-not-exist.jpg --output outputs/invalid --no-gui 2>&1 | Out-Null
    if ($LASTEXITCODE -eq 0) { throw 'Missing image incorrectly accepted' }
    & $exe --input samples/aloe.jpg --strength -1 --no-gui 2>&1 | Out-Null
    if ($LASTEXITCODE -eq 0) { throw 'Negative strength incorrectly accepted' }
    & $exe --input samples/aloe.jpg --model models/does-not-exist.onnx --no-gui 2>&1 | Out-Null
    if ($LASTEXITCODE -eq 0) { throw 'Missing model incorrectly accepted' }
    Write-Output 'PASS: real depth inference, 8 PNG dimensions, finite/nonconstant depth, changed focus output, saved focus, 6 invalid-input checks'
} finally {
    Pop-Location
}
exit 0
