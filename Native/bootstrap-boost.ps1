param([string] $CacheRoot = (Join-Path $PSScriptRoot '..\.tools'))
$ErrorActionPreference = 'Stop'
$cache = [IO.Path]::GetFullPath($CacheRoot)
$boost = Join-Path $cache 'boost_1_87_0'
$version = Join-Path $boost 'boost\version.hpp'
if ((Test-Path -LiteralPath $version) -and (Select-String -LiteralPath $version -Pattern '^#define BOOST_VERSION\s+108700' -Quiet)) {
    Write-Output $boost
    return
}
New-Item -ItemType Directory -Path $cache -Force | Out-Null
$archive = Join-Path $cache 'boost_1_87_0.7z'
# Published by https://archives.boost.io/release/1.87.0/source/boost_1_87_0.7z.json
$expected = 'db6b7d77a2286ebe79d4aa7252c08b051d271fd8b013b6b18bc7a966552c1139'
if (-not (Test-Path -LiteralPath $archive)) {
    Invoke-WebRequest 'https://archives.boost.io/release/1.87.0/source/boost_1_87_0.7z' -OutFile $archive
}
if ((Get-FileHash -LiteralPath $archive -Algorithm SHA256).Hash.ToLowerInvariant() -ne $expected) {
    throw "Boost archive SHA-256 mismatch: $archive"
}
$sevenZip = Get-Command 7z.exe -ErrorAction SilentlyContinue
$extractor = if ($sevenZip) { $sevenZip.Source } else { Join-Path $PSScriptRoot '..\Netch\Resources\7za.exe' }
if (-not (Test-Path -LiteralPath $extractor)) { throw '7-Zip is required to extract the verified Boost headers' }
& $extractor x $archive "-o$cache" 'boost_1_87_0/boost/*' -y | Out-Null
if ($LASTEXITCODE -ne 0) { throw "Boost extraction failed: $LASTEXITCODE" }
if (-not (Test-Path -LiteralPath $version)) { throw 'Boost extraction did not produce the expected header directory' }
Write-Output $boost
