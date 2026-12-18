param([string]$InstallPath = (Join-Path $env:LOCALAPPDATA 'MMfreeIME'))
$ErrorActionPreference = 'Stop'
$workspacePath = $PSScriptRoot
$installPath = [IO.Path]::GetFullPath($InstallPath)
if (-not (Test-Path -LiteralPath (Join-Path $installPath 'tip_x64.dll'))) { throw 'Existing installed IME was not found.' }
$stamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$backupPath = Join-Path $installPath ('ui-backup-' + $stamp)
New-Item -ItemType Directory -Path $backupPath | Out-Null
$sources = @{'cand_web.html'=(Join-Path $workspacePath 'artifacts\release\cand_web.html');'MMfreeWebUI.exe'=(Join-Path $workspacePath 'artifacts\release\MMfreeWebUI.exe');'MMfreeSetup.exe'=(Join-Path $workspacePath 'artifacts\release\MMfreeSetup.exe');'tip_x64.dll'=(Join-Path $workspacePath 'artifacts\release\tip_x64.dll')}
foreach ($name in $sources.Keys) { if (-not (Test-Path -LiteralPath $sources[$name])) { throw "Missing build: $name" }; Copy-Item -LiteralPath (Join-Path $installPath $name) -Destination $backupPath }
Copy-Item -LiteralPath (Join-Path $installPath 'tip_config.ini') -Destination $backupPath
# Stop only the candidate helper from this installation. User applications stay running.
$helpers = @(Get-Process -Name MMfreeWebUI -ErrorAction SilentlyContinue | Where-Object { $_.Path -eq (Join-Path $installPath 'MMfreeWebUI.exe') })
foreach ($helper in $helpers) { Stop-Process -Id $helper.Id -Force; $helper.WaitForExit(5000) | Out-Null }
foreach ($name in $sources.Keys) {
 $targetPath=Join-Path $installPath $name
 if (-not ([IO.Path]::GetFullPath($targetPath)).StartsWith($installPath + '\', [StringComparison]::OrdinalIgnoreCase)) { throw 'Target escaped installation directory.' }
 if ($name -eq 'tip_x64.dll') { Move-Item -LiteralPath $targetPath -Destination (Join-Path $installPath ('tip_x64.old_ui_' + $stamp + '.dll')) }
 try { Copy-Item -LiteralPath $sources[$name] -Destination $targetPath -Force }
 catch { if ($name -ne 'MMfreeWebUI.exe') { throw }; Move-Item -LiteralPath $targetPath -Destination (Join-Path $installPath ('MMfreeWebUI.old_ui_' + $stamp + '.exe')); Copy-Item -LiteralPath $sources[$name] -Destination $targetPath -Force }
 if ((Get-FileHash -LiteralPath $targetPath -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $sources[$name] -Algorithm SHA256).Hash) { throw "Hash mismatch: $name" }
 Write-Output "Verified: $name"
}
Start-Process -FilePath (Join-Path $installPath 'MMfreeWebUI.exe') -WorkingDirectory $installPath -WindowStyle Hidden
Write-Output "Backup: $backupPath"
