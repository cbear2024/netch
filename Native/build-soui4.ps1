param(
    [string] $Source = (Join-Path $PSScriptRoot '../.tools/soui-4.7.0.1'),
    [string] $Build = (Join-Path $PSScriptRoot 'out/soui4-sdk'),
    [string] $CMake = 'cmake',
    [string] $Ninja = 'ninja',
    [int] $Jobs = 8
)

$ErrorActionPreference = 'Stop'
$Source = [IO.Path]::GetFullPath($Source)
$Build = [IO.Path]::GetFullPath($Build)
$revision = 'a96d6560a83aa2c53757731bac6c6e281e06cf7e'
if (-not (Test-Path -LiteralPath (Join-Path $Source '.git'))) {
    & git clone --depth 1 --branch 4.7.0.1 https://github.com/soui4/soui.git $Source
    if ($LASTEXITCODE) { throw 'SOUI4 clone failed' }
}
$actual = & git -C $Source rev-parse HEAD
if ($LASTEXITCODE -or $actual -ne $revision) { throw "Expected SOUI4 $revision in $Source" }
if (-not (Get-Command gcc -ErrorAction SilentlyContinue)) { throw 'Put the Qt-compatible MinGW toolchain on PATH' }

# SOUI4 4.7.0.1 uses MSVC flags and resource encoding in its Windows tree.
$global = Join-Path $Source '__cmake/global.cmake'
$content = [IO.File]::ReadAllText($global).Replace(' /MP /wd4100 /wd4189 /wd4996', '')
if (-not $content.Contains('set(CMAKE_SHARED_LIBRARY_PREFIX "")')) {
    $content = $content.Replace('set_property(GLOBAL PROPERTY USE_FOLDERS ON)', @'
set_property(GLOBAL PROPERTY USE_FOLDERS ON)
if(MINGW)
    set(CMAKE_SHARED_LIBRARY_PREFIX "")
endif()
'@)
}
[IO.File]::WriteAllText($global, $content)
$core = Join-Path $Source 'SOUI/CMakeLists.txt'
$content = [IO.File]::ReadAllText($core).Replace('set (source  ${source} soui.rc)', @'
if(NOT MINGW)
        set (source ${source} soui.rc)
    endif()
'@)
[IO.File]::WriteAllText($core, $content)
$content = [IO.File]::ReadAllText($core)
if (-not $content.Contains('target_link_libraries(soui4 imm32 version)')) {
    $content = $content.Replace('target_link_libraries(soui4 utilities4)', @'
target_link_libraries(soui4 utilities4)
if(MINGW)
    target_link_libraries(soui4 imm32 version)
endif()
'@)
    [IO.File]::WriteAllText($core, $content)
}
$sys = Join-Path $Source 'soui-sys-resource/CMakeLists.txt'
$content = [IO.File]::ReadAllText($sys)
if (-not $content.Contains('LINKER_LANGUAGE C')) {
    [IO.File]::AppendAllText($sys, @'

if(MINGW)
    set_target_properties(soui-sys-resource PROPERTIES LINKER_LANGUAGE C)
endif()
'@)
}

# MinGW implements __uuidof through explicit template declarations.
$controls = Join-Path $Source 'SOUI/include/interface/SCtrl-i.h'
$content = [IO.File]::ReadAllText($controls)
if (-not $content.Contains('__CRT_UUID_DECL(SOUI::')) {
    $defs = foreach ($item in [regex]::Matches($content, 'DECLARE_INTERFACE_IID_\((\w+),\s*\w+,\s*"([0-9a-fA-F-]{36})"\)')) {
        $name = $item.Groups[1].Value
        $guid = $item.Groups[2].Value -split '-'
        $tail = $guid[3] + $guid[4]
        $parts = @($guid[0], $guid[1], $guid[2]) + @(for ($i = 0; $i -lt 16; $i += 2) { $tail.Substring($i, 2) })
        "__CRT_UUID_DECL(SOUI::$name, " + (($parts | ForEach-Object { "0x$_" }) -join ', ') + ')'
    }
    $end = $content.LastIndexOf('#endif')
    $content = $content.Insert($end, "#ifdef __MINGW32__`n" + ($defs -join "`n") + "`n#endif`n")
    [IO.File]::WriteAllText($controls, $content)
}

Get-ChildItem -LiteralPath $Source -Filter '*.rc' -Recurse -File | ForEach-Object {
    $bytes = [IO.File]::ReadAllBytes($_.FullName)
    if ($bytes.Length -gt 2 -and $bytes[0] -eq 255 -and $bytes[1] -eq 254) {
        [IO.File]::WriteAllText($_.FullName, [Text.Encoding]::Unicode.GetString($bytes, 2, $bytes.Length - 2))
    }
}
Get-ChildItem -LiteralPath (Join-Path $Source 'SOUI/src') -Filter '*.cpp' -Recurse -File | ForEach-Object {
    $original = [IO.File]::ReadAllText($_.FullName)
    $changed = [regex]::Replace($original, '(SASSERT_FMT[AW]?\([^,]+, )(L?)("[^"\r\n]*"\);)', '$1$2"%s", $2$3')
    if ($original -ne $changed) { [IO.File]::WriteAllText($_.FullName, $changed) }
}

& $CMake -S $Source -B $Build -G Ninja "-DCMAKE_MAKE_PROGRAM=$Ninja" '-DCMAKE_POLICY_VERSION_MINIMUM=3.5' '-DCMAKE_BUILD_TYPE=Release' '-DOUTPATH_WITHOUT_TYPE=ON' '-DXP_TOOLSET=OFF'
if ($LASTEXITCODE) { throw 'SOUI4 configuration failed' }
& $CMake --build $Build --target soui4 utilities4 render-gdi imgdecoder-png soui-sys-resource -j $Jobs
if ($LASTEXITCODE) { throw 'SOUI4 build failed' }
