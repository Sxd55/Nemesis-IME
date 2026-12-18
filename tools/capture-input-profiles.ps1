param([string]$OutputPath = (Join-Path $PSScriptRoot '..\artifacts\windows-experience-20261021\input-profiles.json'))
$ErrorActionPreference = 'Stop'
$taskLanguages = @(Get-WinUserLanguageList | ForEach-Object { [ordered]@{language=$_.LanguageTag;tips=@($_.InputMethodTips)} })
$taskOverride = Get-WinDefaultInputMethodOverride
$taskRecord = [ordered]@{capturedUtc=[DateTime]::UtcNow.ToString('o');languages=$taskLanguages;defaultOverride=[string]$taskOverride.InputMethodTip;readOnly=$true}
[IO.File]::WriteAllText([IO.Path]::GetFullPath($OutputPath),($taskRecord | ConvertTo-Json -Depth 6),(New-Object Text.UTF8Encoding($false)))
$taskRecord | ConvertTo-Json -Depth 6
