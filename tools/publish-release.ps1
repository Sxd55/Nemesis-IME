# Nemesis 输入法一键编译、校验并发布 GitHub Release 脚本
# 用法：
#   1. 修改 build-version.h 里的版本号（例如 2026.12.19.1）
#   2. 执行：powershell -NoProfile -ExecutionPolicy Bypass -File tools/publish-release.ps1 -Notes "本次更新说明..."
# 发布后，所有已安装 Nemesis 的电脑都将自动检测到新版本，点击「立即更新」即可像微信/QQ 一样一键下载并覆盖升级。
param(
    [string]$Repo = 'Sxd55/Nemesis-IME',
    [string]$Notes = '',
    [string]$NotesFile = '',
    [switch]$SkipBuild
)

$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $verText = [IO.File]::ReadAllText((Join-Path $root 'build-version.h'))
    if ($verText -notmatch '#define\s+MNEMOSYNE_FILE_VERSION_STRING\s+"([0-9.]+)"') {
        throw '无法从 build-version.h 读取 MNEMOSYNE_FILE_VERSION_STRING。'
    }
    $version = $Matches[1]
    $tag = "v$version"

    if (-not $SkipBuild) {
        Write-Host "[1/3] 编译并封包 Mnemosyne-Setup.exe ($tag)..." -ForegroundColor Cyan
        & powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $root 'package-installer.ps1')
        if ($LASTEXITCODE -ne 0) { throw 'package-installer.ps1 执行失败。' }
        Copy-Item -LiteralPath (Join-Path $root 'artifacts\release\Mnemosyne-Setup.exe') -Destination (Join-Path $root 'dist\Mnemosyne-Setup.exe') -Force
        Copy-Item -LiteralPath (Join-Path $root 'artifacts\release\Mnemosyne-Setup.json') -Destination (Join-Path $root 'dist\Mnemosyne-Setup.json') -Force
    }

    $exePath = Join-Path $root 'artifacts\release\Mnemosyne-Setup.exe'
    $jsonPath = Join-Path $root 'artifacts\release\Mnemosyne-Setup.json'
    if (-not (Test-Path -LiteralPath $exePath) -or -not (Test-Path -LiteralPath $jsonPath)) {
        throw '未找到 artifacts/release/Mnemosyne-Setup.exe 或 Mnemosyne-Setup.json。'
    }

    Write-Host "[2/3] 校验 MMFREE03 安装包完整性与 SHA256..." -ForegroundColor Cyan
    $py = Get-Command python -ErrorAction SilentlyContinue
    $pyExe = if ($py) { $py.Source } else { 'C:\Users\24122\AppData\Local\Python\pythoncore-3.14-64\python.exe' }
    if (Test-Path -LiteralPath $pyExe) {
        & $pyExe (Join-Path $root 'tools\validate-release-installer.py')
        if ($LASTEXITCODE -ne 0) { throw 'validate-release-installer.py 校验未通过。' }
    }

    # 将更新说明同步写入 Mnemosyne-Setup.json，确保即使 api.github.com 触发限流也能展示完整中文更新日志
    $resolvedNotes = ''
    if ($NotesFile -and (Test-Path -LiteralPath $NotesFile)) {
        $resolvedNotes = [IO.File]::ReadAllText($NotesFile, [Text.Encoding]::UTF8).Trim()
    } elseif ($Notes) {
        $resolvedNotes = $Notes.Trim()
    }
    if ($resolvedNotes) {
        $mfObj = [IO.File]::ReadAllText($jsonPath, [Text.Encoding]::UTF8) | ConvertFrom-Json
        $mfObj | Add-Member -NotePropertyName 'notes' -NotePropertyValue $resolvedNotes -Force
        $mfText = ($mfObj | ConvertTo-Json -Depth 6) + "`n"
        [IO.File]::WriteAllText($jsonPath, $mfText, [Text.UTF8Encoding]::new($false))
        if (Test-Path -LiteralPath (Join-Path $root 'dist')) {
            [IO.File]::WriteAllText((Join-Path $root 'dist\Mnemosyne-Setup.json'), $mfText, [Text.UTF8Encoding]::new($false))
        }
    }

    # 过渡期同时上传一份同名 Nemesis-Setup.exe / .json 桥接包，确保仍停留在 v2026.12.18.3 的旧客户端可无感一键升级至 Mnemosyne
    $bridgeExe = Join-Path $root 'artifacts\release\Nemesis-Setup.exe'
    $bridgeJson = Join-Path $root 'artifacts\release\Nemesis-Setup.json'
    Copy-Item -LiteralPath $exePath -Destination $bridgeExe -Force
    Copy-Item -LiteralPath $jsonPath -Destination $bridgeJson -Force

    Write-Host "[3/3] 发布 GitHub Release $tag 到 $Repo..." -ForegroundColor Cyan
    $ghArgs = @('release', 'create', $tag, $exePath, $jsonPath, $bridgeExe, $bridgeJson, '--repo', $Repo, '--title', "Mnemosyne 输入法 $tag")
    if ($NotesFile -and (Test-Path -LiteralPath $NotesFile)) {
        $ghArgs += @('--notes-file', $NotesFile)
    } elseif ($Notes) {
        $ghArgs += @('--notes', $Notes)
    } else {
        $ghArgs += @('--generate-notes')
    }
    & gh @ghArgs
    if ($LASTEXITCODE -ne 0) { throw 'gh release create 失败。' }
    Write-Host "发布成功！所有客户端现已可通过「立即更新」一键升级至 $tag。" -ForegroundColor Green
}
finally {
    Pop-Location
}
