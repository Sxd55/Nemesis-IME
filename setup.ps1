param(
    [switch]$Install,
    [switch]$Uninstall,
    [switch]$Verify,
    [switch]$CscAutostart,        # 登记 MMfreeCSC（纠错助手开机自启；可单独跑，也可与 -Install 同用）
    [switch]$PolishAutostart,     # 登记 MMfreePolish（划词润色开机自启；同上）
    [switch]$AutostartOn,         # = -CscAutostart -PolishAutostart（两个一起登记）
    [switch]$AutostartOff,        # 两个一起注销（只删 HKCU Run 项，不动文件、不停进程）
    [switch]$FirstRun,            # ④ 首次安装引导：三步上手（添加输入法 / 启动助手 / Alt+Q 用法）+ 机器码与授权状态
    [switch]$WithPolish,          # 分档（2026-09-27）：-Install 时一并装润色组件；-Uninstall 时连组件一起卸
    [switch]$InstallPolish,       # 单独安装/更新润色组件（zip 或目录；整目录切换 + 失败回退上一版）
    [switch]$UninstallPolish,    # 单独卸载润色组件（停进程 + 注销自启 + 删组件目录；输入法本体/用户数据/回退档不动）
    [string]$PolishZip = '',      # 润色组件 zip 路径（默认取 D:\mmfree-dist 或 tsf_tip\components 下最新的 polish_*.zip）
    [string]$PolishSrc = '',      # 润色组件源目录（开发用，优先级高于 zip）
    [switch]$PurgeUserData,       # 卸载时也清除用户学习数据（tip_learn.tsv 等；默认保留）——需与 -ConfirmPurge 成对
    [switch]$ConfirmPurge,        # 与 -PurgeUserData 成对的二次确认（非交互场景；交互场景会先弹一次 yes 确认）
    [switch]$PostInstall          # 安装器（Inno）专用：只注册/启用/加输入法列表/启动助手，**不复制文件**
)
# setup.ps1 - MMfree 拼音输入法 一键安装 / 卸载 / 状态自检 / 开机自启开关
#   安装：复制文件到 %LOCALAPPDATA%\MMfreeIME -> 注册 CLSID/CTF -> 启用用户语言档案 -> 加入输入法列表
#   卸载：移出输入法列表 -> 停用档案 -> 注销 -> 删除主包文件 -> 残留检查（注册表/文件/输入法列表）
#         用户学习数据（tip_learn.tsv / tip_csc_block.tsv）**默认保留**；清除须 -PurgeUserData -ConfirmPurge
#   自启：-CscAutostart / -PolishAutostart / -AutostartOn / -AutostartOff（2026-09-26 由隐式改为明确开关）
#   安装目录与开发目录解耦：以后更新只需替换安装目录下的文件（DLL 路径不变，无需重装）
$ErrorActionPreference = 'Continue'

$src  = Split-Path -Parent $MyInvocation.MyCommand.Path
$progFiles = if ($env:ProgramW6432) { $env:ProgramW6432 } else { $env:ProgramFiles }
$dst  = Join-Path $progFiles 'NemesisIME'
$dataDir = Join-Path $env:LOCALAPPDATA 'MMfreeIME'
$clsid = '{3C914C65-C118-4EF8-B2D6-1A1C62312406}'
$prof  = '{9F28DB9E-83AB-4B36-86C5-89CC5C01F58E}'
$tipId = '0804:{3C914C65-C118-4EF8-B2D6-1A1C62312406}{9F28DB9E-83AB-4B36-86C5-89CC5C01F58E}'
$files = @('tip_x64.dll', 'tip_x86.dll', 'tip_lex.dat', 'tip_lex_ref10k.tsv', 'tip_enable.exe', 'MMfreeSetup.exe', 'MMfreeWebUI.exe', 'cand_web.html')

# --- 用户学习数据（2026-09-27 硬要求）：卸载默认保留；清除须 -PurgeUserData 且二次确认 ---
$userDataPatterns = @('tip_learn*', 'tip_csc_block*')

function Test-UserDataFile([string]$name) {
    foreach ($pat in $userDataPatterns) { if ($name -like $pat) { return $true } }
    return $false
}

function Resolve-PurgeUserData() {
    if (-not $PurgeUserData) { return $false }
    if ($ConfirmPurge) { return $true }
    $ans = ''
    try { $ans = [string](Read-Host '即将删除用户学习数据（tip_learn.tsv / tip_csc_block.tsv 等）。输入 yes 再确认一次') } catch { $ans = '' }
    if ($ans -eq 'yes') { return $true }
    Write-Host '    未确认：用户学习数据保留（非交互场景请用：-PurgeUserData -ConfirmPurge）'
    return $false
}

function Step($n, $m) { Write-Host ("  [" + $n + "] " + $m) }

function Test-IsAdmin() {
    try {
        $id = [Security.Principal.WindowsIdentity]::GetCurrent()
        $principal = New-Object Security.Principal.WindowsPrincipal($id)
        return $principal.IsInRole([Security.Principal.WindowsBuiltInRole]::Administrator)
    } catch { return $false }
}

function Invoke-RegSvr([string]$regsvrExe, [string]$dllPath, [switch]$Unregister) {
    $argStr = if ($Unregister) { '/u /s "' + $dllPath + '"' } else { '/s "' + $dllPath + '"' }
    if (Test-IsAdmin) {
        $p = Start-Process -FilePath $regsvrExe -ArgumentList $argStr -Wait -PassThru -WindowStyle Hidden
    } else {
        $p = Start-Process -FilePath $regsvrExe -ArgumentList $argStr -Verb RunAs -Wait -PassThru
    }
    return $p.ExitCode
}

function Grant-InstallDirAcl([string]$dir) {
    if (-not (Test-Path $dir)) { return $false }
    $icacls = Join-Path $env:SystemRoot 'System32\icacls.exe'
    & $icacls $dir /grant '*S-1-15-2-1:(OI)(CI)RX' /grant '*S-1-15-2-2:(OI)(CI)RX' /grant '*S-1-5-32-545:(OI)(CI)RX' /T /C /Q | Out-Null
    return ($LASTEXITCODE -eq 0)
}

function Test-WebView2Runtime() {
    $keys = @(
        'HKLM:\SOFTWARE\WOW6432Node\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}',
        'HKLM:\SOFTWARE\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}',
        'HKCU:\Software\Microsoft\EdgeUpdate\Clients\{F3017226-FE2A-4295-8BDF-00C3A9A7E4C5}'
    )
    foreach ($k in $keys) {
        try {
            $pv = (Get-ItemProperty -Path $k -Name 'pv' -ErrorAction Stop).pv
            if ($pv -and $pv -ne '0.0.0.0') { return $pv }
        } catch {}
    }
    return ''
}

function AddInputMethod() {
    $list = Get-WinUserLanguageList
    $zh = $list | Where-Object { $_.LanguageTag -like 'zh-Hans*' -or $_.LanguageTag -eq 'zh-CN' } | Select-Object -First 1
    if (-not $zh) {
        try {
            $zh = (New-WinUserLanguageList -Language 'zh-Hans-CN' | Select-Object -First 1)
            if ($zh) { $list.Add($zh) }
        } catch { return $false }
    }
    if (-not $zh) { return $false }
    if (-not $zh.InputMethodTips.Contains($tipId)) {
        $zh.InputMethodTips.Add($tipId)
        Set-WinUserLanguageList -LanguageList $list -Force | Out-Null
        return $true
    }
    return $false
}

function RemoveInputMethod() {
    $list = Get-WinUserLanguageList
    $changed = $false
    foreach ($l in $list) {
        if ($l.InputMethodTips.Contains($tipId)) {
            [void]$l.InputMethodTips.Remove($tipId)
            $changed = $true
        }
    }
    if ($changed) { Set-WinUserLanguageList -LanguageList $list -Force | Out-Null }
    return $changed
}

function ResidueReport() {
    Write-Host '  --- 残留与状态检查 ---'
    $r1 = Test-Path ("HKLM:\SOFTWARE\Classes\CLSID\" + $clsid)
    $r1x86 = Test-Path ("HKLM:\SOFTWARE\WOW6432Node\Classes\CLSID\" + $clsid)
    $r2 = Test-Path ("HKLM:\SOFTWARE\Microsoft\CTF\TIP\" + $clsid)
    $r3 = Test-Path ("HKCU:\SOFTWARE\Microsoft\CTF\TIP\" + $clsid)
    $rImm = Test-Path ("HKLM:\SOFTWARE\Microsoft\CTF\TIP\" + $clsid + "\Category\Category\{13A016DF-560B-46CD-947A-4C3AF1E0E35D}")
    $rTray = Test-Path ("HKLM:\SOFTWARE\Microsoft\CTF\TIP\" + $clsid + "\Category\Category\{25504FB4-7BAB-4BC1-9C69-CF81890F0EF5}")
    $wv2 = Test-WebView2Runtime
    Write-Host ("    注册表 CLSID 64位(HKLM) : " + $(if ($r1) { '存在' } else { '已清除' }))
    Write-Host ("    注册表 CLSID 32位(WOW64): " + $(if ($r1x86) { '存在' } else { '未注册/已清除' }))
    Write-Host ("    注册表 CTF TIP(HKLM)    : " + $(if ($r2) { '存在' } else { '已清除' }))
    Write-Host ("    注册表 CTF TIP(HKCU)    : " + $(if ($r3) { '存在' } else { '已清除' }))
    Write-Host ("    现代应用支持(IMMERSIVE) : " + $(if ($rImm) { '已启用' } else { '未注册' }))
    Write-Host ("    任务栏图标支持(SYSTRAY) : " + $(if ($rTray) { '已启用' } else { '未注册' }))
    Write-Host ("    WebView2 Runtime        : " + $(if ($wv2) { '已安装 (' + $wv2 + ')' } else { '未检测到（候选窗依赖 Microsoft Edge WebView2 Runtime）' }))
    $inList = $false
    foreach ($l in Get-WinUserLanguageList) { if ($l.InputMethodTips.Contains($tipId)) { $inList = $true } }
    Write-Host ("    用户输入法列表          : " + $(if ($inList) { '仍含本输入法' } else { '已移除' }))
    if (Test-Path $dst) {
        $left = @(Get-ChildItem $dst -File -ErrorAction SilentlyContinue | Select-Object -ExpandProperty Name)
        $leftData = @($left | Where-Object { Test-UserDataFile $_ })
        $leftOther = @($left | Where-Object { -not (Test-UserDataFile $_) })
        Write-Host ("    安装目录 " + $dst + " : " + $(if ($left.Count -eq 0) { '空' } else { '共 ' + $left.Count + ' 个文件' }))
        Write-Host ("      用户数据（保留）    : " + $(if ($leftData.Count -gt 0) { $leftData -join ', ' } else { '无' }))
        Write-Host ("      其它残留            : " + $(if ($leftOther.Count -gt 0) { $leftOther -join ', ' } else { '无' }))
    } else {
        Write-Host ("    安装目录 " + $dst + " : 已删除")
    }
    $learn = Join-Path $dst 'tip_learn.tsv'
    Write-Host ("    用户词学习文件          : " + $(if (Test-Path $learn) { '存在（卸载默认保留；清除须 -PurgeUserData -ConfirmPurge）' } else { '不存在' }))
    $cscExe = Join-Path $dst 'csc\csc_tray.exe'
    $auto = ''
    try { $auto = (Get-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'MMfreeCSC' -ErrorAction Stop).MMfreeCSC } catch { $auto = '' }
    Write-Host ("    纠错助手 csc_tray.exe   : " + $(if (Test-Path $cscExe) { '已安装' } else { '未安装' }))
    $polExe = Join-Path $dst 'polish\app_ime.exe'
    Write-Host ("    划词润色 app_ime.exe    : " + $(if (Test-Path $polExe) { '已安装' } else { '未安装' }))
    $pinfo = Get-PolishComponentInfo
    Write-Host ("    润色组件版本            : " + $(if ($pinfo.Installed) { $(if ($pinfo.Version) { $pinfo.Version } else { '（无 component.json）' }) } else { '未安装（可选下载件）' }))
    $stage = @(Get-ChildItem $dst -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -like 'polish.new_*' -or $_.Name -like 'polish.prev_*' })
    Write-Host ("    组件暂存/旧版目录       : " + $(if ($stage.Count -gt 0) { ($stage | ForEach-Object { $_.Name }) -join ', ' } else { '无' }))
    $licState = Join-Path $dst 'license_state.txt'
    Write-Host ("    授权状态文件            : " + $(if (Test-Path $licState) { '存在（TIP 每 5 分钟刷新；助手据此降级）' } else { '缺（宿主重启后由 TIP 生成）' }))
    $autoP = ''
    try { $autoP = (Get-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'MMfreePolish' -ErrorAction Stop).MMfreePolish } catch { $autoP = '' }
    Write-Host ("    润色开机自启 MMfreePolish: " + $(if ($autoP) { '已登记' } else { '未登记（要登记：setup.ps1 -PolishAutostart 或 -AutostartOn）' }))
    Write-Host ("    开机自启 MMfreeCSC      : " + $(if ($auto) { $auto } else { '未登记（要登记：setup.ps1 -CscAutostart 或 -AutostartOn）' }))
    Write-Host ("    CSC 学习黑名单          : " + $(if (Test-Path (Join-Path $dst 'tip_csc_block.tsv')) { '存在（错串，永不入学习表）' } else { '无' }))
}

# --- 开机自启（HKCU Run）两个明确开关 ---------------------------------------------------
# 设计（2026-09-26 拍板）：登记是**明确动作**，不藏在 -Install 里。
#   -CscAutostart    只登记 MMfreeCSC（走 csc_tray.exe --autostart-on，与托盘菜单同路径）
#   -PolishAutostart 只登记 MMfreePolish
#   -AutostartOn     两个都登记    -AutostartOff 两个都注销
# 这四个开关**只写/删 HKCU\...\Run**：不改文件、不启动进程、不碰注册表其它项。
function Set-CscAutostart([bool]$on) {
    $cscExe = Join-Path $dst 'csc\csc_tray.exe'
    if (-not (Test-Path $cscExe)) {
        Write-Host ("    跳过：未安装 " + $cscExe + "（先 -Install）")
        return $false
    }
    if ($on) { & $cscExe '--autostart-on' | Out-Null } else { & $cscExe '--autostart-off' | Out-Null }
    return ($LASTEXITCODE -eq 0)
}

function Set-PolishAutostart([bool]$on) {
    $polExe = Join-Path $dst 'polish\app_ime.exe'
    $runKey = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run'
    if ($on) {
        if (-not (Test-Path $polExe)) {
            Write-Host ("    跳过：未安装 " + $polExe + "（先 -Install）")
            return $false
        }
        try {
            Set-ItemProperty -Path $runKey -Name 'MMfreePolish' -Value ('"' + $polExe + '"') -ErrorAction Stop
            return $true
        } catch {
            Write-Host ('    登记失败：' + $_.Exception.Message)
            return $false
        }
    }
    Remove-ItemProperty -Path $runKey -Name 'MMfreePolish' -ErrorAction SilentlyContinue
    return $true
}

function AutostartReport() {
    $c = ''
    try { $c = (Get-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'MMfreeCSC' -ErrorAction Stop).MMfreeCSC } catch { $c = '' }
    $p = ''
    try { $p = (Get-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'MMfreePolish' -ErrorAction Stop).MMfreePolish } catch { $p = '' }
    Write-Host ("    MMfreeCSC    : " + $(if ($c) { $c } else { '未登记' }))
    Write-Host ("    MMfreePolish : " + $(if ($p) { $p } else { '未登记' }))
}

# --- 润色组件（可选下载件）：定位 / 校验 / 整目录切换 + 失败回退（2026-09-27） ---
$componentsDir = Join-Path $src 'components'

function Get-PolishComponentInfo([string]$root = $dst) {
    $dir = Join-Path $root 'polish'
    $exe = Join-Path $dir 'app_ime.exe'
    $json = Join-Path $dir 'component.json'
    $ver = ''
    if (Test-Path $json) {
        try { $ver = [string]((Get-Content $json -Raw -Encoding UTF8 | ConvertFrom-Json).version) } catch { $ver = '' }
    }
    return @{ Installed = (Test-Path $exe); Version = $ver; Path = $exe }
}

function Resolve-PolishSource() {
    if ($PolishSrc) {
        if (Test-Path (Join-Path $PolishSrc 'app_ime.exe')) { return @{ Kind = 'dir'; Path = $PolishSrc; ManifestPath = (Join-Path $PolishSrc 'component.json') } }
        throw ('-PolishSrc 目录里没有 app_ime.exe：' + $PolishSrc)
    }
    $zip = $PolishZip
    if (-not $zip -and (Test-Path $componentsDir)) {
        $cand = Get-ChildItem $componentsDir -Filter 'polish_*.zip' -File -ErrorAction SilentlyContinue |
                Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($cand) { $zip = $cand.FullName }
    }
    if ($zip) {
        if (-not (Test-Path $zip)) { throw ('zip 不存在：' + $zip) }
        return @{ Kind = 'zip'; Path = $zip; ManifestPath = [IO.Path]::ChangeExtension($zip, '.json') }
    }
    # 分发源目录 2：D:\mmfree-dist（2026-09-27 二轮：1GB 组件包默认放这里，给 C 盘让位）
    $distDir2 = 'D:\mmfree-dist'
    if (Test-Path $distDir2) {
        $cand2 = Get-ChildItem $distDir2 -Filter 'polish_*.zip' -File -ErrorAction SilentlyContinue |
                 Sort-Object LastWriteTime -Descending | Select-Object -First 1
        if ($cand2) { return @{ Kind = 'zip'; Path = $cand2.FullName; ManifestPath = [IO.Path]::ChangeExtension($cand2.FullName, '.json') } }
    }
    $dist = Join-Path $src 'polish_dist'
    if (Test-Path (Join-Path $dist 'app_ime.exe')) { return @{ Kind = 'dir'; Path = $dist; ManifestPath = '' } }
    throw ('找不到润色组件源：把组件 zip 放到 ' + $componentsDir + ' 或 D:\mmfree-dist，或用 -PolishZip / -PolishSrc 指定')
}

function Install-PolishComponent() {
    Write-Host '--- 润色组件（可选下载件）安装 / 更新 ---'
    $infoBefore = Get-PolishComponentInfo
    Write-Host ('  当前：' + $(if ($infoBefore.Installed) { '已安装 ' + $infoBefore.Version } else { '未安装' }))
    $sr = $null
    try { $sr = Resolve-PolishSource } catch { Write-Host ('  [BAD] ' + $_.Exception.Message); return $false }
    Write-Host ('  来源：' + $sr.Kind + ' -> ' + $sr.Path)
    $man = $null
    if ($sr.ManifestPath -and (Test-Path $sr.ManifestPath)) {
        try { $man = Get-Content $sr.ManifestPath -Raw -Encoding UTF8 | ConvertFrom-Json } catch { $man = $null }
    }
    if ($man -and $man.zip_sha256) {
        $h = (Get-FileHash $sr.Path -Algorithm SHA256).Hash.ToLower()
        if ($h -ne ([string]$man.zip_sha256).ToLower()) {
            Write-Host ('  [BAD] zip SHA256 不符：实际=' + $h + ' 清单=' + $man.zip_sha256)
            return $false
        }
        Write-Host ('  [OK] zip SHA256 校验通过：' + $h)
    } elseif ($sr.Kind -eq 'zip') {
        Write-Host '  [WARN] 没有清单或清单里没有 zip_sha256：跳过校验（仅建议开发时这样用）'
    }
    $runningOld = @(Get-Process app_ime -ErrorAction SilentlyContinue)
    if ($runningOld.Count -gt 0) {
        Write-Host ('  检测到 app_ime 正在运行（pid=' + (($runningOld | ForEach-Object { $_.Id }) -join ',') + '）：按 PID 结束后再整目录切换（装完请重新启动它）')
        foreach ($proc in $runningOld) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
        Start-Sleep -Milliseconds 700
        $still = @(Get-Process app_ime -ErrorAction SilentlyContinue)
        if ($still.Count -gt 0) {
            Write-Host ('  [BAD] app_ime 未能结束（pid=' + (($still | ForEach-Object { $_.Id }) -join ',') + '）：切换大概率失败，请手动结束后重试')
        }
    }
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    $stamp = Get-Date -Format 'MMdd_HHmmss'
    $staging = Join-Path $dst ('polish.new_' + $stamp)
    $prev = Join-Path $dst ('polish.prev_' + $stamp)
    $cur = Join-Path $dst 'polish'
    Write-Host ('  落暂存 -> ' + $staging)
    if ($sr.Kind -eq 'zip') {
        try {
            Add-Type -AssemblyName System.IO.Compression.FileSystem
            [IO.Compression.ZipFile]::ExtractToDirectory($sr.Path, $staging)
        } catch {
            Write-Host ('  [BAD] 解包失败：' + $_.Exception.Message)
            Remove-Item $staging -Recurse -Force -ErrorAction SilentlyContinue
            return $false
        }
    } else {
        New-Item -ItemType Directory -Force -Path $staging | Out-Null
        robocopy $sr.Path $staging /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
    }
    $stExe = Join-Path $staging 'app_ime.exe'
    if (-not (Test-Path $stExe)) {
        Write-Host '  [BAD] 暂存目录缺 app_ime.exe -> 放弃，现状未动'
        Remove-Item $staging -Recurse -Force -ErrorAction SilentlyContinue
        return $false
    }
    if ($man) {
        if ($man.exe_sha256) {
            $eh = (Get-FileHash $stExe -Algorithm SHA256).Hash.ToLower()
            if ($eh -ne ([string]$man.exe_sha256).ToLower()) {
                Write-Host '  [BAD] app_ime.exe SHA256 不符（暂存损坏）-> 放弃，现状未动'
                Remove-Item $staging -Recurse -Force -ErrorAction SilentlyContinue
                return $false
            }
        }
        if ($man.file_count -and $man.total_bytes) {
            $m = Get-ChildItem -Recurse -File $staging | Measure-Object Length -Sum
            Write-Host ('  暂存清点：' + $m.Count + ' 文件 / ' + [int]([math]::Round($m.Sum / 1MB, 0)) + ' MB（清单 ' + $man.file_count + ' / ' + [int]([math]::Round([double]$man.total_bytes / 1MB, 0)) + ' MB）')
        }
    }
    if (Test-Path $cur) {
        Write-Host ('  整目录切换：polish -> ' + (Split-Path $prev -Leaf))
        try { Move-Item $cur $prev -Force -ErrorAction Stop } catch {
            Write-Host ('  [BAD] 旧目录改名失败（被占用？）：' + $_.Exception.Message + ' -> 放弃，现状未动')
            Remove-Item $staging -Recurse -Force -ErrorAction SilentlyContinue
            return $false
        }
    }
    try {
        Move-Item $staging $cur -Force -ErrorAction Stop
    } catch {
        Write-Host ('  [BAD] 切换失败，回退上一版：' + $_.Exception.Message)
        if (Test-Path $prev) { Move-Item $prev $cur -Force -ErrorAction SilentlyContinue }
        Remove-Item $staging -Recurse -Force -ErrorAction SilentlyContinue
        return $false
    }
    try {
        $ver = ''
        if ($man -and $man.version) { $ver = [string]$man.version }
        $obj = [ordered]@{
            component      = 'polish'
            version        = $ver
            installed_at   = (Get-Date -Format 'yyyy-MM-dd HH:mm:ss')
            source         = [string]$sr.Path
            source_kind    = [string]$sr.Kind
            file_count     = $(if ($man) { $man.file_count } else { '' })
            total_bytes    = $(if ($man) { $man.total_bytes } else { '' })
            zip_sha256     = $(if ($man) { $man.zip_sha256 } else { '' })
        }
        $txt = ($obj | ConvertTo-Json)
        [IO.File]::WriteAllText((Join-Path $cur 'component.json'), $txt, (New-Object System.Text.UTF8Encoding($false)))
    } catch { Write-Host ('  （component.json 写入失败：' + $_.Exception.Message + '）') }
    Write-Host ('  [OK] 已安装：' + (Join-Path $cur 'app_ime.exe'))
    # 回退档策略（2026-09-27 二轮拍板）：只保留最近 2 份；更早的**不自动删**、打印待批
    $prevs = @(Get-ChildItem $dst -Directory -Filter 'polish.prev_*' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending)
    if ($prevs.Count -gt 2) {
        $prevs | Select-Object -Skip 2 | ForEach-Object {
            Write-Host ('  更早的回退档（保留待批，不自动删）：' + $_.Name)
        }
    }
    Get-ChildItem $dst -Directory -Filter 'polish.new_*' -ErrorAction SilentlyContinue |
        ForEach-Object { Write-Host ('  清理残留暂存：' + $_.Name); Remove-Item $_.FullName -Recurse -Force -ErrorAction SilentlyContinue }
    return $true
}

function Uninstall-PolishComponent() {
    Write-Host '--- 润色组件 卸载（仅组件；输入法本体与用户数据保留） ---'
    $info = Get-PolishComponentInfo
    Write-Host ('  当前：' + $(if ($info.Installed) { '已安装 ' + $info.Version } else { '未安装' }))
    $cur = Join-Path $dst 'polish'

    Get-ChildItem $dst -Directory -Filter 'polish.removed_*' -ErrorAction SilentlyContinue | ForEach-Object {
        Remove-Item $_.FullName -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path $_.FullName) { Write-Host ('  [WARN] 旧残留未能删净（占用）：' + $_.Name) }
        else { Write-Host ('  已清理旧残留：' + $_.Name) }
    }

    $running = @(Get-Process app_ime -ErrorAction SilentlyContinue)
    if ($running.Count -gt 0) {
        Write-Host ('  检测到 app_ime 正在运行（pid=' + (($running | ForEach-Object { $_.Id }) -join ',') + '）：按 PID 结束')
        foreach ($proc in $running) { Stop-Process -Id $proc.Id -Force -ErrorAction SilentlyContinue }
        for ($k = 0; $k -lt 16; $k++) {
            Start-Sleep -Milliseconds 500
            if (-not (Get-Process app_ime -ErrorAction SilentlyContinue)) { break }
        }
    } else {
        Write-Host '  app_ime 未在运行'
    }

    [void](Set-PolishAutostart $false)
    Write-Host '  已注销开机自启 MMfreePolish'

    if (-not (Test-Path (Join-Path $cur 'app_ime.exe'))) {
        if (Test-Path $cur) {
            Write-Host '  [INFO] 组件已不可用（无 app_ime.exe），尝试清理残留目录'
            Remove-Item $cur -Recurse -Force -ErrorAction SilentlyContinue
            if (Test-Path $cur) {
                $stuck = @(Get-ChildItem $cur -Recurse -Force -File -ErrorAction SilentlyContinue)
                Write-Host ('  [WARN] ' + $stuck.Count + ' 个文件被占用未删净（重启后重跑本命令收尾）：')
                $stuck | Select-Object -First 6 | ForEach-Object { Write-Host ('      ' + $_.FullName) }
            } else {
                Write-Host '  残留目录已删除'
            }
        }
        Write-Host '  [OK] 当前为未安装状态（幂等）'
        return $true
    }

    $stamp = Get-Date -Format 'MMdd_HHmmss'
    $trash = Join-Path $dst ('polish.removed_' + $stamp)
    $moved = $false
    try { [System.IO.Directory]::Move($cur, $trash); $moved = $true } catch { $moved = $false }

    if ($moved) {
        Write-Host ('  整目录移除 -> ' + (Split-Path $trash -Leaf))
        Remove-Item $trash -Recurse -Force -ErrorAction SilentlyContinue
        if (Test-Path $trash) {
            $stuck = @(Get-ChildItem $trash -Recurse -Force -File -ErrorAction SilentlyContinue)
            if ($stuck.Count -gt 0) {
                Write-Host ('  [WARN] 组件已停用，但 ' + $stuck.Count + ' 个文件被占用未删净（重启后重跑本命令收尾）：')
                $stuck | Select-Object -First 6 | ForEach-Object { Write-Host ('      ' + $_.FullName) }
            }
        } else {
            Write-Host '  组件目录已删除'
        }
    } else {
        Write-Host '  [WARN] 目录改名被占用阻止（外部进程持有文件句柄，如反作弊/杀软）：改为就地删除'
        Remove-Item (Join-Path $cur 'app_ime.exe') -Force -ErrorAction SilentlyContinue
        Write-Host '    已先移除标记文件：app_ime.exe（组件即不可用）'
        for ($k = 0; $k -lt 3; $k++) {
            Remove-Item $cur -Recurse -Force -ErrorAction SilentlyContinue
            if (-not (Test-Path $cur)) { break }
            Start-Sleep -Seconds 2
        }
        if (Test-Path $cur) {
            $stuck = @(Get-ChildItem $cur -Recurse -Force -File -ErrorAction SilentlyContinue)
            Write-Host ('  [WARN] 仍有 ' + $stuck.Count + ' 个文件被占用未删净（组件已停用；重启后重跑本命令收尾）：')
            $stuck | Select-Object -First 6 | ForEach-Object { Write-Host ('      ' + $_.FullName) }
        } else {
            Write-Host '  组件目录已删除'
        }
    }

    Get-ChildItem $dst -Directory -Filter 'polish.new_*' -ErrorAction SilentlyContinue |
        ForEach-Object { Write-Host ('  清理残留暂存：' + $_.Name); Remove-Item $_.FullName -Recurse -Force -ErrorAction SilentlyContinue }
    $prevs = @(Get-ChildItem $dst -Directory -Filter 'polish.prev_*' -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending)
    if ($prevs.Count -gt 0) {
        Write-Host ('  回退档保留（口径：保留最近 2 份、不自动删）：' + (($prevs | Select-Object -First 3 | ForEach-Object { $_.Name }) -join '、'))
    }
    Write-Host '  [OK] 润色组件已卸载（输入法本体与用户数据未动）'
    return $true
}
# --- ④ 首次安装引导（-FirstRun）：只打印，不改任何状态 -----------------------------------------
if ($FirstRun) {
    Write-Host '=== Mnemosyne 首次使用引导 ==='
    Write-Host ''
    Write-Host '  [1/3] 把输入法加进来（一次性）'
    Write-Host '        ① 打开任意能打字的地方（记事本即可）'
    Write-Host '        ② 按 Win+空格 循环切换输入法，列表里选 “Mnemosyne 输入法”'
    Write-Host '        ③ 若列表里没有它：设置 → 时间和语言 → 语言和区域 → 中文(简体) → 语言选项'
    Write-Host '           → 添加键盘 → 选 “Mnemosyne 输入法”（或重跑 setup.ps1 -Install 的第 6 步）'
    Write-Host ''
    Write-Host '  [2/3] 启动两个助手'
    Write-Host ('        · 纠错助手（学习闸门）：' + (Join-Path $dst 'csc\csc_tray.exe'))
    Write-Host ('        · 划词润色（Alt+Q） ：' + (Join-Path $dst 'polish\app_ime.exe'))
    Write-Host '        · 想开机自启：powershell -ExecutionPolicy Bypass -File setup.ps1 -AutostartOn'
    Write-Host ''
    Write-Host '  [3/3] 怎么用（一分钟）'
    Write-Host '        · 打字：直接拼音，空格上屏首选、数字选词、回车=原始拼音、Esc=清空'
    Write-Host '        · 中英切换：短按一下 Shift（英文模式下字母直通、不出候选）'
    Write-Host '        · 划词润色：用鼠标选中一段文字 → 按 Alt+Q（或双击 Ctrl / Ctrl+Alt+Q）'
    Write-Host '                    → 浮窗里 1/2/3 切 纠错/润色/情商 → 回车替换、Esc 取消'
    Write-Host '        · 没选中文字时按热键会弹一条提示，不会静默'
    Write-Host ''
    Write-Host '  [可选] 划词润色组件（约 2.2GB；不装也能用打字 + 纠错）'
    $pinfo0 = Get-PolishComponentInfo
    if ($pinfo0.Installed) {
        Write-Host ('        当前：已安装 ' + $pinfo0.Version + '（' + $pinfo0.Path + '）')
        Write-Host '        启动：双击上面这个 exe；或 setup.ps1 -PolishAutostart 登记开机自启'
    } else {
        Write-Host '        当前：未安装'
        Write-Host '        现在装（组件包取 D:\mmfree-dist 或 tsf_tip\components 里最新的 polish_*.zip）：powershell -ExecutionPolicy Bypass -File setup.ps1 -InstallPolish'
    }
    Write-Host ''
    Write-Host '  授权（试用 14 天；过期只锁润色/纠错，不锁打字）'
    # 只按文件判状态、不拉起助手进程（旧包不支持 --license-status 时会进托盘主循环，把引导卡住）
    $licFile = Join-Path $dst 'license.dat'
    $firstFile = Join-Path $dst 'first_run.txt'
    if (Test-Path $licFile) {
        Write-Host ('        检测到激活文件：' + $licFile + '（状态以托盘“授权 / 激活…”窗口为准）')
    } else {
        Write-Host '        当前：试用中（未激活）'
    }
    Write-Host ('        机器码 / 激活：托盘右键 → “授权 / 激活…”；命令行：' + (Join-Path $dst 'csc\csc_tray.exe') + ' --license-status')
    if (Test-Path $firstFile) {
        $ep = 0
        [void][long]::TryParse((Get-Content $firstFile -Raw -ErrorAction SilentlyContinue).Trim(), [ref]$ep)
        if ($ep -gt 0) {
            $d0 = [DateTimeOffset]::FromUnixTimeSeconds($ep).ToLocalTime()
            $left = 14 - [int](([DateTimeOffset]::Now - $d0).TotalDays)
            if ($left -lt 0) { $left = 0 }
            Write-Host ('        试用起点：' + $d0.ToString('yyyy-MM-dd HH:mm') + '   剩余约 ' + $left + ' 天')
        }
    }
    Write-Host ''
    Write-Host '  卸载与数据：卸载默认保留学习数据 tip_learn.tsv（清除：-Uninstall -WithPolish -PurgeUserData -ConfirmPurge）'
    Write-Host '  就绪检查：powershell -ExecutionPolicy Bypass -File deploy_check.ps1'
    exit 0
}

if ($AutostartOff) {
    Write-Host '=== 开机自启：注销（MMfreeCSC + MMfreePolish）==='
    [void](Set-CscAutostart $false)
    [void](Set-PolishAutostart $false)
    AutostartReport
    exit 0
}

if (($AutostartOn -or $CscAutostart -or $PolishAutostart) -and -not $Install) {
    Write-Host '=== 开机自启：登记（只写 HKCU Run；不改文件、不启动进程）==='
    if ($AutostartOn -or $CscAutostart) { [void](Set-CscAutostart $true) }
    if ($AutostartOn -or $PolishAutostart) { [void](Set-PolishAutostart $true) }
    AutostartReport
    exit 0
}

if ($Install) {
    $installLog = Join-Path $env:TEMP 'Mnemosyne-Install.log'
    try { Start-Transcript -Path $installLog -Force | Out-Null } catch {}
    Write-Host '=== Mnemosyne 输入法 安装 ==='
    Step 1 ("目标安装目录 " + $dst + "（用户数据目录 " + $dataDir + "）")
    New-Item -ItemType Directory -Force -Path $dst | Out-Null
    New-Item -ItemType Directory -Force -Path $dataDir | Out-Null
    # 先停止旧的候选窗辅助宿主与设置中心，避免升级时旧进程占用文件或继续显示旧界面（不关闭任何用户应用）
    Get-Process MMfreeWebUI,MMfreeSetup -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    Start-Sleep -Milliseconds 250
    # 清理上次覆盖升级遗留且已释放的 .old_* 备份文件
    Get-ChildItem $dst -Filter '*.old_*' -File -ErrorAction SilentlyContinue | ForEach-Object {
        Remove-Item $_.FullName -Force -ErrorAction SilentlyContinue
    }
    Step 2 '复制程序文件（64/32 位 TSF DLL + 词库 + 候选窗 + 设置中心 + 启用器）'
    $copyFailed = @()
    foreach ($f in $files) {
        $s = Join-Path $src $f
        if (-not (Test-Path $s)) { Write-Host ("    缺失源文件：" + $f); $copyFailed += $f; continue }
        $d = Join-Path $dst $f
        try {
            Copy-Item $s $d -Force -ErrorAction Stop
            Write-Host ("    " + $f + " -> " + $d)
        } catch {
            # 目标被宿主占用：改名换位
            try {
                $old = Join-Path $dst ($f + '.old_' + (Get-Date -Format 'HHmmss'))
                Move-Item $d $old -Force -ErrorAction Stop
                Copy-Item $s $d -Force -ErrorAction Stop
                Write-Host ("    " + $f + " -> " + $d + "（旧文件被占用，已改名换位）")
            } catch {
                Write-Host ("    " + $f + " 复制失败：" + $_.Exception.Message)
                $copyFailed += $f
            }
        }
    }
    if ($copyFailed.Count -gt 0) {
        Write-Host ("    安装终止，必要文件未复制：" + ($copyFailed -join ', '))
        try { Stop-Transcript | Out-Null } catch {}
        exit 1
    }
    Step 2.5 '配置安装目录访问权限（允许 Win11 记事本/Edge/UWP AppContainer 与普通用户加载）'
    $aclOk = Grant-InstallDirAcl $dst
    Write-Host ("    icacls AppContainer/Users RX: " + $(if ($aclOk) { '成功' } else { '警告（请检查目录权限）' }))
    if ((Test-Path $dataDir) -and ($dataDir.TrimEnd('\') -ine $dst.TrimEnd('\'))) {
        # 从老版本（%LOCALAPPDATA%\MMfreeIME）平滑覆盖升级：仅清理旧版程序副本，完整保留用户配置/词库/剪贴板历史
        foreach ($legacyBin in $files) {
            $lp = Join-Path $dataDir $legacyBin
            if (Test-Path $lp) {
                Remove-Item $lp -Force -ErrorAction SilentlyContinue
            }
        }
    }
    Step 3 '安装纠错助手 csc_tray（免 Python；托盘图标 + 开机自启选项）'
    $cscSrc = Join-Path $src 'csc_dist'
    $cscDst = Join-Path $dst 'csc'
    $cscExe = Join-Path $cscDst 'csc_tray.exe'
    if (Test-Path $cscSrc) {
        New-Item -ItemType Directory -Force -Path $cscDst | Out-Null
        robocopy $cscSrc $cscDst /MIR /NFL /NDL /NJH /NJS /NP | Out-Null
        Write-Host ("    " + $cscSrc + " -> " + $cscDst)
        if (Test-Path $cscExe) {
            if ($CscAutostart) {
                [void](Set-CscAutostart $true)
                Write-Host '    开机自启：已登记 MMfreeCSC（-CscAutostart；托盘右键可关）'
            } else {
                Write-Host '    开机自启：未登记（要登记：setup.ps1 -CscAutostart，或安装时 -Install -CscAutostart）'
            }
            $running = Get-Process csc_tray -ErrorAction SilentlyContinue
            if (-not $running) { Start-Process -FilePath $cscExe -WindowStyle Hidden }
            Write-Host '    已启动（托盘出现图标；首次加载模型约数秒）'
        }
    } else {
        Write-Host ("    （源目录不存在，跳过：" + $cscSrc + "）")
    }
    Step 3.5 '划词润色组件（可选下载件：默认不装，-WithPolish 才装）'
    if ($WithPolish) {
        $okPol = Install-PolishComponent
        if ($okPol) {
            $polExe2 = Join-Path (Join-Path $dst 'polish') 'app_ime.exe'
            if ($PolishAutostart) {
                if (Set-PolishAutostart $true) { Write-Host '    开机自启：已登记 MMfreePolish' }
                $running = Get-Process app_ime -ErrorAction SilentlyContinue
                if (-not $running) {
                    Start-Process -FilePath $polExe2 -WindowStyle Hidden
                    Write-Host '    已启动（加载权重约 13 秒，内存约 1.9GB；日志 polish\app_ime.log）'
                } else { Write-Host '    已在运行，未重复启动' }
            } else {
                Write-Host ('    用法：双击 ' + $polExe2 + '（常驻热键 Alt+Q 划词润色）；自检 ' + $polExe2 + ' --selftest')
                Write-Host '    开机自启：未登记（要登记：setup.ps1 -PolishAutostart）'
            }
        } else {
            Write-Host '    [WARN] 润色组件未装成功（主包不受影响；可稍后单独跑 setup.ps1 -InstallPolish）'
        }
    } else {
        $pinfo1 = Get-PolishComponentInfo
        if ($pinfo1.Installed) {
            Write-Host ('    已安装 ' + $pinfo1.Version + '（本次保留）')
        } else {
            Write-Host '    未安装（可选）。要装：把组件 zip 放到 tsf_tip\components，再跑 setup.ps1 -InstallPolish'
        }
    }
    Step 4 '注册 32 位与 64 位 CLSID / CTF（含现代应用 IMMERSIVESUPPORT 与任务栏图标支持）'
    $regsvr32 = Join-Path $env:SystemRoot 'SysWOW64\regsvr32.exe'
    $regsvr64 = if (Test-Path (Join-Path $env:SystemRoot 'Sysnative\regsvr32.exe')) { Join-Path $env:SystemRoot 'Sysnative\regsvr32.exe' } else { Join-Path $env:SystemRoot 'System32\regsvr32.exe' }
    $dll86 = Join-Path $dst 'tip_x86.dll'
    $dll64 = Join-Path $dst 'tip_x64.dll'
    if ((Test-Path $regsvr32) -and (Test-Path $dll86)) {
        $ec86 = Invoke-RegSvr $regsvr32 $dll86
        Write-Host ("    regsvr32(x86) exit=" + $ec86)
        if ($ec86 -ne 0) { Write-Host '    32 位 TSF 注册失败，安装终止。'; try { Stop-Transcript | Out-Null } catch {}; exit 1 }
    }
    $ec64 = Invoke-RegSvr $regsvr64 $dll64
    Write-Host ("    regsvr32(x64) exit=" + $ec64)
    if ($ec64 -ne 0) { Write-Host '    64 位 TSF 注册失败，安装终止。'; try { Stop-Transcript | Out-Null } catch {}; exit 1 }
    Step 5 '启用机器默认与当前用户语言档案（zh-CN）'
    $e = Join-Path $dst 'tip_enable.exe'
    if (Test-Path $e) { & $e enable }
    Step 6 '加入用户输入法列表'
    $added = AddInputMethod
    Write-Host ("    " + $(if ($added) { '已加入（Win+空格 可切换）' } else { '已在列表中或已启用默认中文输入法' }))
    Step 6.5 '检查 WebView2 Runtime（候选窗渲染依赖）'
    $wv2Ver = Test-WebView2Runtime
    if ($wv2Ver) {
        Write-Host ("    WebView2 Runtime 已就绪：" + $wv2Ver)
    } else {
        Write-Host '    [WARN] 未检测到 Microsoft Edge WebView2 Runtime！'
        Write-Host '           客户机若未安装 WebView2 Runtime，切换输入法后无法弹出候选窗。'
        Write-Host '           请安装微软官方 Evergreen WebView2 Runtime 后重新切换输入法。'
    }
    Step 7 '完成。请测试：记事本/浏览器 -> Win+空格 切到 Mnemosyne -> 右下角出现 中/英 图标并输入拼音出候选'
    Write-Host '    首次使用引导（三步上手 + 授权说明）：powershell -ExecutionPolicy Bypass -File setup.ps1 -FirstRun'
    ResidueReport
    try { Stop-Transcript | Out-Null } catch {}
    if (-not $wv2Ver) { exit 2 }
    exit 0
}

if ($InstallPolish) {
    Write-Host '=== Mnemosyne 润色组件 安装 / 更新 ==='
    if (-not (Install-PolishComponent)) {
        Write-Host '  安装失败（见上）；现有版本未被破坏。'
        exit 1
    }
    if ($PolishAutostart) { [void](Set-PolishAutostart $true) }
    Write-Host ''
    Write-Host '  完成。启动：双击 %LOCALAPPDATA%\MMfreeIME\polish\app_ime.exe'
    Write-Host '        自检：app_ime.exe --selftest    状态：app_ime.exe --gate-status'
    exit 0
}

if ($UninstallPolish) {
    Write-Host '=== Mnemosyne 润色组件 卸载（仅组件） ==='
    if (-not (Uninstall-PolishComponent)) {
        Write-Host '  卸载未完成（见上）；输入法本体未受影响。可重跑本命令（幂等）。'
        exit 1
    }
    exit 0
}

if ($PostInstall) {
    Write-Host '=== Mnemosyne 安装器侧动作（-PostInstall：不复制文件，只配置权限/注册/启用/加列表） ==='
    [void](Grant-InstallDirAcl $dst)
    Step 4 '注册 32 位与 64 位 CLSID / CTF（安装器已提升权限；此处不会再弹 UAC）'
    $regsvr32 = Join-Path $env:SystemRoot 'SysWOW64\regsvr32.exe'
    $regsvr64 = if (Test-Path (Join-Path $env:SystemRoot 'Sysnative\regsvr32.exe')) { Join-Path $env:SystemRoot 'Sysnative\regsvr32.exe' } else { Join-Path $env:SystemRoot 'System32\regsvr32.exe' }
    $dll86 = Join-Path $dst 'tip_x86.dll'
    $dll64 = Join-Path $dst 'tip_x64.dll'
    if ((Test-Path $regsvr32) -and (Test-Path $dll86)) {
        $ec86 = Invoke-RegSvr $regsvr32 $dll86
        Write-Host ("    regsvr32(x86) exit=" + $ec86)
    }
    $ec64 = Invoke-RegSvr $regsvr64 $dll64
    Write-Host ("    regsvr32(x64) exit=" + $ec64)
    Step 5 '启用机器默认与当前用户语言档案（zh-CN）'
    $e = Join-Path $dst 'tip_enable.exe'
    if (Test-Path $e) { & $e enable } else { Write-Host '    （缺 tip_enable.exe，跳过）' }
    Step 6 '加入用户输入法列表'
    $added = AddInputMethod
    Write-Host ("    " + $(if ($added) { '已加入（Win+空格 可切换）' } else { '已在列表中' }))
    Step 7 '启动纠错助手'
    $cscExe = Join-Path $dst 'csc\csc_tray.exe'
    if ((Test-Path $cscExe) -and -not (Get-Process csc_tray -ErrorAction SilentlyContinue)) {
        Start-Process -FilePath $cscExe -WindowStyle Hidden
        Write-Host '    已启动（托盘出现图标；首次加载模型约数秒）'
    } else {
        Write-Host '    已在运行或未安装，跳过'
    }
    ResidueReport
    exit 0
}

if ($Uninstall) {
    Write-Host '=== Mnemosyne 输入法 卸载 ==='
    Step 1 '从用户输入法列表移除'
    $rm = RemoveInputMethod
    Write-Host ("    " + $(if ($rm) { '已移除' } else { '原本不在列表中' }))
    Step 2 '停用用户语言档案'
    $e = Join-Path $dst 'tip_enable.exe'
    if (Test-Path $e) { & $e disable } else { Write-Host '    （安装目录无 tip_enable.exe，跳过）' }
    Step 3 '停止纠错助手；注销开机自启（组件按口径处理）'
    $cscExe = Join-Path $dst 'csc\csc_tray.exe'
    if (Test-Path $cscExe) { & $cscExe --autostart-off | Out-Null }
    Get-Process csc_tray -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    if ($WithPolish) {
        Get-Process app_ime -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
        Remove-ItemProperty -Path 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Run' -Name 'MMfreePolish' -ErrorAction SilentlyContinue
        Write-Host '    已停止 csc_tray / app_ime 进程 + 已移除 HKCU Run 项（MMfreeCSC / MMfreePolish）'
    } else {
        Write-Host '    已停止 csc_tray；润色组件进程/自启不动作（仅主包口径；全清请加 -WithPolish）'
    }
    Step 4 '注销 32 位与 64 位 CLSID / CTF'
    Get-Process MMfreeWebUI -ErrorAction SilentlyContinue | Stop-Process -Force -ErrorAction SilentlyContinue
    $regsvr32 = Join-Path $env:SystemRoot 'SysWOW64\regsvr32.exe'
    $regsvr64 = if (Test-Path (Join-Path $env:SystemRoot 'Sysnative\regsvr32.exe')) { Join-Path $env:SystemRoot 'Sysnative\regsvr32.exe' } else { Join-Path $env:SystemRoot 'System32\regsvr32.exe' }
    $dll86 = Join-Path $dst 'tip_x86.dll'
    if ((Test-Path $regsvr32) -and (Test-Path $dll86)) {
        $ec86 = Invoke-RegSvr $regsvr32 $dll86 -Unregister
        Write-Host ("    regsvr32(x86) /u exit=" + $ec86)
    }
    $dll = Join-Path $dst 'tip_x64.dll'
    if (-not (Test-Path $dll)) {
        $legacyDll = Join-Path $dataDir 'tip_x64.dll'
        if (Test-Path $legacyDll) { $dll = $legacyDll }
    }
    if (Test-Path $dll) {
        $ec64 = Invoke-RegSvr $regsvr64 $dll -Unregister
        Write-Host ("    regsvr32(x64) /u exit=" + $ec64)
    } else {
        Write-Host '    （安装目录无 DLL，跳过注销）'
    }
    Step 4 '删除安装目录（用户学习数据默认保留）'
    $doPurge = Resolve-PurgeUserData
    $keptData = @()
    if ($WithPolish) {
        if (Test-Path $dst) {
            Get-ChildItem $dst -Force | ForEach-Object {
                if (-not $doPurge -and (Test-UserDataFile $_.Name)) {
                    $keptData += $_.Name
                    Write-Host ('    保留（用户数据）：' + $_.Name)
                } else {
                    Write-Host ('    删除 ' + $_.Name)
                    Remove-Item $_.FullName -Recurse -Force -ErrorAction SilentlyContinue
                }
            }
        }
    } else {
        $kept = 0
        if (Test-Path $dst) {
            Get-ChildItem $dst -Force | ForEach-Object {
                if ($_.Name -like 'polish*') {
                    $kept++
                    Write-Host ('    保留（润色组件）：' + $_.Name)
                } elseif (-not $doPurge -and (Test-UserDataFile $_.Name)) {
                    $keptData += $_.Name
                    Write-Host ('    保留（用户数据）：' + $_.Name)
                } else {
                    Write-Host ('    删除 ' + $_.Name)
                    Remove-Item $_.FullName -Recurse -Force -ErrorAction SilentlyContinue
                }
            }
        }
        Write-Host ('    （仅主包口径：组件相关 ' + $kept + ' 项保留；要连组件全清：-Uninstall -WithPolish）')
    }
    if ($keptData.Count -gt 0) {
        Write-Host ('    用户学习数据已保留：' + ($keptData -join '、') + '（要一并清除：-Uninstall -WithPolish -PurgeUserData -ConfirmPurge）')
    }
    $stuck = @(Get-ChildItem $dst -Recurse -Force -File -ErrorAction SilentlyContinue | Where-Object { -not (Test-UserDataFile $_.Name) })
    if ($stuck.Count -gt 0) {
        Write-Host '    [WARN] 以下文件被其它进程占用、未能删除（关闭相关程序或注销/重启后可删）：'
        $stuck | ForEach-Object { Write-Host ('      ' + $_.FullName) }
    }
    if (Test-Path $dst) {
        $leftOver = @(Get-ChildItem $dst -Force -ErrorAction SilentlyContinue)
        if ($leftOver.Count -eq 0) { Remove-Item $dst -Force -ErrorAction SilentlyContinue }
    }
    Step 4.5 '清理用户级注册项（HKCU: CTF TIP 档案 / SortOrder 排序表）'
    Remove-Item ("HKCU:\SOFTWARE\Microsoft\CTF\TIP\" + $clsid) -Recurse -Force -ErrorAction SilentlyContinue
    Get-ChildItem 'HKCU:\SOFTWARE\Microsoft\CTF\SortOrder' -Recurse -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -like ('*' + $clsid + '*') } |
        ForEach-Object { Remove-Item $_.PSPath -Recurse -Force -ErrorAction SilentlyContinue }
    Write-Host '    已清理'
    Step 5 '残留检查'
    ResidueReport
    Write-Host '  提示：开发目录的注册如需恢复，可在开发目录重新 regsvr32（安装目录注册已被本步覆盖/清除）。'
    exit 0
}

Write-Host '=== Mnemosyne 输入法 状态 ==='
ResidueReport
Write-Host ("  用法：setup.ps1 -Install / -Uninstall / -Verify")
Write-Host ("        分档：-Install [-WithPolish] / -InstallPolish [-PolishZip <zip>] / -UninstallPolish / -Uninstall [-WithPolish]")
Write-Host ("        用户数据：卸载默认保留 tip_learn.tsv 等；清除加 -PurgeUserData -ConfirmPurge")
Write-Host ("        自启：setup.ps1 -CscAutostart / -PolishAutostart / -AutostartOn / -AutostartOff")
exit 0
