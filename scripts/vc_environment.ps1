<#
.SYNOPSIS
  Gives the build scripts the compiler's environment without running
  vcvars64.bat every time.

.DESCRIPTION
  vcvars64.bat makes about 50,000 small file operations (cmd opens a batch file
  again for every line).  On an idle machine that is 5 to 15 s, on a loaded one
  25 s to several minutes, before every build, however small.  Its answer only
  changes when Visual Studio or a Windows SDK does.

  This script runs it once from a bare environment and keeps the answer as a
  batch file of `set` lines.  It returns the command that a build script puts
  first in its cmd chain, and prints one line that says which environment that is
  ("Environment: ...").

  Where the file lives: in the user's temporary folder, one for all worktrees,
  gnss_vc_environment_<what it is for>_<when made>_<process>.bat.  What it is for
  is a hash of the compiler version asked for, x64, the Visual Studio folder, the
  installed toolsets and Windows SDKs and the dates of the batch files; the first
  of these stand readable in the file's head and are compared again before use.  A
  build that asks for anything else, or a machine that has changed, makes a new
  file.

  Two builds at once: each maker writes a file of its own under a name nobody
  else uses and gives it its final name in one step, so a build reads a whole
  file or does not see it.  A file is never written twice.  The newest is used.
  An older one goes when the file made after it has stood for a day: by then a
  build that chose the older one has long read it, however old it was.  Files made
  for something else (another compiler, an earlier state of the machine) stay: a
  build may be using them, and they take 6 kB each.

  vcvars64.bat itself runs when the caller already has a compiler environment
  (INCLUDE, LIB or LIBPATH), or when the answer cannot be made or looks wrong.
  -Renew makes a new file in any case (a build script's -Reconfigure).

.EXAMPLE
  $inner += "$(& "$PSScriptRoot\vc_environment.ps1" -VsRoot $vsRoot -MsvcVer 14.51) >nul"
#>
param(
    [Parameter(Mandatory)][string]$VsRoot,
    [Parameter(Mandatory)][string]$MsvcVer,
    [switch]$Renew
)
$ErrorActionPreference = 'Stop'
$bat   = "$VsRoot\VC\Auxiliary\Build\vcvars64.bat"
$plain = "`"$bat`" -vcvars_ver=$MsvcVer"

function Use-Original([string]$why) {
    Write-Host "Environment: vcvars64.bat itself, MSVC $MsvcVer x64 ($why)"
    $plain
}
function Use-Kept($file, [string]$what) {
    Write-Host "Environment: $($file.FullName) ($what)"
    "`"$($file.FullName)`""
}

if ($env:INCLUDE -or $env:LIB -or $env:LIBPATH) { return Use-Original 'the caller has a compiler environment already' }
try {
    $for  = "@rem for: MSVC $MsvcVer | x64 | $VsRoot"
    $on   = @('format 2', $for)
    $on  += (Get-ChildItem "$VsRoot\VC\Tools\MSVC" -Directory).Name | Sort-Object
    $on  += (Get-ChildItem "${env:ProgramFiles(x86)}\Windows Kits\10\Include" -Directory -ErrorAction SilentlyContinue).Name | Sort-Object
    $on  += (Get-Item $bat, "$VsRoot\VC\Auxiliary\Build\vcvarsall.bat", "$VsRoot\Common7\Tools\VsDevCmd.bat").LastWriteTimeUtc.Ticks
    $sha  = [System.Security.Cryptography.SHA256]::HashData([System.Text.Encoding]::UTF8.GetBytes($on -join "`n"))
    $name = "gnss_vc_environment_$([Convert]::ToHexString($sha).Substring(0, 16))"
    $dir  = [System.IO.Path]::GetTempPath()
    if (-not $Renew) {
        $kept = Get-ChildItem $dir -Filter "${name}_*.bat" | Sort-Object Name | Select-Object -Last 1
        if ($kept) {
            $head = Get-Content $kept.FullName -TotalCount 2
            if ($head[0] -ceq $for) { return Use-Kept $kept ($head[1] -replace '^@rem ') }
        }
    }

    # the bare environment the batch file runs in, so that nothing of the caller's gets into the answer
    $base = @{ PATH = "$env:SystemRoot\System32;$env:SystemRoot;$env:SystemRoot\System32\Wbem"; VSCMD_SKIP_SENDTELEMETRY = '1' }
    foreach ($n in 'SystemRoot', 'SystemDrive', 'ComSpec', 'PATHEXT', 'TEMP', 'TMP', 'OS', 'USERPROFILE', 'APPDATA', 'LOCALAPPDATA', 'ProgramData',
                   'ProgramFiles', 'ProgramFiles(x86)', 'ProgramW6432', 'CommonProgramFiles', 'CommonProgramFiles(x86)', 'CommonProgramW6432',
                   'PROCESSOR_ARCHITECTURE', 'NUMBER_OF_PROCESSORS') {
        $v = [Environment]::GetEnvironmentVariable($n)
        if ($v) { $base[$n] = $v }
    }
    $start = [System.Diagnostics.ProcessStartInfo]::new("$env:SystemRoot\System32\cmd.exe", "/d /c `"$plain >nul 2>nul && set`"")
    $start.UseShellExecute = $false
    $start.RedirectStandardOutput = $true
    $start.Environment.Clear()
    foreach ($n in $base.Keys) { $start.Environment[$n] = $base[$n] }
    $run   = [System.Diagnostics.Process]::Start($start)
    $after = @{}
    foreach ($line in ($run.StandardOutput.ReadToEnd() -split "`r?`n")) {
        $at = $line.IndexOf('=')
        if ($at -gt 0) { $after[$line.Substring(0, $at)] = $line.Substring($at + 1) }
    }
    $run.WaitForExit()
    $where = "$($after['PATH'])".IndexOf($base.PATH)
    if ($run.ExitCode -ne 0 -or -not $after['INCLUDE'] -or -not $after['LIB'] -or $where -lt 0 -or
        "$($after['VCToolsVersion'])" -notlike "$MsvcVer.*" -or $after['VSCMD_ARG_TGT_ARCH'] -ne 'x64' -or
        -not (Test-Path "$($after['VCToolsInstallDir'])bin\Hostx64\x64\cl.exe")) { return Use-Original 'its answer looks wrong, nothing is kept' }

    # the caller's own PATH stays where vcvars64.bat leaves it: between what is put before it and what comes after it
    $what  = "toolset $($after['VCToolsVersion']) x64, Windows SDK $("$($after['WindowsSDKVersion'])".TrimEnd('\')), made $(Get-Date -Format 'yyyy-MM-dd HH:mm:ss')"
    $text  = @($for, "@rem $what", '@rem What vcvars64.bat sets, kept by scripts\vc_environment.ps1.  Delete this file to have it made again.')
    $text += '@set "PATH={0}%PATH%{1}"' -f ($after['PATH'].Substring(0, $where) -replace '%', '%%'), ($after['PATH'].Substring($where + $base.PATH.Length) -replace '%', '%%')
    foreach ($n in $after.Keys | Sort-Object) {
        if ($n -in 'PATH', 'PROMPT', 'VSCMD_SKIP_SENDTELEMETRY' -or $n -like '__VSCMD_PREINIT_*' -or $after[$n] -ceq $base[$n]) { continue }
        $text += '@set "{0}={1}"' -f $n, ($after[$n] -replace '%', '%%')
    }
    $text += '@exit /b 0'
    $file  = Join-Path $dir "${name}_$(Get-Date -Format 'yyyyMMdd-HHmmss')_$PID.bat"
    [System.IO.File]::WriteAllText("$file.part", ($text -join "`r`n") + "`r`n", [System.Text.Encoding]::Default)
    Move-Item "$file.part" $file                       # no -Force: the name is this process's own
    # the age of the file made after it counts, not its own: a build may have chosen this one a moment ago
    $all = @(Get-ChildItem $dir -Filter "${name}_*.bat" | Sort-Object Name)
    for ($i = 0; $i -lt $all.Count - 1; $i++) {
        if ($all[$i + 1].LastWriteTime -lt (Get-Date).AddDays(-1)) { Remove-Item $all[$i].FullName -ErrorAction SilentlyContinue }
    }
    # what a maker that was stopped left unfinished: no build reads it
    Get-ChildItem $dir -Filter 'gnss_vc_environment_*.part' | Where-Object { $_.LastWriteTime -lt (Get-Date).AddDays(-1) } |
        Remove-Item -ErrorAction SilentlyContinue
    return Use-Kept (Get-Item $file) $what
}
catch {
    return Use-Original "$($_.Exception.Message)"
}
