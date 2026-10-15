$ErrorActionPreference = 'Stop'
$dst = Join-Path $env:LOCALAPPDATA 'MMfreeIME'
$lex = Join-Path $dst 'tip_lex.dat'
$src = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'tip_lex.dat'
$ref = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'tip_lex_ref10k.tsv'

if (Test-Path $lex) {
    $bak = Join-Path $dst ('tip_lex.old_' + (Get-Date -Format 'MMdd_HHmmss') + '.dat')
    Move-Item $lex $bak -Force
    Write-Host "已将旧词库重命名归档为: $bak"
}

Copy-Item $src $lex -Force
Copy-Item $ref $dst -Force
Write-Host "新版词库热替换完成！"
Get-Item $lex | Select-Object Name, Length, LastWriteTime
