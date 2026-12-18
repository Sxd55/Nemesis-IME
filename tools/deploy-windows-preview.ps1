param(
    [switch]$Apply,
    [string]$ExpectedVersion = '2026.10.21.4',
    [string]$ExpectedBuild = 'windows-conversion-preview-1',
    [string]$ValidationPath = 'artifacts\windows-engine-20261021\predeploy-installer-validation.json',
    [string]$OutputDirectory = 'artifacts\windows-experience-20261021'
)
# Scoped component update for the already registered TIP. No installer, registry,
# language list, configuration, personal tables, or unrelated application changes.
$ErrorActionPreference = 'Stop'
$taskRoot = [IO.Path]::GetFullPath((Join-Path $PSScriptRoot '..'))
$taskInstall = 'C:\Users\24122\AppData\Local\MMfreeIME'
$taskRelease = Join-Path $taskRoot 'artifacts\release'
$taskOut = [IO.Path]::GetFullPath((Join-Path $taskRoot $OutputDirectory))
if (-not $taskOut.StartsWith($taskRoot+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Deployment evidence must stay in this workspace.' }
$taskManifest = Get-Content -LiteralPath (Join-Path $taskRelease 'MMfreeIME-Setup.json') -Raw | ConvertFrom-Json
$taskValidation = Get-Content -LiteralPath (Join-Path $taskRoot $ValidationPath) -Raw | ConvertFrom-Json
if ($taskManifest.fileVersion -ne $ExpectedVersion -or $taskManifest.build -ne $ExpectedBuild) { throw 'Unexpected preview version.' }
if ($taskManifest.sha256 -ne $taskValidation.package_sha256) { throw 'Unverified release.' }
$taskNames = @('tip_x64.dll','MMfreeSetup.exe','MMfreeWebUI.exe','cand_web.html','tip_lex.dat','tip_lex_ref10k.tsv','tip_enable.exe','setup.ps1')
function Get-TaskHash([string]$taskPath) { (Get-FileHash -LiteralPath $taskPath -Algorithm SHA256).Hash.ToLowerInvariant() }
function Get-TaskOptions {
    $taskOptions = [ordered]@{}
    foreach ($taskLine in [IO.File]::ReadLines((Join-Path $taskInstall 'tip_config.ini'))) {
        if ($taskLine -match '^(style|font_size|smart_punct)=([0-9]+)$') { $taskOptions[$Matches[1]] = [int]$Matches[2] }
    }
    return $taskOptions
}
$taskPlan = foreach ($taskName in $taskNames) {
    $taskSource = Join-Path $taskRelease $taskName
    $taskTarget = Join-Path $taskInstall $taskName
    $taskExpected = @($taskValidation.files | Where-Object name -EQ $taskName)
    if ($taskExpected.Count -ne 1 -or (Get-TaskHash $taskSource) -ne $taskExpected[0].sha256) { throw "Unverified component: $taskName" }
    $taskOldHash = if (Test-Path -LiteralPath $taskTarget) { Get-TaskHash $taskTarget } else { $null }
    [ordered]@{name=$taskName;old=$taskOldHash;new=$taskExpected[0].sha256;changed=$taskOldHash -ne $taskExpected[0].sha256}
}
$taskOptionsBefore = Get-TaskOptions
$taskCfgHashBefore = Get-TaskHash (Join-Path $taskInstall 'tip_config.ini')
$taskRegistration = Get-ItemProperty -LiteralPath 'Registry::HKEY_CLASSES_ROOT\CLSID\{3C914C65-C118-4EF8-B2D6-1A1C62312406}\InprocServer32'
if ([IO.Path]::GetFullPath($taskRegistration.'(default)') -ne (Join-Path $taskInstall 'tip_x64.dll')) { throw 'Unexpected registration; component-only update is inappropriate.' }
if (-not $Apply) {
    [ordered]@{dryRun=$true;version=$taskManifest.fileVersion;files=$taskPlan;options=$taskOptionsBefore;registration=$taskRegistration.'(default)'} | ConvertTo-Json -Depth 6
    exit 0
}
$taskStamp = Get-Date -Format 'yyyyMMdd-HHmmss'
$taskRecordPath = Join-Path $taskOut 'deployment.json'
if (Test-Path -LiteralPath $taskRecordPath) { throw 'Deployment record already exists; use a new output directory to preserve previous evidence.' }
if (-not (Test-Path -LiteralPath $taskOut)) { New-Item -ItemType Directory -Path $taskOut | Out-Null }
$taskBackup = [IO.Path]::GetFullPath((Join-Path $taskOut ('installed-backup-'+$taskStamp)))
$taskLocked = [IO.Path]::GetFullPath((Join-Path $taskInstall ('component-backup-'+$taskStamp)))
if (-not $taskBackup.StartsWith($taskOut+'\',[StringComparison]::OrdinalIgnoreCase) -or -not $taskLocked.StartsWith($taskInstall+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Backup target outside scoped directories.' }
New-Item -ItemType Directory -Path $taskBackup | Out-Null
# Copy all eight existing program/reference components before any mutation.
foreach ($taskItem in $taskPlan) {
    if ($null -ne $taskItem.old) {
        Copy-Item -LiteralPath (Join-Path $taskInstall $taskItem.name) -Destination (Join-Path $taskBackup $taskItem.name)
        if ((Get-TaskHash (Join-Path $taskBackup $taskItem.name)) -ne $taskItem.old) { throw 'Backup verification failed.' }
    }
}
$taskRecord = [ordered]@{startedUtc=[DateTime]::UtcNow.ToString('o');fileVersion=$taskManifest.fileVersion;build=$taskManifest.build;package_sha256=$taskManifest.sha256;backup=$taskBackup;files=$taskPlan;optionsBefore=$taskOptionsBefore;configHashBefore=$taskCfgHashBefore;installerExecuted=$false;registrationChanged=$false;realLearningTablesDirectlyAccessed=$false;stoppedHelpers=@();completed=$false}
function Save-TaskRecord { [IO.File]::WriteAllText($taskRecordPath,($taskRecord | ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false))) }
Save-TaskRecord
try {
    foreach ($taskItem in $taskPlan | Where-Object changed) {
        $taskSource = Join-Path $taskRelease $taskItem.name
        $taskTarget = [IO.Path]::GetFullPath((Join-Path $taskInstall $taskItem.name))
        if (-not $taskTarget.StartsWith($taskInstall+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Component target outside install directory.' }
        try { Copy-Item -LiteralPath $taskSource -Destination $taskTarget -Force }
        catch {
            # Loaded images can remain alive at a renamed path. Never close the
            # clients that have loaded them; preserve the image for rollback.
            if (-not (Test-Path -LiteralPath $taskLocked)) { New-Item -ItemType Directory -Path $taskLocked | Out-Null }
            $taskPreserved = [IO.Path]::GetFullPath((Join-Path $taskLocked $taskItem.name))
            if (-not $taskPreserved.StartsWith($taskLocked+'\',[StringComparison]::OrdinalIgnoreCase)) { throw 'Invalid preservation path.' }
            Move-Item -LiteralPath $taskTarget -Destination $taskPreserved
            Copy-Item -LiteralPath $taskSource -Destination $taskTarget
        }
        if ((Get-TaskHash $taskTarget) -ne $taskItem.new) { throw "Installed component differs: $($taskItem.name)" }
    }
    # Only the candidate auxiliary process is restarted. Editors, browsers,
    # settings, ctfmon, and other user applications are never stopped.
    foreach ($taskProcess in @(Get-Process -Name MMfreeWebUI -ErrorAction SilentlyContinue)) {
        if ($taskProcess.Path -eq (Join-Path $taskInstall 'MMfreeWebUI.exe')) {
            $taskRecord.stoppedHelpers += $taskProcess.Id
            Stop-Process -Id $taskProcess.Id
            $taskProcess.WaitForExit(5000) | Out-Null
        }
    }
    $taskStarted = Start-Process -FilePath (Join-Path $taskInstall 'MMfreeWebUI.exe') -WorkingDirectory $taskInstall -WindowStyle Hidden -PassThru
    $taskRecord['newHelperPid'] = $taskStarted.Id
    $taskRecord['optionsAfter'] = Get-TaskOptions
    $taskRecord['configHashAfter'] = Get-TaskHash (Join-Path $taskInstall 'tip_config.ini')
    if ($taskRecord.configHashAfter -ne $taskCfgHashBefore) { throw 'Configuration changed unexpectedly.' }
    foreach ($taskItem in $taskPlan) { if ((Get-TaskHash (Join-Path $taskInstall $taskItem.name)) -ne $taskItem.new) { throw 'Post-deployment component mismatch.' } }
    $taskRecord.completed = $true
    $taskRecord['completedUtc'] = [DateTime]::UtcNow.ToString('o')
    Save-TaskRecord
    Write-Output ('PASS deployed '+$taskManifest.fileVersion+'; eight hashes match; configuration unchanged; backup: '+$taskBackup)
} catch {
    $taskRecord['error'] = $_.Exception.Message
    Save-TaskRecord
    throw
}
