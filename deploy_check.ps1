param(
    [switch]$ShiftTest,
    [switch]$StartPolish,
    [switch]$PolishTest,
    [int]$WaitSeconds = 15
)
# deploy_check.ps1 - MMfree 拼音输入法「部署自检」（一条命令出结论）
#   覆盖：DLL 身份(路径/时间/MD5 vs 构建产物) -> 宿主是否已加载新版 -> 注册与输入法列表
#         -> 划词润色助手 app_ime 是否在跑 / 正确启动方式 / 日志判据
#         -> 纠错助手 csc_tray 是否在跑 / 学习闸门心跳
#         -> 可选真机按键验证：-ShiftTest（按 Shift 切中英）/ -PolishTest（按 Alt+Q 划词润色）
#
# 用法（在本文件所在目录执行）：
#   powershell -ExecutionPolicy Bypass -File deploy_check.ps1
#   powershell -ExecutionPolicy Bypass -File deploy_check.ps1 -ShiftTest
#   powershell -ExecutionPolicy Bypass -File deploy_check.ps1 -StartPolish
#   powershell -ExecutionPolicy Bypass -File deploy_check.ps1 -PolishTest
#
# 重要：tip_x64.dll 是「宿主进程加载时才生效」的——替换安装目录的 DLL 后，
#       已在运行的宿主（记事本/浏览器/资源管理器等）仍用旧映像，必须重启该宿主或注销重登。
$ErrorActionPreference = 'Continue'
$ProgressPreference = 'SilentlyContinue'

$dst       = Join-Path $env:LOCALAPPDATA 'MMfreeIME'
$proj      = Split-Path -Parent $MyInvocation.MyCommand.Path          # 本脚本所在目录（tsf_tip）
$clsid     = '{3C914C65-C118-4EF8-B2D6-1A1C62312406}'
$tipId     = '0804:{3C914C65-C118-4EF8-B2D6-1A1C62312406}{9F28DB9E-83AB-4B36-86C5-89CC5C01F58E}'
$log       = Join-Path $dst 'tip_debug.log'
$cscLog    = Join-Path $dst 'tip_csc.log'
$beat      = Join-Path $dst 'tip_csc_beat.txt'
$polExe    = Join-Path $dst 'polish\app_ime.exe'
$polLog    = Join-Path $dst 'polish\app_ime.log'
$cscExe    = Join-Path $dst 'csc\csc_tray.exe'
$cfg       = Join-Path $dst 'tip_config.ini'

$script:codes = @()
function OK($m)   { Write-Host ("  [OK]   " + $m) -ForegroundColor Green;   $script:codes += ('OK   ' + $m) }
function WARN($m) { Write-Host ("  [WARN] " + $m) -ForegroundColor Yellow;  $script:codes += ('WARN ' + $m) }
function BAD($m)  { Write-Host ("  [BAD]  " + $m) -ForegroundColor Red;     $script:codes += ('BAD  ' + $m) }
function INFO($m) { Write-Host ("         " + $m) -ForegroundColor Gray }
function Head($m) { Write-Host ""; Write-Host ("=== " + $m + " ===") -ForegroundColor Cyan }

Add-Type -Namespace MMfree -Name Win -MemberDefinition @'
[DllImport("user32.dll")] public static extern System.IntPtr GetForegroundWindow();
[DllImport("user32.dll")] public static extern int GetWindowThreadProcessId(System.IntPtr h, out int pid);
'@

function ForegroundPid {
    $h = [MMfree.Win]::GetForegroundWindow()
    $p = 0
    [void][MMfree.Win]::GetWindowThreadProcessId($h, [ref]$p)
    return $p
}
function LogSize([string]$path) {
    if (Test-Path $path) { return (Get-Item $path).Length } else { return 0 }
}
function LogDelta([string]$path, [long]$from) {
    if (-not (Test-Path $path)) { return '' }
    $fs = [System.IO.File]::Open($path, 'Open', 'Read', 'ReadWrite')
    [void]$fs.Seek($from, 'Begin')
    $sr = New-Object System.IO.StreamReader($fs, [System.Text.Encoding]::UTF8)
    $s = $sr.ReadToEnd(); $sr.Close(); $fs.Close()
    return $s
}
function ProcOfPid([int]$procId) {
    try { return Get-Process -Id $procId -ErrorAction Stop } catch { return $null }
}

Write-Host '=================================================='
Write-Host ' MMfree 输入法 部署自检'
Write-Host (" 时间 " + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss') + "   安装目录 " + $dst)
Write-Host '=================================================='

# ---------------- 1. 安装状态 ----------------
Head '1. 安装状态'
$files = @('tip_x64.dll', 'tip_lex.dat', 'tip_enable.exe', 'tip_config.ini')
foreach ($f in $files) {
    $p = Join-Path $dst $f
    if (Test-Path $p) {
        $it = Get-Item $p
        INFO ($f.PadRight(16) + " " + $it.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss') + "  " + [int]($it.Length / 1KB) + " KB")
    } else {
        INFO ($f.PadRight(16) + " 不存在")
    }
}
$reg1 = Test-Path ("HKLM:\SOFTWARE\Classes\CLSID\" + $clsid)
$reg2 = Test-Path ("HKLM:\SOFTWARE\Microsoft\CTF\TIP\" + $clsid)
if ($reg1 -and $reg2) { OK '注册表：CLSID + CTF TIP 都在（已注册）' }
else { BAD ("注册表缺失：CLSID=" + $reg1 + " CTF=" + $reg2 + " -> 需要管理员跑 setup.ps1 -Install（regsvr32）") }
$inList = $false
try {
    foreach ($l in Get-WinUserLanguageList) { if ($l.InputMethodTips.Contains($tipId)) { $inList = $true } }
} catch { }
if ($inList) { OK '用户输入法列表：含 MMfree 拼音（可 Win+空格 切到）' }
else { BAD '用户输入法列表：不含本输入法 -> Win+空格 里看不到它，跑 setup.ps1 -Install 的 Step 6' }

# ---------------- 2. DLL 身份：构建产物 vs 安装目录 ----------------
Head '2. tip_x64.dll 身份核对（构建产物 vs 安装目录）'
$buildDll = Join-Path $proj 'tip_x64.dll'
$instDll  = Join-Path $dst 'tip_x64.dll'
$buildMd5 = ''; $instMd5 = ''
if (Test-Path $buildDll) {
    $buildMd5 = (Get-FileHash $buildDll -Algorithm MD5).Hash
    INFO ('构建 tsf_tip\tip_x64.dll  MD5=' + $buildMd5 + '  ' + (Get-Item $buildDll).LastWriteTime.ToString('MM-dd HH:mm:ss'))
} else {
    WARN '构建目录没有 tip_x64.dll（脚本不在 tsf_tip 目录下？）'
}
if (Test-Path $instDll) {
    $instMd5 = (Get-FileHash $instDll -Algorithm MD5).Hash
    INFO ('安装 ' + $instDll + '  MD5=' + $instMd5 + '  ' + (Get-Item $instDll).LastWriteTime.ToString('MM-dd HH:mm:ss'))
} else {
    BAD '安装目录没有 tip_x64.dll -> 未安装'
}
if ($buildMd5 -and $instMd5) {
    if ($buildMd5 -eq $instMd5) { OK '安装目录 = 最新构建（同一映像）' }
    else { BAD '安装目录与最新构建不一致 -> 部署没做完，重跑部署（复制 DLL）或 setup.ps1 -Install' }
}
$olds = @(Get-ChildItem $dst -Filter 'tip_x64.old*.dll' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime)
INFO ('历史备份 ' + $olds.Count + ' 个；最近一个 ' + $(if ($olds.Count -gt 0) { $olds[-1].Name + ' ' + $olds[-1].LastWriteTime.ToString('MM-dd HH:mm:ss') } else { '（无）' }))

# ---------------- 3. 宿主是否已加载新版（关键：DLL 只在宿主启动时载入） ----------------
Head '3. 宿主加载情况（新 DLL 必须重启宿主/注销才生效）'
$instTime = (Get-Item $instDll).LastWriteTime
$hosts = @()
$tl = tasklist /m tip_x64.dll 2>$null
foreach ($ln in $tl) {
    if ($ln -match '^\s*(\S+)\s+(\d+)\s+') {
        $hosts += [pscustomobject]@{ Name = $Matches[1]; Pid = [int]$Matches[2] }
    }
}
if ($hosts.Count -eq 0) {
    BAD '当前没有任何进程加载 tip_x64.dll -> 说明此刻我们的输入法没被任何宿主激活'
    INFO '处理：在输入框里 Win+空格 切到「MMfree 拼音」，或直接跑 setup.ps1 -Install 后的 Step 7 复测'
} else {
    $stale = 0
    foreach ($h in $hosts) {
        $p = ProcOfPid $h.Pid
        $st = '-'; $path = '-'
        if ($p) {
            try { $st = $p.StartTime.ToString('MM-dd HH:mm:ss') } catch { $st = '(无权限)' }
            try { $path = $p.Path } catch { $path = '(无权限)' }
        }
        $flag = ''
        if ($p -and $st -ne '(无权限)') {
            if ($p.StartTime -gt $instTime) { $flag = '已加载最新版' } else { $flag = '比新 DLL 老 -> 仍用旧映像，需重启本宿主'; $stale++ }
        }
        INFO ($h.Name.PadRight(22) + ' pid=' + ([string]$h.Pid).PadRight(7) + ' 启动=' + $st + '  ' + $flag)
    }
    if ($stale -gt 0) {
        $msg = [string]$stale + ' 个宿主仍在用旧映像：新 DLL 只在这些宿主重启后生效（或注销重登）'
        WARN $msg
    } else {
        OK '所有已加载宿主都是在新 DLL 之后启动的（映像为最新版）'
    }
}
$fgPid = ForegroundPid
$fgProc = ProcOfPid $fgPid
$fgLoaded = ($hosts | Where-Object { $_.Pid -eq $fgPid }).Count -gt 0
INFO ('当前前台窗口 pid=' + $fgPid + ' ' + $(if ($fgProc) { $fgProc.ProcessName } else { '?' }) + '  是否加载我们的输入法=' + $(if ($fgLoaded) { '是' } else { '否' }))
if (-not $fgLoaded) { INFO '提示：要在前台窗口里试按键，先把该窗口的输入法切成「MMfree 拼音」（Win+空格）' }

# ---------------- 4. 划词润色助手 app_ime（Alt+Q / 双击 Ctrl） ----------------
Head '4. 划词润色助手 app_ime（Alt+Q / 双击 Ctrl）'
if (Test-Path $polExe) {
    $polIt = Get-Item $polExe
    INFO ('程序 ' + $polExe + '  ' + $polIt.LastWriteTime.ToString('MM-dd HH:mm:ss') + '  ' + [int]($polIt.Length / 1MB) + ' MB')
} else {
    BAD ('未安装：' + $polExe + ' 不存在')
}
$polProc = @(Get-Process app_ime -ErrorAction SilentlyContinue)
if ($polProc.Count -gt 0) {
    OK ('助手在运行：pid=' + ($polProc | ForEach-Object { $_.Id }) -join ',')
    foreach ($pp in $polProc) {
        $rss = [int]($pp.WorkingSet64 / 1MB)
        try { $stt = $pp.StartTime.ToString('MM-dd HH:mm:ss') } catch { $stt = '?' }
        INFO ('  pid=' + $pp.Id + ' 启动=' + $stt + ' 内存=' + $rss + ' MB')
    }
    INFO '热键是注册在「助手进程」里的：它不在，Alt+Q / 双击 Ctrl 一定没反应。'
} else {
    BAD '助手没有在运行 —— 这就是 Alt+Q / 双击 Ctrl 无效的第一原因（热键住在助手进程里）'
}
$auto = ''
try { $auto = (Get-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'MMfreePolish' -ErrorAction Stop).MMfreePolish } catch { $auto = $null }
if ($auto) { OK ('开机自启已登记：MMfreePolish = ' + $auto) } else { WARN '开机自启未登记（默认不登记；跑 setup.ps1 -Install -PolishAutostart 可登记）' }
if (Test-Path $polLog) {
    $pl = Get-Item $polLog
    INFO ('日志 ' + $polLog + '  ' + $pl.LastWriteTime.ToString('MM-dd HH:mm:ss') + '  ' + [int]($pl.Length / 1KB) + ' KB')
    Get-Content $polLog -Tail 6 -Encoding UTF8 -ErrorAction SilentlyContinue | ForEach-Object { INFO ('  | ' + $_) }
} else {
    INFO ('日志 ' + $polLog + ' 不存在（双击启动时助手无控制台、不落盘日志；本脚本 -StartPolish 会带日志启动）')
}
INFO ('正确启动方式（任选其一）：')
INFO ('  a) 双击  ' + $polExe + '     （常驻，热键 Alt+Q / 双击 Ctrl；启动约 13 秒，内存约 1.9GB）')
INFO ('  b) 本脚本：powershell -ExecutionPolicy Bypass -File deploy_check.ps1 -StartPolish')
    if (Test-Path $polExe) {
        INFO '  --- 降级闸门（app_ime --gate-status）---'
        try { & $polExe --gate-status 2>&1 | ForEach-Object { INFO ('     | ' + $_) } } catch { WARN ('app_ime --gate-status 失败：' + $_.Exception.Message) }
    }

# ---------------- 5. 纠错助手 csc_tray（学习闸门 / 错串拦截） ----------------
Head '5. 纠错助手 csc_tray（学习闸门 + 错串拦截）'
if (Test-Path $cscExe) { INFO ('程序 ' + $cscExe) } else { WARN ('未安装：' + $cscExe + ' 不存在') }
$cscProc = @(Get-Process csc_tray -ErrorAction SilentlyContinue)
if ($cscProc.Count -gt 0) { OK ('助手在运行：pid=' + (($cscProc | ForEach-Object { $_.Id }) -join ',')) }
else { WARN '助手没有在运行（不影响打字；但"显式选择上屏 -> CSC 自检拦错串"这条路走的是 fail-open，错串可能进学习表）' }
if (Test-Path $beat) {
    $bt = (Get-Item $beat).LastWriteTime
    $age = [int]((Get-Date) - $bt).TotalSeconds
    if ($age -le 5) { OK ('学习闸门心跳新鲜：' + $age + ' 秒前（TIP 侧会等回执）') }
    else { WARN ('心跳 ' + $age + ' 秒未刷新（>5s 视为助手不在 -> TIP 侧零等待 fail-open）') }
} else {
    WARN '学习闸门心跳文件不存在（助手从未跑过）'
}
$auto2 = ''
try { $auto2 = (Get-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'MMfreeCSC' -ErrorAction Stop).MMfreeCSC } catch { $auto2 = $null }
if ($auto2) { OK ('开机自启已登记：MMfreeCSC = ' + $auto2) } else { WARN '开机自启未登记（MMfreeCSC 不在 HKCU Run）' }
$licState = Join-Path $dst 'license_state.txt'
if (Test-Path $licState) {
    $lsAge = [int]((Get-Date) - (Get-Item $licState).LastWriteTime).TotalSeconds
    $lsTxt = ((Get-Content $licState -Encoding UTF8 -ErrorAction SilentlyContinue | Select-Object -First 4) -join ' / ')
    INFO ('授权状态文件：' + $lsAge + ' 秒前刷新；' + $lsTxt)
} else { INFO '授权状态文件：缺（宿主重启 TIP 激活后生成）' }
if (Test-Path $cscExe) {
    INFO '  --- 降级闸门（csc_tray --gate-status）---'
    try { & $cscExe --gate-status 2>&1 | ForEach-Object { INFO ('     | ' + $_) } } catch { WARN ('csc_tray --gate-status 失败：' + $_.Exception.Message) }
}

# ---------------- 6. 运行期日志（哪份映像在写 / 设置开关） ----------------
Head '6. 运行期日志（tip_debug.log）'
if (Test-Path $log) {
    $li = Get-Item $log
    INFO ('大小 ' + [int]($li.Length / 1KB) + ' KB  最后写入 ' + $li.LastWriteTime.ToString('MM-dd HH:mm:ss'))
    $init = Get-Content $log -Encoding UTF8 -ErrorAction SilentlyContinue | Select-String -Pattern '\[init\] words=' | Select-Object -Last 1
    if ($init) { INFO ('最近一次激活：' + $init.Line.Trim()) }
    $modes = Get-Content $log -Encoding UTF8 -ErrorAction SilentlyContinue | Select-String -Pattern '\[mode\]' | Select-Object -Last 2
    if ($modes) { foreach ($m in $modes) { INFO ('  切换记录 | ' + $m.Line.Trim()) } }
    else { INFO '  切换记录：日志里还没有任何 [mode] 行（从未成功切过中英）' }
} else {
    WARN '日志不存在（宿主从未激活过本输入法）'
}
if (Test-Path $cfg) {
    $cfgText = (Get-Content $cfg -Encoding UTF8 -ErrorAction SilentlyContinue | Where-Object { $_ -match '^\s*assoc' }) -join '; '
    INFO ('设置 ' + $cfg + ' -> ' + $cfgText + '   (0=联想关(默认) 1=开；改完需重启宿主)')
} else {
    INFO ('设置文件 ' + $cfg + ' 还没生成（宿主下次激活时自动落地，默认 assoc=0 联想关闭）')
}

# ---------------- 7. 可选：真机按键验证 ----------------
if ($ShiftTest) {
    Head '7a. Shift 短按切中英（真机验证）'
    Write-Host ('  请在 ' + $WaitSeconds + ' 秒内：把光标点进一个能打字的输入框（记事本/聊天框），按一次 Shift（只按 Shift，别按其它键）') -ForegroundColor Yellow
    $sz0 = LogSize $log
    $deadline = (Get-Date).AddSeconds($WaitSeconds)
    $delta = ''
    while ((Get-Date) -lt $deadline) {
        Start-Sleep -Milliseconds 400
        $delta = LogDelta $log $sz0
        if ($delta -match '\[mode\]') { break }
    }
    if ($delta -match '\[mode\]') {
        $modes = ($delta -split "`n") | Where-Object { $_ -match '\[mode\]' }
        OK ('切中英已生效！日志证据：' + ($modes -join ' / ').Trim())
        INFO '行为判据：切到 EN 后打字母 = 直接上屏半角字母（不出候选）；再按一次 Shift 回到 CN。'
    } elseif ($delta -match '\[shift\]') {
        $sh = ($delta -split "`n") | Where-Object { $_ -match '\[shift\]' }
        WARN ('宿主把 Shift 事件送进来了，但没有判定成"短按"：')
        foreach ($s in $sh) { INFO ('  | ' + $s.Trim()) }
        INFO '若出现 hold=0 -> 该宿主只送了抬起、没送按下（要按宿主分类处理）；dirty -> 按下期间还按了别的键。'
    } else {
        BAD '整段时间内 TIP 没收到任何 Shift 事件（连 [shift] 行都没有）'
        INFO '两种可能：① 按 Shift 时焦点不在输入框 / 当前窗口的输入法不是「MMfree 拼音」；'
        INFO '          ② 该宿主（Chromium/Electron 类常见）不把"纯修饰键"送进 TSF 按键回调。'
        INFO '复测：先在记事本里点进正文，Win+空格 确认切到 MMfree 拼音，再按 Shift；仍无 [shift] 行就是 ②。'
    }
}

if ($StartPolish) {
    Head '7b. 带日志启动划词润色助手'
    if (-not (Test-Path $polExe)) {
        BAD ('未安装：' + $polExe)
    } elseif (@(Get-Process app_ime -ErrorAction SilentlyContinue).Count -gt 0) {
        WARN '助手已在运行，不重复启动（要重启请先按 PID 结束 app_ime 进程）'
    } else {
        New-Item -ItemType Directory -Force -Path (Split-Path $polLog -Parent) | Out-Null
        Start-Process -FilePath $polExe -RedirectStandardOutput $polLog -RedirectStandardError ($polLog + '.err') -WindowStyle Hidden
        OK ('已启动：' + $polExe)
        INFO ('stdout 落盘：' + $polLog + '（模型加载约 13 秒，出 [ime] 就绪 后再按热键）')
        $deadline = (Get-Date).AddSeconds(40)
        while ((Get-Date) -lt $deadline) {
            Start-Sleep -Seconds 2
            if ((Test-Path $polLog) -and ((Get-Content $polLog -Raw -Encoding UTF8) -match '就绪')) { break }
        }
        if (Test-Path $polLog) {
            Get-Content $polLog -Tail 8 -Encoding UTF8 -ErrorAction SilentlyContinue | ForEach-Object { INFO ('  | ' + $_) }
        }
    }
}

if ($PolishTest) {
    Head '7c. 划词润色热键（真机验证）'
    if (@(Get-Process app_ime -ErrorAction SilentlyContinue).Count -eq 0) {
        BAD '助手没在运行 -> 先 -StartPolish 或双击 app_ime.exe，再回来跑 -PolishTest'
    } else {
        Write-Host ('  请在 ' + $WaitSeconds + ' 秒内：选中一段文字，然后按 Alt+Q（或快速双击 Ctrl）') -ForegroundColor Yellow
        $sz0 = LogSize $polLog
        $deadline = (Get-Date).AddSeconds($WaitSeconds)
        $delta = ''
        while ((Get-Date) -lt $deadline) {
            Start-Sleep -Milliseconds 400
            $delta = LogDelta $polLog $sz0
            if ($delta -match '热键|推理|未抓到') { break }
        }
        if ($delta -match '热键→入队') {
            OK '热键已触发（日志：热键→入队 ...）'
            INFO (($delta -split "`n" | Where-Object { $_ -match '热键|推理|未抓到' }) -join ' / ')
        } elseif ($delta -match '未抓到选中文本') {
            WARN '热键触发了，但没抓到选中文本（先用鼠标选中文字再按热键）'
        } elseif ($delta.Trim().Length -eq 0) {
            BAD '热键没触发（助手日志无新增）-> 检查：是否被别的程序占用 Alt+Q；或换双击 Ctrl 再试'
        } else {
            INFO ('新增日志：' + ($delta -split "`n" | Select-Object -First 3) -join ' / ')
        }
    }
}

# ---------------- 结论汇总 ----------------
Head '结论（逐项）'
if ($script:codes.Count -eq 0) { INFO '（无）' }
foreach ($c in $script:codes) { Write-Host ('  ' + $c) }
Write-Host ''
Write-Host '提示：本轮新 DLL 已部署但"需重启宿主/注销才生效"——已在运行的宿主仍用旧映像。' -ForegroundColor Yellow
Write-Host '      复验最短步骤：① 关掉并重开记事本（或注销重登）② 在记事本里 Win+空格 切到 MMfree 拼音' -ForegroundColor Yellow
Write-Host '                    ③ 跑本脚本 -ShiftTest 按一次 Shift 看是否出 [mode]' -ForegroundColor Yellow
