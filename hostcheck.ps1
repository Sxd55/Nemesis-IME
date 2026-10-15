param(
    [int]$Rounds = 10,
    [string]$LongWord = 'zhonghuarenmingongheguo'
)
# hostcheck.ps1 - P0 宿主实测（Windows 11 新版记事本 / MSIX）
# 关键点：必须先把输入法切到本 TIP（Win+Space），并用 tip_debug.log 的新增行确认"确实切到了我们"，
#         否则按键会落在微软拼音上（测试无效）。任一步失败即中止，绝不盲敲。
$ErrorActionPreference = 'Continue'
$tip = Split-Path -Parent $MyInvocation.MyCommand.Path
$log = Join-Path $tip 'tip_debug.log'

Add-Type @"
using System;
using System.Runtime.InteropServices;
public class Kb {
    [DllImport("user32.dll")] public static extern void keybd_event(byte bVk, byte bScan, uint dwFlags, UIntPtr dwExtraInfo);
    public static void WinSpace() {
        keybd_event(0x5B, 0, 0, UIntPtr.Zero);
        keybd_event(0x20, 0, 0, UIntPtr.Zero);
        keybd_event(0x20, 0, 2, UIntPtr.Zero);
        keybd_event(0x5B, 0, 2, UIntPtr.Zero);
    }
}
"@

function LogCount { if (Test-Path $log) { return @(Get-Content $log -Encoding UTF8).Count } else { return 0 } }

if (Test-Path $log) { Remove-Item $log -Force }
$env:TIP_DEBUG = '1'

$before = @(Get-Process | Select-Object -ExpandProperty Id)
Start-Process notepad.exe
Start-Sleep -Seconds 4
$cand = @(Get-Process -Name Notepad -ErrorAction SilentlyContinue | Where-Object { $before -notcontains $_.Id })
if ($cand.Count -eq 0) { Write-Output '[hostcheck] 未找到新建的 Notepad 进程，中止（不发送按键）'; exit 3 }
$np = $cand[0]
$ws = New-Object -ComObject WScript.Shell
$activated = $false
for ($k = 0; $k -lt 8 -and -not $activated; $k++) {
    $activated = $ws.AppActivate($np.Id)
    if (-not $activated) { Start-Sleep -Milliseconds 500 }
}
if (-not $activated) { Write-Output '[hostcheck] AppActivate 失败，出于安全不发送按键'; exit 4 }
Write-Output ("[hostcheck] notepad pid=" + $np.Id + " 已激活")
Start-Sleep -Milliseconds 700

# 切输入法：Win+Space 循环，最多 8 次；以"日志新增 [key] 行"确认切到了本 TIP
$switched = $false
for ($k = 0; $k -lt 8 -and -not $switched; $k++) {
    [Kb]::WinSpace()
    Start-Sleep -Milliseconds 900
    $n0 = LogCount
    $ws.SendKeys('j'); Start-Sleep -Milliseconds 250
    $ws.SendKeys('{ESC}'); Start-Sleep -Milliseconds 250
    if ((LogCount) -gt $n0) { $switched = $true; Write-Output ("[hostcheck] 第 " + ($k + 1) + " 次切换后命中本 TIP（日志已增长）") }
}
if (-not $switched) {
    Write-Output '[hostcheck] 未能切换到本 TIP（日志无新增），中止；请检查输入法列表/启用状态'
    if (-not $np.HasExited) { Stop-Process -Id $np.Id -Force }
    exit 5
}

# 测试电池：jt/nh 各 10 轮 + nihao 上屏 20 次 + 长词
for ($i = 0; $i -lt $Rounds; $i++) {
    $ws.SendKeys('jt');   Start-Sleep -Milliseconds 250
    $ws.SendKeys('{ESC}'); Start-Sleep -Milliseconds 150
    $ws.SendKeys('nh');   Start-Sleep -Milliseconds 250
    $ws.SendKeys('{ESC}'); Start-Sleep -Milliseconds 150
}
for ($i = 0; $i -lt 20; $i++) {
    $ws.SendKeys('nihao'); Start-Sleep -Milliseconds 220
    $ws.SendKeys(' ');     Start-Sleep -Milliseconds 160
}
$ws.SendKeys($LongWord); Start-Sleep -Milliseconds 700
$ws.SendKeys('{ESC}')
Start-Sleep -Seconds 1

$np.Refresh()
$alive = -not $np.HasExited
Write-Output ("[hostcheck] notepad pid=" + $np.Id + " alive=" + $alive)
if ($alive) { Write-Output '[hostcheck] 30 轮输入后进程存活（未崩溃）' } else { Write-Output ("[hostcheck] CRASH! exit code=" + $np.ExitCode) }

$lines = @(Get-Content $log -Encoding UTF8)
Write-Output ('[hostcheck] 日志总行数 = ' + $lines.Count)
$lines | Select-String '\[init\]|\[ERROR\]' | Select-Object -First 6 | ForEach-Object { $_.Line }
$jt = @($lines | Select-String 'compose=jt ')[-1]
$nh = @($lines | Select-String 'compose=nh ')[-1]
$lg = @($lines | Select-String ('compose=' + $LongWord))[-1]
Write-Output ('[hostcheck] jt: ' + ($jt | ForEach-Object { $_.Line }))
Write-Output ('[hostcheck] nh: ' + ($nh | ForEach-Object { $_.Line }))
Write-Output ('[hostcheck] 长词: ' + ($lg | ForEach-Object { $_.Line }))
$okJt = $jt -and ($jt.Line -match '今天')
$okNh = $nh -and ($nh.Line -match '你好')
$okLg = $lg -and ($lg.Line -match '中华人民共和国')
Write-Output ('[hostcheck] 候选判定: jt->今天 ' + $okJt + ' / nh->你好 ' + $okNh + ' / 长词->中华人民共和国 ' + $okLg)

if (-not $np.HasExited) { Stop-Process -Id $np.Id -Force; Write-Output '[hostcheck] 已关闭本脚本启动的记事本进程' }
if ($alive -and $okJt -and $okNh -and $okLg) { exit 0 } else { exit 6 }
