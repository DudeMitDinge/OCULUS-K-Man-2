# SPDX-License-Identifier: AGPL-3.0-only
[CmdletBinding()]
param([string]$WebViewPackage)
$ErrorActionPreference = 'Stop'
if ($WebViewPackage) {
    $package = (Resolve-Path -LiteralPath $WebViewPackage).Path
}
Push-Location -LiteralPath $PSScriptRoot
try {
    $version = '1.0.3537.50'
    $expected = '5EA526BBD728ADDA0DA4D31219267E96460494A427E4894C4E09D9F320F4B9AA'
    $build = [IO.Directory]::CreateDirectory((Join-Path $PSScriptRoot 'build')).FullName
    if (-not $WebViewPackage) {
        $package = Join-Path $build "WebView2-$version.zip"
        if (-not (Test-Path -LiteralPath $package)) {
            Invoke-WebRequest -UseBasicParsing -Uri "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/$version/microsoft.web.webview2.$version.nupkg" -OutFile $package
        }
    }
    if ((Get-FileHash -LiteralPath $package -Algorithm SHA256).Hash -ne $expected) {
        throw 'WebView2 package checksum mismatch'
    }
    $webview = Join-Path $build "WebView2-$version"
    if (-not (Test-Path -LiteralPath $webview)) {
        Add-Type -AssemblyName System.IO.Compression.FileSystem
        [IO.Compression.ZipFile]::ExtractToDirectory($package, $webview)
    }
    cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TRY_COMPILE_CONFIGURATION=Release -DCMAKE_MSVC_DEBUG_INFORMATION_FORMAT=Embedded -DBUILD_TESTING=OFF -DKMAN2_SDK_ROOT=external/vst3sdk -DKMAN2_JSON_ROOT=external/json "-DKMAN2_WEBVIEW2_ROOT=$webview"
    if ($LASTEXITCODE) { throw 'CMake configuration failed' }
    cmake --build build --parallel 5 --target OCULUSKMan2 validator
    if ($LASTEXITCODE) { throw 'Build failed' }
    & .\build\bin\validator.exe .\build\VST3\Release\OCULUSKMan2.vst3
    if ($LASTEXITCODE) { throw 'VST3 validation failed' }
} finally {
    Pop-Location
}
