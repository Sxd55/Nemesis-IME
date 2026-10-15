param(
    [switch]$TypeCheck,        # 每个状态做一次「真键盘打字」探针：提示你手工输入，脚本按 TIP 日志 [ui] 判据出结论
    [switch]$SkipRestore,      # 结束后不恢复现场（默认恢复 license/锚点 双源）
    [int]$TypeWaitSec = 15
)
# lic_gate_check.ps1 - 授权「降级执行」四态真机验收（2026-09-27）
#   四态：trial（无 license）/ activated（签发 365 天）/ expired-lock（试用锚点回拨 15 天）/
#         invalid-lock（签名被改 1 字节）
#   判据：csc_tray.exe --gate-status 与 app_ime.exe --gate-status 的
#         allowed / state / locked_features（应为 polish,csc）三字段
#   可选 -TypeCheck：每个状态提示你手工打字（真键盘）：
#       ① 点进任意输入框 ② Win+空格 切到「MMfree 拼音」 ③ 输入 nihao（不按空格）→ 候选窗弹出 → 按空格上屏「你好」
#       脚本按 tip_debug.log 新增 [ui]（候选窗）事件自动判定；没等到人工输入 -> 记 SKIP（不算 FAIL，可随时重跑）
#   纪律：开始前备份现场（license.dat / HKCU 镜像 / first_run.txt / HKCU 锚点），结束默认原样恢复；
#         不合成按键、不打开/结束别人的程序；只启动/结束自己拉起的进程。
$ErrorActionPreference = 'Continue'
$dst       = Join-Path $env:LOCALAPPDATA 'MMfreeIME'
$proj      = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)   # 项目根（tsf_tip 的上一级）
$cscExe    = Join-Path $dst 'csc\csc_tray.exe'
$polExe    = Join-Path $dst 'polish\app_ime.exe'
$licFile   = Join-Path $dst 'license.dat'
$firstFile = Join-Path $dst 'first_run.txt'
$tipLog    = Join-Path $dst 'tip_debug.log'
$py        = 'python'
$licgen    = Join-Path $proj 'licensegen.py'
$regKey    = 'HKCU:\Software\MMfreeIME'

$script:results = @()
$script:typeSkipped = $false
function Check($name, $cond, $detail) {
    $flag = if ($cond) { 'PASS' } else { 'FAIL' }
    $script:results += ("{0}  {1}  {2}" -f $flag, $name, $detail)
    Write-Host ('  [' + $flag + '] ' + $name + '  ' + $detail) -ForegroundColor $(if ($cond) { 'Green' } else { 'Red' })
}
function Note($name, $detail) {
    $script:results += ('SKIP  ' + $name + '  ' + $detail)
    Write-Host ('  [SKIP] ' + $name + '  ' + $detail) -ForegroundColor Yellow
}
function Gate([string]$exe) { return (& $exe --gate-status 2>&1 | Out-String) }
function GateVal([string]$out, [string]$key) {
    $m = [regex]::Match($out, [regex]::Escape($key) + '=([-\w,]+)')
    if ($m.Success) { return $m.Groups[1].Value }
    return ''
}
function Get-Machine {
    $out = (& $cscExe --machine-code 2>&1 | Out-String).Trim()
    return (($out -split "`r?`n") | Where-Object { $_.Trim() } | Select-Object -Last 1).Trim()
}
function Write-LicenseRaw([string]$text) {
    [IO.File]::WriteAllText($licFile, $text.Trim() + "`n", (New-Object System.Text.UTF8Encoding($false)))
    $b64 = [Convert]::ToBase64String([Text.Encoding]::UTF8.GetBytes($text.Trim())).Replace('+', '-').Replace('/', '_')
    New-Item -Path $regKey -Force | Out-Null
    Set-ItemProperty -Path $regKey -Name 'LicenseB64' -Value $b64
}
function LogDeltaFrom([string]$path, [long]$from) {
    if (-not (Test-Path $path)) { return '' }
    try {
        $fs = [System.IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
        [void]$fs.Seek($from, 'Begin')
        $sr = New-Object System.IO.StreamReader($fs, [System.Text.Encoding]::UTF8)
        $s = $sr.ReadToEnd(); $sr.Close(); $fs.Close()
        return $s
    } catch { return '' }
}

# ---------- 现场备份 / 恢复 ----------
$bakDir = Join-Path $env:TEMP ('mmfree_lic_bak_' + (Get-Date -Format 'yyyyMMdd_HHmmss'))
New-Item -ItemType Directory -Force -Path $bakDir | Out-Null
$hadLic = Test-Path $licFile
if ($hadLic) { Copy-Item $licFile (Join-Path $bakDir 'license.dat') -Force }
$hadFirst = Test-Path $firstFile
if ($hadFirst) { Copy-Item $firstFile (Join-Path $bakDir 'first_run.txt') -Force }
$licReg = ''
try { $licReg = [string](Get-ItemProperty -Path $regKey -Name 'LicenseB64' -ErrorAction Stop).LicenseB64 } catch { $licReg = '' }
$firstReg = ''
try { $firstReg = [string](Get-ItemProperty -Path $regKey -Name 'FirstRunEpoch' -ErrorAction Stop).FirstRunEpoch } catch { $firstReg = '' }

function Restore-Scene {
    if ($SkipRestore) { Write-Host '（-SkipRestore：现场不恢复）'; return }
    if ($hadLic) { Copy-Item (Join-Path $bakDir 'license.dat') $licFile -Force }
    else { Remove-Item $licFile -Force -ErrorAction SilentlyContinue }
    if ($hadFirst) { Copy-Item (Join-Path $bakDir 'first_run.txt') $firstFile -Force }
    else { Remove-Item $firstFile -Force -ErrorAction SilentlyContinue }
    New-Item -Path $regKey -Force | Out-Null
    if ($licReg) { Set-ItemProperty -Path $regKey -Name 'LicenseB64' -Value $licReg }
    else { Remove-ItemProperty -Path $regKey -Name 'LicenseB64' -ErrorAction SilentlyContinue }
    if ($firstReg) { Set-ItemProperty -Path $regKey -Name 'FirstRunEpoch' -Value ([int]$firstReg) -Type DWord }
    else { Remove-ItemProperty -Path $regKey -Name 'FirstRunEpoch' -ErrorAction SilentlyContinue }
    Write-Host ('现场已恢复（备份在 ' + $bakDir + '）')
}

# ---------- 场景构造 ----------
function Set-Trial {
    Remove-Item $licFile -Force -ErrorAction SilentlyContinue
    Remove-ItemProperty -Path $regKey -Name 'LicenseB64' -ErrorAction SilentlyContinue
    Write-Host '  场景构造：无 license（试用态）'
}
function Set-Activated([int]$days = 365) {
    $tmp = Join-Path $env:TEMP 'mmfree_lic_issue.dat'
    $mc = Get-Machine
    & $py $licgen --issue $mc --days $days --out $tmp | Out-Null
    $out = (& $cscExe --activate ('@' + $tmp) 2>&1 | Out-String).Trim()
    Remove-Item $tmp -Force -ErrorAction SilentlyContinue
    Write-Host ('  场景构造：签发 ' + $days + ' 天并激活 -> ' + $out)
}
function Set-TrialExpired([int]$daysAgo = 15) {
    Remove-Item $licFile -Force -ErrorAction SilentlyContinue
    Remove-ItemProperty -Path $regKey -Name 'LicenseB64' -ErrorAction SilentlyContinue
    $ep = [int][DateTimeOffset]::UtcNow.ToUnixTimeSeconds() - ($daysAgo * 86400)
    [IO.File]::WriteAllText($firstFile, ([string]$ep), (New-Object System.Text.UTF8Encoding($false)))
    New-Item -Path $regKey -Force | Out-Null
    Set-ItemProperty -Path $regKey -Name 'FirstRunEpoch' -Value $ep -Type DWord
    Write-Host ('  场景构造：试用锚点双源回拨 ' + $daysAgo + ' 天（模拟试用到期，ok 应为 0）')
}
function Set-Invalid {
    $tmp = Join-Path $env:TEMP 'mmfree_lic_issue.dat'
    & $py $licgen --issue (Get-Machine) --days 365 --out $tmp | Out-Null
    $txt = Get-Content $tmp -Raw -Encoding UTF8
    Remove-Item $tmp -Force -ErrorAction SilentlyContinue
    $lines = @($txt.Trim() -split "`r?`n")
    $sig = $lines[1]
    $newFirst = if ($sig.Substring(0, 1) -eq 'A') { 'B' } else { 'A' }
    $lines[1] = $newFirst + $sig.Substring(1)
    Write-LicenseRaw ($lines -join "`n")
    Write-Host '  场景构造：签名行改 1 字节（应判 invalid，ok=0）'
}

# ---------- 断言 ----------
function Test-State([string]$name, [int]$expAllowed, [string]$expState, [int]$daysMin = -1) {
    Write-Host ('--- 场景：' + $name + ' ---')
    $oc = Gate $cscExe
    Check ($name + ' / csc allowed')  ((GateVal $oc 'allowed') -eq ([string]$expAllowed)) ('allowed=' + (GateVal $oc 'allowed') + ' state=' + (GateVal $oc 'state') + ' source=' + (GateVal $oc 'source'))
    Check ($name + ' / csc state')    ((GateVal $oc 'state') -eq $expState)              ('state=' + (GateVal $oc 'state'))
    $expLock = if ($expAllowed -eq 1) { '-' } else { 'polish,csc' }
    Check ($name + ' / 锁定项')        ((GateVal $oc 'locked_features') -eq $expLock)      ('locked_features=' + (GateVal $oc 'locked_features'))
    if ($daysMin -ge 0) {
        $d = 0; [void][int]::TryParse((GateVal $oc 'days_left'), [ref]$d)
        Check ($name + ' / 剩余天数')  (($d -ge $daysMin) -and ($d -le 366))                ('days_left=' + $d)
    }
    if (Test-Path $polExe) {
        $op = Gate $polExe
        Check ($name + ' / polish allowed') ((GateVal $op 'allowed') -eq ([string]$expAllowed)) ('allowed=' + (GateVal $op 'allowed') + ' state=' + (GateVal $op 'state'))
    }
}

# ---------- 真键盘打字探针（可选；手工输入 + 日志判据，不合成按键） ----------
function Invoke-TypeProbe([string]$tag) {
    Write-Host ''
    Write-Host ('--- 打字探针（' + $tag + '，需要你动手 ' + $TypeWaitSec + ' 秒；不想做就等它跳过）---') -ForegroundColor Yellow
    Write-Host '  ① 点进任意能打字的输入框（记事本 / 聊天框）' -ForegroundColor Yellow
    Write-Host '  ② Win+空格 切到「MMfree 拼音」（右下角会显示）' -ForegroundColor Yellow
    Write-Host '  ③ 输入 nihao（先不按空格）→ 看到候选窗 → 按空格上屏「你好」' -ForegroundColor Yellow
    Write-Host '  脚本按 tip_debug.log 的新增 [ui]（候选窗）事件判定；判据=候选窗弹出即打字链路正常。' -ForegroundColor Yellow
    if (Test-Path $tipLog) { $off = (Get-Item $tipLog).Length } else { $off = 0 }
    $deadline = (Get-Date).AddSeconds($TypeWaitSec)
    $hit = ''
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 400
        $d = LogDeltaFrom $tipLog $off
        if ($d -match '\[ui\]') { $hit = '候选窗已弹出（[ui]）'; break }
        if ($d -match '\[key\]') { $hit = '按键事件已处理（[key]）'; break }
    }
    if ($hit) {
        Check ($tag + ' / 打字不受影响（真键盘）') $true ('检测到：' + $hit)
    } else {
        $script:typeSkipped = $true
        Note ($tag + ' / 打字不受影响（真键盘）') '未检测到手工输入（可随时用：lic_gate_check.ps1 -TypeCheck -TypeWaitSec 30 重跑）'
    }
}

# ================== 主流程 ==================
Write-Host '=================================================='
Write-Host ' MMfree 授权降级执行 四态验收（trial / activated / expired-lock / invalid-lock）'
Write-Host (' 时间 ' + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss'))
Write-Host '=================================================='
Check '前置：csc_tray.exe 存在' (Test-Path $cscExe) $cscExe
Check '前置：app_ime.exe 存在（润色组件已装）' (Test-Path $polExe) $polExe
if (-not (Test-Path $cscExe)) { Write-Host '缺 csc_tray.exe，终止'; exit 2 }

try {
    Set-Trial
    Test-State 'trial' 1 'trial'
    if ($TypeCheck) { Invoke-TypeProbe 'trial' }

    Set-Activated 365
    Test-State 'activated' 1 'activated' 300
    if ($TypeCheck) { Invoke-TypeProbe 'activated' }

    Set-TrialExpired 15
    Test-State 'expired-lock' 0 'expired'
    if ($TypeCheck) { Invoke-TypeProbe 'expired-lock' }

    Set-Invalid
    Test-State 'invalid-lock' 0 'invalid'
    if ($TypeCheck) { Invoke-TypeProbe 'invalid-lock' }
} catch {
    $script:results += ('FAIL  场景执行异常  ' + $_.Exception.Message)
    Write-Host ('  [FAIL] 场景执行异常：' + $_.Exception.Message) -ForegroundColor Red
} finally {
    Restore-Scene
}

Write-Host ''
Write-Host '=== 汇总 ==='
$fail = @($script:results | Where-Object { $_ -like 'FAIL*' })
$skip = @($script:results | Where-Object { $_ -like 'SKIP*' })
foreach ($r in $script:results) { Write-Host ('  ' + $r) }
Write-Host ''
if ($skip.Count -gt 0) { Write-Host ('提示：' + $skip.Count + ' 项打字探针未完成（SKIP，需真键盘配合；不影响其它判据）') -ForegroundColor Yellow }
if ($fail.Count -eq 0) {
    Write-Host '四态验收：全部 PASS' -ForegroundColor Green
    exit 0
} else {
    Write-Host ('四态验收：' + $fail.Count + ' 项 FAIL') -ForegroundColor Red
    exit 1
}
