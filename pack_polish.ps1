param(
    [string]$Src = '',
    [string]$OutDir = '',
    [string]$Version = ''
)
# pack_polish.ps1 - 把润色组件目录打成「可选下载组件」包（2026-09-27）：
#   zip + <zip>.sha256 + polish_<version>.json（清单：版本/文件数/字节数/zip sha256/exe sha256）
#   产物默认放 D:\mmfree-dist\（D 盘不存在时退回 tsf_tip\components）；zip 根目录即 app_ime.exe / _internal（解包即可用）。
#   用法：powershell -ExecutionPolicy Bypass -File pack_polish.ps1
#         ... -Version v4-20260927.1 -Src ..\polish_dist -OutDir .\components
#   安装：setup.ps1 -InstallPolish（自动取 D:\mmfree-dist 或 components 下最新 polish_*.zip 并校验 SHA256）
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
if (-not $Src)     { $Src = Join-Path $here 'polish_dist' }
if (-not $OutDir) {
    # 2026-09-27 二轮：默认输出改 D:\mmfree-dist（给 C 盘让位）；D 盘不存在时退回 tsf_tip\components
    $OutDir = if (Test-Path 'D:\') { 'D:\mmfree-dist' } else { Join-Path $here 'components' }
}
if (-not $Version) { $Version = 'v4-' + (Get-Date -Format 'yyyyMMdd') }
$exe0 = Join-Path $Src 'app_ime.exe'
if (-not (Test-Path $exe0)) { Write-Host ('[BAD] 源目录里没有 app_ime.exe：' + $Src); exit 1 }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

Write-Host ('=== 打包润色组件 ' + $Version + ' ===')
Write-Host ('  源    ：' + $Src)
$m = Get-ChildItem -Recurse -File $Src | Measure-Object Length -Sum
Write-Host ('  清点  ：' + $m.Count + ' 文件 / ' + [int]([math]::Round($m.Sum / 1MB, 0)) + ' MB')
$exeHash = (Get-FileHash $exe0 -Algorithm SHA256).Hash.ToLower()
Write-Host ('  exe   ：SHA256=' + $exeHash)

$zip = Join-Path $OutDir ('polish_' + $Version + '.zip')
$tmpZip = Join-Path $OutDir ('polish_' + $Version + '.new.zip')
if (Test-Path $tmpZip) { Remove-Item $tmpZip -Force }
Write-Host '  打包中（bsdtar -> zip，压缩级别默认 deflate）...'
& tar -a -cf $tmpZip -C $Src .
if ($LASTEXITCODE -ne 0) { Write-Host '[BAD] tar 打包失败'; exit 1 }
if (Test-Path $zip) { Remove-Item $zip -Force }
Move-Item $tmpZip $zip -Force
$zipHash = (Get-FileHash $zip -Algorithm SHA256).Hash.ToLower()
$zipBytes = (Get-Item $zip).Length
Write-Host ('  zip   ：' + (Split-Path $zip -Leaf) + '  ' + [int]([math]::Round($zipBytes / 1MB, 0)) + ' MB')
Write-Host ('  zip   ：SHA256=' + $zipHash)

$man = [ordered]@{
    component   = 'polish'
    version     = $Version
    created_at  = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
    src         = $Src
    file_count  = $m.Count
    total_bytes = [long]$m.Sum
    zip         = (Split-Path $zip -Leaf)
    zip_bytes   = [long]$zipBytes
    zip_sha256  = $zipHash
    exe_sha256  = $exeHash
}
$manPath = Join-Path $OutDir ('polish_' + $Version + '.json')
[IO.File]::WriteAllText($manPath, ($man | ConvertTo-Json), (New-Object System.Text.UTF8Encoding($false)))
$shaPath = $zip + '.sha256'
[IO.File]::WriteAllText($shaPath, ($zipHash + ' *' + (Split-Path $zip -Leaf) + "`n"), (New-Object System.Text.UTF8Encoding($false)))
Write-Host ('  清单  ：' + $manPath)
Write-Host ('  校验  ：' + $shaPath)
Write-Host '  [OK] 打包完成。安装：setup.ps1 -InstallPolish'
exit 0
