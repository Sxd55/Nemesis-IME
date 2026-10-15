# -*- coding: utf-8 -*-
$ErrorActionPreference = 'Stop'

$srcDir = $PSScriptRoot
$appDataDir = Join-Path $env:LOCALAPPDATA "MMfreeIME"

Write-Host "0. Stopping MMfreeWebUI if running..."
Stop-Process -Name "MMfreeWebUI" -Force -ErrorAction SilentlyContinue
Start-Sleep -Milliseconds 300

Write-Host "1. Deploying to AppData MMfreeIME dir: $appDataDir ..."
if (!(Test-Path $appDataDir)) {
    New-Item -ItemType Directory -Path $appDataDir -Force | Out-Null
}

$targetDll = Join-Path $appDataDir "tip_x64.dll"
if (Test-Path $targetDll) {
    $timestamp = (Get-Date).ToString("yyyyMMdd_HHmmss")
    $backupName = "tip_x64.old_" + $timestamp + ".dll"
    try {
        Rename-Item -Path $targetDll -NewName $backupName -Force
        Write-Host "   Renamed locked DLL to $backupName"
    } catch {
        Write-Host "   Rename notice: $($_.Exception.Message)"
    }
}

if (Test-Path (Join-Path $srcDir "tip_x64.dll")) {
    Copy-Item -Path (Join-Path $srcDir "tip_x64.dll") -Destination $targetDll -Force
    Write-Host "   Deployed tip_x64.dll"
}
if (Test-Path (Join-Path $srcDir "MMfreeSetup.exe")) {
    Copy-Item -Path (Join-Path $srcDir "MMfreeSetup.exe") -Destination (Join-Path $appDataDir "MMfreeSetup.exe") -Force
    Write-Host "   Deployed MMfreeSetup.exe"
}
if (Test-Path (Join-Path $srcDir "MMfreeWebUI.exe")) {
    Copy-Item -Path (Join-Path $srcDir "MMfreeWebUI.exe") -Destination (Join-Path $appDataDir "MMfreeWebUI.exe") -Force
    Write-Host "   Deployed MMfreeWebUI.exe"
}
if (Test-Path (Join-Path $srcDir "cand_web.html")) {
    Copy-Item -Path (Join-Path $srcDir "cand_web.html") -Destination (Join-Path $appDataDir "cand_web.html") -Force
    Write-Host "   Deployed cand_web.html"
}
if (Test-Path (Join-Path $srcDir "tip_lex.dat")) {
    $targetLex = Join-Path $appDataDir "tip_lex.dat"
    if (!(Test-Path $targetLex)) {
        Copy-Item -Path (Join-Path $srcDir "tip_lex.dat") -Destination $targetLex -Force
        Write-Host "   Deployed tip_lex.dat"
    }
}

Write-Host "2. Deployment SUCCESS! Target DLL details:"
if (Test-Path $targetDll) {
    Get-Item $targetDll | Select-Object FullName, Length, LastWriteTime
}
