param(
    [string]$InstallPath = 'C:\Users\24122\AppData\Local\MMfreeIME',
    [string]$OutputPath = (Join-Path $PSScriptRoot '..\artifacts\experience-20261021\runtime-before.json')
)
# Read only: binaries, whitelisted appearance options and process module paths.
# Never opens learning tables, document text or raw-key logs.
$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$taskFiles = @('tip_x64.dll','MMfreeSetup.exe','MMfreeWebUI.exe','cand_web.html','tip_lex.dat')
$taskBinaries = foreach ($taskName in $taskFiles) {
    foreach ($taskLocation in @($InstallPath, (Join-Path $taskRoot 'artifacts\release'))) {
        $taskPath = Join-Path $taskLocation $taskName
        if (Test-Path -LiteralPath $taskPath) {
            $taskItem = Get-Item -LiteralPath $taskPath
            [ordered]@{path=$taskPath;bytes=$taskItem.Length;modified=$taskItem.LastWriteTimeUtc.ToString('o');
                fileVersion=$taskItem.VersionInfo.FileVersion;build=$taskItem.VersionInfo.PrivateBuild;
                sha256=(Get-FileHash -LiteralPath $taskPath -Algorithm SHA256).Hash.ToLowerInvariant()}
        }
    }
}
$taskConfig = [ordered]@{}
$taskConfigPath = Join-Path $InstallPath 'tip_config.ini'
if (Test-Path -LiteralPath $taskConfigPath) {
    foreach ($taskLine in [IO.File]::ReadLines($taskConfigPath)) {
        if ($taskLine -match '^(style|font_size|smart_punct)=([0-9]+)$') { $taskConfig[$Matches[1]]=[int]$Matches[2] }
    }
}
$taskProcesses = @(Get-Process -Name MMfreeWebUI,MMfreeSetup,notepad,msedge,chrome,WINWORD -ErrorAction SilentlyContinue | ForEach-Object {
    $taskProcess = $_
    $taskModules = @(); $taskModuleError=$null
    try { $taskModules=@($taskProcess.Modules | Where-Object {$_.ModuleName -match '^tip_x64.*\.dll$'} | ForEach-Object { $_.FileName }) }
    catch { $taskModuleError=$_.Exception.Message }
    [ordered]@{name=$taskProcess.ProcessName;pid=$taskProcess.Id;path=$taskProcess.Path;
        startUtc=$taskProcess.StartTime.ToUniversalTime().ToString('o');tipModules=$taskModules;moduleReadError=$taskModuleError}
})
$taskRecord=[ordered]@{capturedUtc=[DateTime]::UtcNow.ToString('o');binaryFiles=$taskBinaries;options=$taskConfig;
    processes=$taskProcesses;diskIdentityIsNotProofOfEveryLoadedModule=$true;learningDataRead=$false;deploymentPerformed=$false}
[IO.File]::WriteAllText([IO.Path]::GetFullPath($OutputPath),($taskRecord | ConvertTo-Json -Depth 8),(New-Object Text.UTF8Encoding($false)))
Write-Output ('Runtime record: '+[IO.Path]::GetFullPath($OutputPath))
