param(
    [string] $PackageDir = (Join-Path $PSScriptRoot 'out/package'),
    [string] $OutputExe  = (Join-Path $PSScriptRoot 'out/NetchSetup-3.0.0-x64.exe')
)

$ErrorActionPreference = 'Stop'

$mingwBin = Join-Path $PSScriptRoot '..\.tools\Qt\Tools\mingw1310_64\bin'
if (-not (Test-Path (Join-Path $mingwBin 'g++.exe'))) {
    throw "MinGW g++ not found at $mingwBin"
}

$gxx     = Join-Path $mingwBin 'g++.exe'
$windres = Join-Path $mingwBin 'windres.exe'
$strip   = Join-Path $mingwBin 'strip.exe'

$srcDir  = Join-Path $PSScriptRoot 'src\installer'
$workDir = Join-Path $PSScriptRoot 'out\installer-build'
New-Item -ItemType Directory -Force -Path $workDir | Out-Null

$packer = Join-Path $workDir 'netch_pack.exe'
$payload = Join-Path $workDir 'payload.npk'
$resObj = Join-Path $workDir 'installer_res.o'

Write-Host "Building netch_pack.exe..."
& $gxx -std=c++20 -O2 -Wall -Wextra (Join-Path $srcDir 'pack.cpp') -lz -static -static-libgcc -static-libstdc++ -o $packer
if ($LASTEXITCODE -ne 0) { throw "Failed compiling pack.cpp" }

Write-Host "Packing $PackageDir -> $payload..."
& $packer $PackageDir $payload
if ($LASTEXITCODE -ne 0) { throw "Failed packing payload" }

Write-Host "Compiling Win32 resources..."
$payloadForRc = ($payload -replace '\\', '/')
& $windres "-I$srcDir" "-DPAYLOAD_FILE=`"`"$payloadForRc`"`"" -i (Join-Path $srcDir 'installer.rc') -o $resObj
if ($LASTEXITCODE -ne 0) { throw "Failed compiling installer.rc" }

Write-Host "Compiling $OutputExe..."
& $gxx -std=c++20 -O2 -Wall -Wextra -municode -mwindows `
    (Join-Path $srcDir 'main.cpp') $resObj `
    -lz -lcomctl32 -lole32 -lshell32 -lshlwapi -luuid `
    -static -static-libgcc -static-libstdc++ `
    -o $OutputExe
if ($LASTEXITCODE -ne 0) { throw "Failed compiling installer main.cpp" }

& $strip $OutputExe
if ($LASTEXITCODE -ne 0) { throw "Failed stripping installer" }

Remove-Item $workDir -Recurse -Force -ErrorAction SilentlyContinue
$info = Get-Item $OutputExe
Write-Host ("Built {0} ({1:N2} MB)" -f $info.FullName, ($info.Length / 1MB))
