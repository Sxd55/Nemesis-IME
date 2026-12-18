$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$taskOut = Join-Path $taskRoot 'artifacts\taskbar-indicator-native-20261023'
$taskCases = @('native-input-indicator','native-paired-backspace','native-candidate-navigation','native-composition-editing','native-commit-transactions','native-focus-compat','native-smart-punctuation','native-automatic-learning-rollback','native-background-memory','native-windows-typing-integration','native-windows-desktop-integration')
Push-Location $taskRoot
try {
    foreach ($taskCase in $taskCases) {
        $taskLog = Join-Path $taskOut ($taskCase+'-asan.log')
        & $env:ComSpec /d /c ('build-windows-tsf-test.cmd '+$taskCase+' > "'+$taskLog+'" 2>&1')
        if ($LASTEXITCODE -ne 0) { Write-Output ('FAIL '+$taskCase); Get-Content -LiteralPath $taskLog -Tail 45; exit 1 }
        Write-Output ('PASS '+$taskCase)
        Get-Content -LiteralPath $taskLog -Tail 1
    }
} finally { Pop-Location }
