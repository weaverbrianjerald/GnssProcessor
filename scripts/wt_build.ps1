<#
.SYNOPSIS
  Worktree-local clone of scripts/vs2026_build.ps1.

.DESCRIPTION
  scripts\vs2026_build.ps1 hard-codes $proj = 'C:\GnssProcessor', so running it
  from a git worktree configures and builds the MAIN tree.  This wrapper is
  byte-identical to it except that the project root is resolved from the
  script's OWN location ($PSScriptRoot\..), so a worktree gets its own
  build\x64-Debug / build\x64-Release.  Everything else -- the vcvars64 path
  (VS 2026 Community), the pinned MSVC 14.51 compiler and the automatic
  reconfigure of a tree built by another compiler, the pinned bundled CMake
  4.3.1, the configure args, the "never touch PATH inside the cmd chain" rule --
  is verbatim from the canonical wrapper.

  NOT a replacement for scripts\vs2026_build.ps1: the main tree keeps using
  that one.  This exists so a worktree agent never writes into
  C:\GnssProcessor\build.

  AVX2 is the default build since 2026-11-07 (CMake cache GNSS_ARCH, card AV2).
  -Arch SSE2 configures a separate tree, build\<Config>-sse2, with GNSS_ARCH=SSE2
  (the build before that date), for comparisons against older baselines.
  Without it the configure line and the tree are the ones above.

  Build options (card BLD, 2026-12-02).  The default tree builds with the
  precompiled header (GNSS_PCH on) and without unity batches (GNSS_UNITY off).
  -Unity configures a separate tree, build\<Config>-unity, with GNSS_UNITY=ON
  (gnss_core compiled as batches of 16: 42 to 44 % shorter full and
  configuration-header Release builds, outputs byte-identical).  A unity tree
  is configured again on every call (some seconds): the configuration scans the
  sources and leaves those whose internal names collide out of the batches.  A
  unity Debug tree compiles the test files in batches too (GNSS_UNITY_TESTS).  -Plain
  configures build\<Config>-plain with both off: the build that proves every
  source carries its own includes.  -TestFiles "tests/a.cpp;tests/b.cpp" sets
  GNSS_TEST_FILES on the chosen tree and builds gnss_tests_named (those test
  files and gnss_core only) unless -Target names another target; the tree keeps
  the list until a call names another one.  -Unity and -Plain exclude each other;
  either combines with -Arch SSE2.  A call configures at most once.
#>
[CmdletBinding()]
param(
    [ValidateSet('x64-Debug','x64-Release')]
    [string]$Config = 'x64-Debug',
    [string]$Target,
    [switch]$Reconfigure,
    [switch]$ConfigureOnly,
    [ValidateSet('','SSE2')]
    [string]$Arch = '',
    [switch]$Unity,
    [switch]$Plain,
    [string]$TestFiles
)
if ($Unity -and $Plain) { throw '-Unity and -Plain exclude each other' }

$ErrorActionPreference = 'Stop'

$vsRoot  = 'C:\Program Files\Microsoft Visual Studio\18\Community'
$msvcVer = '14.51'   # pinned compiler (see scripts\vs2026_build.ps1, .DESCRIPTION item 3)
$vcvars  = "$vsRoot\VC\Auxiliary\Build\vcvars64.bat"
$cmakeEx = "$vsRoot\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"

foreach ($p in @($vcvars, $cmakeEx)) {
    if (-not (Test-Path $p)) { throw "Not found: $p  (is VS 2026 Community installed?)" }
}
if (-not (Get-ChildItem "$vsRoot\VC\Tools\MSVC" -Directory -Filter "$msvcVer.*" -ErrorAction SilentlyContinue)) {
    throw "MSVC $msvcVer is not installed in $vsRoot. Add 'MSVC Build Tools v$msvcVer for x64/x86' (Visual Studio Installer: Modify, Individual components)."
}

# THE ONE DIFFERENCE from scripts\vs2026_build.ps1: root from $PSScriptRoot.
$proj      = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
$suffix    = $(if ($Arch) { "-$($Arch.ToLower())" } else { '' }) + $(if ($Unity) { '-unity' } elseif ($Plain) { '-plain' } else { '' })
$buildRoot = "$proj\build\$Config$suffix"
$buildType = if ($Config -eq 'x64-Debug') { 'Debug' } else { 'Release' }

$cfgArgs = @(
    '-G','Ninja'
    "-DCMAKE_BUILD_TYPE=$buildType"
    '-DCMAKE_TOOLCHAIN_FILE=C:/vcpkg/scripts/buildsystems/vcpkg.cmake'
    '-DVCPKG_TARGET_TRIPLET=x64-windows'
    '-DPython_EXECUTABLE=C:/Python313/python.exe'
    '-DPython_ROOT_DIR=C:/Python313'
    '-DPython_INCLUDE_DIRS=C:/Python313/include'
    '-DPython_LIBRARY_DIRS=C:/Python313/libs'
    '-DPython_LIBRARIES=C:/Python313/libs/python313.lib'
    '-DPython_FIND_STRATEGY=LOCATION'
    '-DPython_FIND_REGISTRY=NEVER'
)
if ($Arch) { $cfgArgs += "-DGNSS_ARCH=$Arch" }
if ($Unity) { $cfgArgs += '-DGNSS_UNITY=ON' }
if ($Plain) { $cfgArgs += '-DGNSS_PCH=OFF'; $cfgArgs += '-DGNSS_UNITY=OFF' }
if ($TestFiles -and -not $Target) { $Target = 'gnss_tests_named' }

# A tree configured with another compiler cannot be reused: mixing compilers in
# one tree fails to configure or leaves objects from the other compiler.
$cache = "$buildRoot\CMakeCache.txt"
if (-not $Reconfigure -and (Test-Path $cache)) {
    $hit = Select-String -Path $cache -Pattern '^CMAKE_CXX_COMPILER:\w+=(.*)$' | Select-Object -First 1
    $have = if ($hit) { $hit.Matches[0].Groups[1].Value } else { '' }
    $want = ("$vsRoot\VC\Tools\MSVC\$msvcVer." -replace '\\', '/')
    if (-not $have.StartsWith($want, [StringComparison]::OrdinalIgnoreCase)) {
        Write-Host "Tree was configured with another compiler ($have); reconfiguring for MSVC $msvcVer" -ForegroundColor Yellow
        $Reconfigure = $true
    }
}

if ($Reconfigure -and (Test-Path "$buildRoot\CMakeCache.txt")) {
    Write-Host "Removing stale cache: $buildRoot\CMakeCache.txt" -ForegroundColor Yellow
    Remove-Item "$buildRoot\CMakeCache.txt" -Force
    Remove-Item "$buildRoot\CMakeFiles" -Recurse -Force -ErrorAction SilentlyContinue
}

$needConfigure = -not (Test-Path "$buildRoot\CMakeCache.txt")

# Everything in ONE cmd invocation so the vcvars environment survives into
# cmake.  Do NOT prepend to PATH inside the chain -- cmd expands %PATH% when it
# parses the whole `a && b` line, i.e. BEFORE vcvars runs.
$inner = @()
# The environment: a kept copy of what vcvars64.bat sets, which takes the script minutes on a loaded machine.
$inner += "$(& "$PSScriptRoot\vc_environment.ps1" -VsRoot $vsRoot -MsvcVer $msvcVer -Renew:$Reconfigure) >nul"
# One configuration with everything this call sets.  A unity tree is configured on
# every call: the sources that must stay out of the batches are found there.
$cfg = @()
if ($needConfigure) { $cfg += $cfgArgs }
if ($TestFiles) {
    $cfg += "`"-DGNSS_TEST_FILES=$TestFiles`""
} elseif (-not $needConfigure) {
    # A tree kept from another commit may hold a list with files this checkout
    # does not have, and the configuration would stop at them.
    $hit = Select-String -Path $cache -Pattern '^GNSS_TEST_FILES:\w+=(.+)$' | Select-Object -First 1
    $gone = @(if ($hit) { $hit.Matches[0].Groups[1].Value -split ';' | Where-Object { $_ -and -not (Test-Path "$proj\$_") } })
    if ($gone) {
        Write-Host "The tree's list of test files is emptied: this checkout has no $($gone -join ', ')" -ForegroundColor Yellow
        $cfg += '"-DGNSS_TEST_FILES="'
    }
}
if ($Unity -or $cfg) {
    $inner += "`"$cmakeEx`" -S `"$proj`" -B `"$buildRoot`" $($cfg -join ' ')"
}
if (-not $ConfigureOnly) {
    $buildCmd = "`"$cmakeEx`" --build `"$buildRoot`""
    if ($Target) { $buildCmd += " --target $Target" }
    $inner += $buildCmd
}

$sw = [System.Diagnostics.Stopwatch]::StartNew()
Write-Host "=== VS 2026 ($Config$suffix) proj=$proj$(if($needConfigure){' [configuring]'})$(if($Target){" target=$Target"}) ===" -ForegroundColor Cyan
cmd /c ($inner -join ' && ') 2>&1
$rc = $LASTEXITCODE
$sw.Stop()

$color = if ($rc -eq 0) { 'Green' } else { 'Red' }
Write-Host ("=== exit $rc  ({0:N0}s) ===" -f $sw.Elapsed.TotalSeconds) -ForegroundColor $color
exit $rc
