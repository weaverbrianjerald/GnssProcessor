#!/usr/bin/env pwsh
# Build the GnssProcessor mathematical reference.
#
#   ./build.ps1            # build combined volume + all standalone PDFs
#   ./build.ps1 -Regen     # regenerate the code-derived tables first
#                          # (done automatically when generated/ is missing)
#   ./build.ps1 -Clean     # clean intermediates and PDFs, then build
#
# Requires a TeX distribution with latexmk + biber on PATH (MiKTeX or
# TeX Live).  -Regen additionally needs Python for gen_report_tables.py.
[CmdletBinding()]
param(
    [switch]$Regen,
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'
Set-Location $PSScriptRoot

$fragments = 'processing_modes', 'config_toggles', 'slip_detectors', 'state_keys' |
    ForEach-Object { "generated/$_.tex" }
$missing = $fragments | Where-Object { -not (Test-Path $_) }
if ($Regen -or $missing) {
    Write-Host '== generating code-derived tables =='
    python ../../scripts/gen_report_tables.py
    if ($LASTEXITCODE -ne 0) { throw 'gen_report_tables.py failed' }
}
if ($Clean) {
    Write-Host '== cleaning =='
    latexmk -C
}

Write-Host '== building (combined volume + standalone components) =='
latexmk            # @default_files in latexmkrc builds every target
if ($LASTEXITCODE -ne 0) { throw 'latexmk failed' }
Write-Host '== done; PDFs:'
Get-ChildItem -Filter *.pdf | Select-Object Name, Length
