# The user approved this native indicator. Windows category registration requires
# elevation on this machine. Only the dedicated two-category utility is invoked.
$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$taskOut = Join-Path $taskRoot 'artifacts\taskbar-indicator-native-20261023'
$taskProgram = Join-Path $taskOut 'inputmode-category.exe'
$taskReport = Join-Path $taskOut 'registration-elevated.json'
try {
    $taskLines = & $taskProgram --apply
    $taskExit = $LASTEXITCODE
    $taskText = $taskLines -join [Environment]::NewLine
    $taskRecord = $taskText | ConvertFrom-Json
    if ($taskExit -eq 0) {
        $taskFresh = (& $taskProgram --query) -join [Environment]::NewLine | ConvertFrom-Json
        $taskRecord.after = $taskFresh.after
        $taskRecord.systemTraySupport = $taskFresh.systemTraySupport
        $taskRecord.inputModeCompartment = $taskFresh.inputModeCompartment
        $taskRecord | Add-Member -NotePropertyName verifiedInFreshProcess -NotePropertyValue $true
        if (-not $taskFresh.systemTraySupport -or -not $taskFresh.inputModeCompartment) { $taskExit = 1 }
    }
    [IO.File]::WriteAllText($taskReport,($taskRecord | ConvertTo-Json -Depth 5),[Text.UTF8Encoding]::new($false))
    exit $taskExit
} catch {
    [IO.File]::WriteAllText((Join-Path $taskOut 'registration-elevation-error.txt'),$_.Exception.Message,[Text.UTF8Encoding]::new($false))
    exit 1
}
