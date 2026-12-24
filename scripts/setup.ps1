$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path $PSScriptRoot -Parent
$downloads = Join-Path $projectRoot '_deps\downloads'
$sdkRoot = Join-Path $projectRoot '_deps\onnxruntime'
New-Item -ItemType Directory -Path $downloads,(Join-Path $sdkRoot 'include'),(Join-Path $sdkRoot 'lib'),(Join-Path $projectRoot 'models'),(Join-Path $projectRoot 'samples') -Force | Out-Null

function Get-VerifiedFile([string]$Url, [string]$Destination, [string]$Sha256, [switch]$GitHubRaw) {
    if (Test-Path -LiteralPath $Destination) {
        if ((Get-FileHash -LiteralPath $Destination -Algorithm SHA256).Hash -eq $Sha256) {
            Write-Output "Verified existing: $(Split-Path $Destination -Leaf)"
            return
        }
        throw "Existing file hash differs; inspect it before replacing: $Destination"
    }
    $temporary = $Destination + '.download'
    $curlArguments = @('--noproxy','*','-fL','--retry','2','--connect-timeout','20','--max-time','300','-o',$temporary)
    if ($GitHubRaw) { $curlArguments += @('-H','Accept: application/vnd.github.raw+json') }
    $curlArguments += $Url
    & curl.exe @curlArguments
    if ($LASTEXITCODE -ne 0) { throw "Download failed: $Url" }
    if ((Get-FileHash -LiteralPath $temporary -Algorithm SHA256).Hash -ne $Sha256) {
        throw "Downloaded file hash differs: $temporary"
    }
    Move-Item -LiteralPath $temporary -Destination $Destination
}

Get-VerifiedFile 'https://api.nuget.org/v3-flatcontainer/microsoft.ml.onnxruntime/1.20.1/microsoft.ml.onnxruntime.1.20.1.nupkg' (Join-Path $downloads 'onnxruntime.nupkg') '9C32108E9A1C78B090A95C2A219F244DD5F067D4CAF68FB0F967103F3F20839C'
Add-Type -AssemblyName System.IO.Compression.FileSystem
$archive = [IO.Compression.ZipFile]::OpenRead((Join-Path $downloads 'onnxruntime.nupkg'))
try {
    foreach ($entry in $archive.Entries) {
        $destination = $null
        if ($entry.FullName -like 'build/native/include/*.h') { $destination = Join-Path $sdkRoot ('include\' + $entry.Name) }
        elseif ($entry.FullName -like 'runtimes/win-x64/native/*' -and $entry.Name) { $destination = Join-Path $sdkRoot ('lib\' + $entry.Name) }
        elseif ($entry.FullName -eq 'LICENSE') { $destination = Join-Path $sdkRoot 'THIRD_PARTY_LICENSE.txt' }
        if ($destination) { [IO.Compression.ZipFileExtensions]::ExtractToFile($entry, $destination, $true) }
    }
} finally { $archive.Dispose() }

$modelPath = Join-Path $projectRoot 'models\depth_anything_v2_small.onnx'
Get-VerifiedFile 'https://api.github.com/repos/Geekgineer/Depths-CPP/contents/models/vits.onnx?ref=main' $modelPath '7446D5EFE45FDC46D81C58E0A1226C478A2776F7C84DA12C3E245A472F04FE7C' -GitHubRaw
Get-VerifiedFile 'https://api.github.com/repos/opencv/opencv/contents/samples/data/aloeL.jpg?ref=5.0.0' (Join-Path $projectRoot 'samples\aloe.jpg') 'CCE5736808EFE80D9F04B118DBB978C344D4345672B332718C3E039A3EEB8EEE' -GitHubRaw
Write-Output 'Dependencies ready. Next: .\scripts\build.ps1'
exit 0
