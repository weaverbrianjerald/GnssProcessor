<#
.SYNOPSIS
  Assembles a binaries hand-over folder: the Release gnss_processor.exe, its
  runtime DLLs, the static data, a starting PPP config, the plotting package and
  an optional sample day, so PPP runs on a machine with no build tools.

.DESCRIPTION
  Nothing is uploaded or published: the script only copies files into -Out.
  The folder it writes is described in docs\onboarding\binaries_handoff.md.

  Layout written under -Out:
    bin\           gnss_processor.exe, the vcpkg DLLs of the build tree (gtest
                   excluded), the MSVC runtime and OpenMP DLLs of the pinned
                   compiler (14.51), so no Visual C++ Redistributable install is
                   needed
    data\static\   atx\igs20.atx, nc\EOT20_load.nc, gpt3\gpt3_5.grd
    data\<YYYY-DOY>\  with -SampleDate: the products of that day (SP3 and CLK of
                   the day before and after too) and the observation folder of
                   -SampleStation
    config\ppp_own_rinex.json   config\ppp_internal.json with
                   files.internal_data_root set to the ABSOLUTE path of data\
                   (a relative root resolves under the source folder baked into
                   the exe at configure time, which does not exist on another
                   machine) and, with a sample, observation_path set to it
    config\ppp_start_dual.json  config\ppp_start_dual.json (GPS + Galileo, dual
                   frequency, the signals the CODE bias file covers) with the
                   same two edits; the first config to run
    config\ppp_rtk_start.json   config\ppp_rtk_start.json (PPP-RTK with integer
                   fixing, four systems, every band) with the same two edits;
                   the best Nome result of the shipped configs
    pyviz\       the plotting package (needs Python with pyviz\requirements.txt)
    tools\         rinex_multipath.py, compare_ppp_runs.py, fetch_products.py, rinex_trim.py
                   from scripts\ (same Python; the last two need no package)
    check_cpu.ps1  prints whether the CPU has AVX2 (the default build needs it);
                   runs in Windows PowerShell 5.1 and PowerShell 7
    MANIFEST.txt   commit, GNSS_ARCH of the build tree, exe SHA-256, file list
    LICENSE, CITATION.cff

.PARAMETER RepoRoot
  The checkout that holds config\, pyviz\ and data\. Default: this script's repo.
.PARAMETER BuildDir
  The Release build tree. Default: <RepoRoot>\build\x64-Release. An SSE2 build
  (wt_build.ps1 -Arch SSE2) is build\x64-Release-sse2.
.PARAMETER DataRoot
  Where data\static and the sample day are read. Default: <RepoRoot>\data.
.PARAMETER Out
  Destination folder; must not exist yet. Default:
  D:\GnssProcessorSupport\handoff\gnss_processor_<yyyy-MM-dd>.
.PARAMETER SampleDate
  Optional YYYY-DOY of a sample day to ship (e.g. 2024-129).
.PARAMETER SampleStation
  Folder name under data\<SampleDate>\obs\ to ship (e.g. nya200nor).
.PARAMETER NoEot20
  Leave out EOT20_load.nc (273 MiB); the shipped config then needs
  model_corrections.enable_ocean_tide_loading false.

.EXAMPLE
  scripts\make_handoff_bundle.ps1 -SampleDate 2024-129 -SampleStation nya200nor
#>
[CmdletBinding()]
param(
    [string]$RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path,
    [string]$BuildDir,
    [string]$DataRoot,
    [string]$Out = ("D:\GnssProcessorSupport\handoff\gnss_processor_" + (Get-Date -Format 'yyyy-MM-dd')),
    [string]$SampleDate,
    [string]$SampleStation,
    [switch]$NoEot20
)

$ErrorActionPreference = 'Stop'
if (-not $BuildDir) { $BuildDir = Join-Path $RepoRoot 'build\x64-Release' }
if (-not $DataRoot) { $DataRoot = Join-Path $RepoRoot 'data' }

$vsRoot  = 'C:\Program Files\Microsoft Visual Studio\18\Community'
$msvcVer = '14.51'

function Copy-Required([string]$src, [string]$dstDir) {
    if (-not (Test-Path $src)) { throw "Missing: $src" }
    New-Item -ItemType Directory -Force $dstDir | Out-Null
    Copy-Item $src $dstDir
}

# ---- checks ---------------------------------------------------------------
$exe = Join-Path $BuildDir 'gnss_processor.exe'
if (-not (Test-Path $exe)) { throw "No Release exe at $exe (build: scripts\wt_build.ps1 -Config x64-Release)" }
$cache = Join-Path $BuildDir 'CMakeCache.txt'
$buildType = (Select-String -Path $cache -Pattern '^CMAKE_BUILD_TYPE:\w+=(.*)$').Matches[0].Groups[1].Value
if ($buildType -ne 'Release') { throw "Build tree $BuildDir is '$buildType', not Release (data runs are Release only)" }
$archHit = Select-String -Path $cache -Pattern '^GNSS_ARCH:\w+=(.*)$' | Select-Object -First 1
$arch = if ($archHit) { $archHit.Matches[0].Groups[1].Value } else { 'unknown' }
if (Test-Path $Out) { throw "Destination exists: $Out (choose another -Out or remove it)" }
if ($SampleDate -and -not $SampleStation) { throw "-SampleDate needs -SampleStation" }

$redist = Get-ChildItem "$vsRoot\VC\Redist\MSVC" -Directory -Filter "$msvcVer.*" | Select-Object -First 1
if (-not $redist) { throw "No MSVC $msvcVer redistributable folder under $vsRoot\VC\Redist\MSVC" }
$crt = Join-Path $redist.FullName 'x64\Microsoft.VC145.CRT'
$omp = Join-Path $redist.FullName 'x64\Microsoft.VC145.OpenMP'

# ---- bin ------------------------------------------------------------------
$bin = Join-Path $Out 'bin'
New-Item -ItemType Directory -Force $bin | Out-Null
Copy-Item $exe $bin
Get-ChildItem $BuildDir -Filter '*.dll' | Where-Object { $_.Name -notlike 'gtest*' } |
    ForEach-Object { Copy-Item $_.FullName $bin }
Get-ChildItem $crt -Filter '*.dll' | ForEach-Object { Copy-Item $_.FullName $bin }
Get-ChildItem $omp -Filter '*.dll' | ForEach-Object { Copy-Item $_.FullName $bin }

# ---- static data ----------------------------------------------------------
$dataOut = Join-Path $Out 'data'
Copy-Required (Join-Path $DataRoot 'static\atx\igs20.atx')  (Join-Path $dataOut 'static\atx')
Copy-Required (Join-Path $DataRoot 'static\gpt3\gpt3_5.grd') (Join-Path $dataOut 'static\gpt3')
if (-not $NoEot20) {
    Copy-Required (Join-Path $DataRoot 'static\nc\EOT20_load.nc') (Join-Path $dataOut 'static\nc')
}

# ---- optional sample day --------------------------------------------------
$sampleObs = $null
if ($SampleDate) {
    if ($SampleDate -notmatch '^(\d{4})-(\d{3})$') { throw "-SampleDate must be YYYY-DOY" }
    $d0 = (Get-Date -Year ([int]$Matches[1]) -Month 1 -Day 1).Date.AddDays([int]$Matches[2] - 1)
    $dayDir = { param($d) '{0:D4}-{1:D3}' -f $d.Year, $d.DayOfYear }
    $obsDay = Join-Path $DataRoot "$SampleDate\products"
    if (-not (Test-Path $obsDay)) { throw "No products folder $obsDay" }
    # The observation day: every product the resolver reads from it (SP3, CLK,
    # BIA, ERP, broadcast navigation). INX and SINEX files are not read by PPP.
    $dst = Join-Path $dataOut "$SampleDate\products"
    New-Item -ItemType Directory -Force $dst | Out-Null
    Get-ChildItem $obsDay -File | Where-Object { $_.Extension -match '^\.(sp3|clk|bia|bsx|erp|rnx)$' } |
        ForEach-Object { Copy-Item $_.FullName $dst }
    # The neighbour days: SP3 and CLK only (the interpolation window).
    foreach ($d in @($d0.AddDays(-1), $d0.AddDays(1))) {
        $nd = & $dayDir $d
        $src = Join-Path $DataRoot "$nd\products"
        if (-not (Test-Path $src)) { Write-Warning "No products for neighbour day $nd (orbit interpolation at the day edges is weaker)"; continue }
        $ndst = Join-Path $dataOut "$nd\products"
        New-Item -ItemType Directory -Force $ndst | Out-Null
        Get-ChildItem $src -File | Where-Object { $_.Extension -match '^\.(sp3|clk)$' } |
            ForEach-Object { Copy-Item $_.FullName $ndst }
    }
    $obsSrc = Join-Path $DataRoot "$SampleDate\obs\$SampleStation"
    if (-not (Test-Path $obsSrc)) { throw "No observation folder $obsSrc" }
    $obsDst = Join-Path $dataOut "$SampleDate\obs\$SampleStation"
    New-Item -ItemType Directory -Force $obsDst | Out-Null
    Copy-Item (Join-Path $obsSrc '*') $obsDst
    $first = Get-ChildItem $obsDst -File | Sort-Object Name | Select-Object -First 1
    $sampleObs = "data/$SampleDate/obs/$SampleStation/$($first.Name)"
}

# ---- config ---------------------------------------------------------------
# Line edits on the commented JSON of config\ppp_internal.json (the loader
# accepts // comments; a JSON parser round trip would drop them).
$cfgDir = Join-Path $Out 'config'
New-Item -ItemType Directory -Force $cfgDir | Out-Null
$dataAbs = ((Resolve-Path $dataOut).Path) -replace '\\', '/'
$obsLine = if ($sampleObs) { "    `"observation_path`": `"$sampleObs`"" } else { "    `"observation_path`": `"`"   // set to the RINEX file, relative to the folder the run starts from" }
# The same line edits on each shipped config: the data root made absolute, the
# observation path set to the sample (commented alternatives dropped), and the
# ocean tide loading switched off without EOT20.
function Write-ShippedConfig([string]$srcName, [string]$dstName) {
    $outLines = foreach ($l in (Get-Content (Join-Path $RepoRoot "config\$srcName"))) {
        if ($l -match '^\s*"internal_data_root"\s*:') { "    `"internal_data_root`": `"$dataAbs`",   // absolute: a relative root resolves under the build machine's source folder" }
        elseif ($l -match '^\s*//\s*"observation_path"') { continue }
        elseif ($l -match '^\s*"observation_path"\s*:') { $obsLine }
        elseif ($NoEot20 -and $l -match '"enable_ocean_tide_loading"\s*:\s*true') { $l -replace 'true', 'false' }
        else { $l }
    }
    Set-Content -Path (Join-Path $cfgDir $dstName) -Value $outLines -Encoding utf8NoBOM
}
Write-ShippedConfig 'ppp_internal.json'   'ppp_own_rinex.json'
Write-ShippedConfig 'ppp_start_dual.json' 'ppp_start_dual.json'
Write-ShippedConfig 'ppp_rtk_start.json'  'ppp_rtk_start.json'

# ---- plotting package, analysis scripts, licence, CPU check ---------------
Copy-Item (Join-Path $RepoRoot 'pyviz') (Join-Path $Out 'pyviz') -Recurse -Exclude '__pycache__'
Get-ChildItem (Join-Path $Out 'pyviz') -Recurse -Directory -Filter '__pycache__' | Remove-Item -Recurse -Force
$toolsDir = New-Item -ItemType Directory -Force (Join-Path $Out 'tools')
foreach ($t in 'rinex_multipath.py', 'compare_ppp_runs.py', 'fetch_products.py', 'rinex_trim.py') {
    Copy-Item (Join-Path $RepoRoot "scripts\$t") $toolsDir
}
Copy-Item (Join-Path $RepoRoot 'LICENSE'), (Join-Path $RepoRoot 'CITATION.cff') $Out
# The check asks Windows (IsProcessorFeaturePresent), so it runs in the Windows
# PowerShell 5.1 of a new machine as well as in PowerShell 7; the .NET
# System.Runtime.Intrinsics type exists only in PowerShell 7.
Set-Content -Path (Join-Path $Out 'check_cpu.ps1') -Encoding utf8NoBOM -Value @(
    '# Prints True when this CPU has AVX2. The default build (GNSS_ARCH=AVX2) needs it;'
    '# without it the exe stops at start with an illegal-instruction error, and an'
    '# SSE2 build (scripts\wt_build.ps1 -Arch SSE2) is shipped instead.'
    '# Windows PowerShell 5.1 or PowerShell 7: powershell -ExecutionPolicy Bypass -File check_cpu.ps1'
    '$k = Add-Type -MemberDefinition ''[DllImport("kernel32.dll")] public static extern bool IsProcessorFeaturePresent(int feature);'' -Name Cpu -Namespace GnssCheck -PassThru'
    '"AVX2 supported: " + $k::IsProcessorFeaturePresent(40)   # 40 = PF_AVX2_INSTRUCTIONS_AVAILABLE'
)

# ---- manifest -------------------------------------------------------------
$commit = (& git -C $RepoRoot rev-parse --short HEAD 2>$null)
$dirty  = (& git -C $RepoRoot status --porcelain --untracked-files=no 2>$null)
$sha    = (Get-FileHash $exe -Algorithm SHA256).Hash.ToLower()
$files  = Get-ChildItem $Out -Recurse -File | Where-Object { $_.FullName -notlike '*\pyviz\*' } |
          ForEach-Object { '{0,12}  {1}' -f $_.Length, $_.FullName.Substring($Out.Length + 1) }
Set-Content -Path (Join-Path $Out 'MANIFEST.txt') -Encoding utf8NoBOM -Value (@(
    "GnssProcessor binaries hand-over, assembled $(Get-Date -Format 'yyyy-MM-dd HH:mm')"
    "commit          : $commit$(if ($dirty) { ' (working tree had uncommitted changes)' })"
    "build tree      : $BuildDir"
    "GNSS_ARCH       : $arch$(if ($arch -eq 'AVX2') { ' (the CPU needs AVX2: run check_cpu.ps1)' })"
    "exe SHA-256     : $sha"
    "MSVC runtime    : $($redist.Name) (copied into bin\)"
    "data root       : $dataAbs (written into the three configs of config\; edit it after moving the folder)"
    "configs         : config\ppp_start_dual.json (PPP, GPS + Galileo, dual frequency; run this first),"
    "                  config\ppp_rtk_start.json (PPP-RTK with integer fixing; the best Nome result),"
    "                  config\ppp_own_rinex.json (config\ppp_internal.json: PPP, four systems, every band)"
    "sample          : $(if ($sampleObs) { $sampleObs } else { 'none' })"
    "pyviz           : plotting package; needs Python 3.13 with pyviz\requirements.txt"
    "tools           : rinex_multipath.py (code multipath from RINEX), compare_ppp_runs.py (two runs side by side),"
    "                  fetch_products.py (products of a day, no account), rinex_trim.py (RINEX window and header edits)"
    "guide           : docs/onboarding/binaries_handoff.md and own_rinex.md of the repository"
    ""
    "Files (pyviz\ not listed):"
) + $files)

Write-Host "Hand-over folder written: $Out" -ForegroundColor Green
Write-Host "  GNSS_ARCH=$arch, exe sha256 $($sha.Substring(0,16)), sample: $(if ($sampleObs) { $sampleObs } else { 'none' })"
