param(
    [string]$Src = '',
    [switch]$NoCopy,
    [switch]$All
)
# deploy_dll.ps1 - 部署 TIP DLL 的**唯一推荐入口**：复制（改名换位留档）+ 校验 + **宿主装载态对照表**收尾。
#   默认：把脚本同目录的 tip_x64.dll（构建产物）装到 %LOCALAPPDATA%\MMfreeIME，
#         然后列出“谁还在用旧映像”，并直接点名要重启哪些宿主（deploy_check.ps1 第 3 节的逻辑）。
#   用法：powershell -ExecutionPolicy Bypass -File deploy_dll.ps1
#         powershell -ExecutionPolicy Bypass -File deploy_dll.ps1 -NoCopy     # 只看装载态
#         powershell -ExecutionPolicy Bypass -File deploy_dll.ps1 -All        # 连助手进程一起看
$ErrorActionPreference = 'Continue'
$dst = Join-Path $env:LOCALAPPDATA 'MMfreeIME'
$dll = Join-Path $dst 'tip_x64.dll'
if (-not $Src) { $Src = Join-Path (Split-Path -Parent $MyInvocation.MyCommand.Path) 'tip_x64.dll' }

function Head($m) { Write-Host ''; Write-Host ('=== ' + $m + ' ===') -ForegroundColor Cyan }
function OK($m) { Write-Host ('  [OK]   ' + $m) -ForegroundColor Green }
function WARN($m) { Write-Host ('  [WARN] ' + $m) -ForegroundColor Yellow }
function BAD($m) { Write-Host ('  [BAD]  ' + $m) -ForegroundColor Red }
function INFO($m) { Write-Host ('         ' + $m) -ForegroundColor Gray }

Head '1. 复制部署（改名换位，旧版留档）'
if ($NoCopy) {
    INFO '-NoCopy：跳过复制，只做装载态检查'
} elseif (-not (Test-Path $Src)) {
    BAD ('构建产物不存在：' + $Src + '（先跑 build.bat）')
    exit 1
} else {
    $newMd5 = (Get-FileHash $Src -Algorithm MD5).Hash
    $newIt = Get-Item $Src
    if (Test-Path $dll) {
        $oldMd5 = (Get-FileHash $dll -Algorithm MD5).Hash
        if ($oldMd5 -eq $newMd5) {
            INFO ('安装目录已是同一映像（MD5 相同），不重复复制：' + $newMd5)
        } else {
            $bak = Join-Path $dst ('tip_x64.old_' + (Get-Date -Format 'MMdd_HHmmss') + '.dll')
            try {
                Move-Item $dll $bak -Force -ErrorAction Stop
                Copy-Item $Src $dll -Force -ErrorAction Stop
                OK ('已替换：' + (Split-Path $bak -Leaf) + ' <- 旧 / 新 -> tip_x64.dll')
            } catch {
                BAD ('替换失败（宿主占用？）：' + $_.Exception.Message)
                exit 1
            }
        }
    } else {
        Copy-Item $Src $dll -Force
        OK '安装目录原本没有 DLL，已直接放入（这种情况要先注册：regsvr32 tip_x64.dll）'
    }
    $instMd5 = (Get-FileHash $dll -Algorithm MD5).Hash
    if ($instMd5 -eq $newMd5) { OK ('MD5 一致：' + $instMd5) } else { BAD ('MD5 不一致：安装=' + $instMd5 + ' 构建=' + $newMd5) }
    INFO ('DLL 时间戳：' + $newIt.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss') + '  大小 ' + [int]($newIt.Length / 1KB) + ' KB')
}

Head '2. 宿主装载态对照表（谁还在用旧映像）'
$instTime = if (Test-Path $dll) { (Get-Item $dll).LastWriteTime } else { $null }
$tl = tasklist /m tip_x64.dll 2>$null
$hosts = @()
foreach ($ln in $tl) {
    if ($ln -match '^\s*(\S+)\s+(\d+)\s+') { $hosts += [pscustomobject]@{ Name = $Matches[1]; Pid = [int]$Matches[2] } }
}
$staleNames = @()
if ($hosts.Count -eq 0) {
    WARN '当前没有进程加载 tip_x64.dll（此刻输入法未被任何宿主激活）'
    INFO '提示：在输入框里 Win+空格 切到「MMfree 拼音」后，本表才会列出宿主'
} else {
    foreach ($h in $hosts) {
        $p = Get-Process -Id $h.Pid -ErrorAction SilentlyContinue
        $st = '-'; $flag = ''
        if ($p) {
            try { $st = $p.StartTime.ToString('MM-dd HH:mm:ss') } catch { $st = '(无权限)' }
            if ($instTime -and $st -ne '(无权限)') {
                if ($p.StartTime -gt $instTime) { $flag = '已加载最新版' }
                else { $flag = '用的是旧映像'; $staleNames += ($h.Name + '(pid=' + $h.Pid + ')') }
            }
        }
        INFO ($h.Name.PadRight(22) + ' pid=' + ([string]$h.Pid).PadRight(7) + ' 启动=' + $st + '   ' + $flag)
    }
}
if ($staleNames.Count -gt 0) {
    Write-Host ''
    Write-Host ('  >>> 请重启这些宿主（或注销重登）后新 DLL 才生效：' + ($staleNames -join '、')) -ForegroundColor Yellow
    Write-Host '      怎么重启（本脚本**不会**替你动用户程序，下面命令自己复制着用）：' -ForegroundColor Yellow
    Write-Host '        · 记事本/浏览器：关掉窗口再打开即可' -ForegroundColor Yellow
    Write-Host '        · 按 PID 结束某一个：Stop-Process -Id <上面的 pid>（例：Stop-Process -Id 12060）' -ForegroundColor Yellow
    Write-Host '        · 结束全部记事本：Get-Process notepad -ErrorAction SilentlyContinue | Stop-Process' -ForegroundColor Yellow
    Write-Host '        · 结束全部 Edge  ：Get-Process msedge  -ErrorAction SilentlyContinue | Stop-Process' -ForegroundColor Yellow
    Write-Host '        · explorer.exe（桌面/任务栏）：任务管理器里重启"Windows 资源管理器"，或直接注销重登' -ForegroundColor Yellow
    Write-Host '      不重启也能用：这些宿主只是仍按旧逻辑跑（TIP 会在候选窗页脚提示"输入法已更新，请重启本程序"）' -ForegroundColor Yellow
} elseif ($hosts.Count -gt 0) {
    OK '所有已加载宿主都是在新 DLL 之后启动的（映像为最新版）'
}

if ($All) {
    Head '3. 助手进程（可选）'
    $a = @(Get-Process app_ime -ErrorAction SilentlyContinue)
    $c = @(Get-Process csc_tray -ErrorAction SilentlyContinue)
    if ($a.Count) { OK ('app_ime 在跑：' + (($a | ForEach-Object { 'pid=' + $_.Id }) -join ',')) } else { WARN 'app_ime 没在跑（Alt+Q 无效=热键住在它里面）' }
    if ($c.Count) { OK ('csc_tray 在跑：' + (($c | ForEach-Object { 'pid=' + $_.Id }) -join ',')) } else { WARN 'csc_tray 没在跑（学习闸门 fail-open）' }
}
Write-Host ''
Write-Host '下一步复验：powershell -ExecutionPolicy Bypass -File deploy_check.ps1（-ShiftTest 可选）' -ForegroundColor Cyan
