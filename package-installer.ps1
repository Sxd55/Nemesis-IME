$ErrorActionPreference = 'Stop'
$root = $PSScriptRoot
$versionSource = [IO.File]::ReadAllText((Join-Path $root 'build-version.h'))
if ($versionSource -notmatch '#define\s+MNEMOSYNE_VERSION\s+"([0-9]+\.[0-9]+\.[0-9]+(?:\.[0-9]+)?(?:-[0-9A-Za-z.-]+)?)"') {
    throw '公开版本号尚未配置。'
}
$releaseVersion = $Matches[1]
$releaseBuild = if ($versionSource -match '#define\s+MNEMOSYNE_BUILD_ID\s+"([0-9A-Za-z.-]+)"') { $Matches[1] } else { $null }
$releaseFileVersion = if ($versionSource -match '#define\s+MNEMOSYNE_FILE_VERSION_STRING\s+"([0-9.]+)"') { $Matches[1] } else { $null }
Push-Location $root
try {
    & node.exe build-ui.cjs
    if ($LASTEXITCODE -ne 0) { throw '正式候选窗构建失败。' }
    & $env:ComSpec /c build_ui_release.bat
    if ($LASTEXITCODE -ne 0) { throw '输入法组件编译失败。' }
}
finally { Pop-Location }

$release = Join-Path $root 'artifacts\release'
$output = Join-Path $release 'Mnemosyne-Setup.exe'
$stub = Join-Path $release 'installer-stub.exe'
$uninstaller = Join-Path $release 'Uninstall.exe'
$payload = @('tip_x64.dll','tip_x86.dll','MMfreeSetup.exe','MMfreeWebUI.exe','cand_web.html','tip_lex.dat','tip_lex_ref10k.tsv','tip_enable.exe','Uninstall.exe','setup.ps1')
foreach ($name in $payload) {
    if (-not (Test-Path -LiteralPath (Join-Path $release $name))) { throw "安装包缺少文件：$name" }
}

$manifest = Join-Path $release 'installer.manifest'
$manifestXml = @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<assembly xmlns="urn:schemas-microsoft-com:asm.v1" manifestVersion="1.0" xmlns:asmv3="urn:schemas-microsoft-com:asm.v3">
  <trustInfo xmlns="urn:schemas-microsoft-com:asm.v3">
    <security>
      <requestedPrivileges>
        <requestedExecutionLevel level="requireAdministrator" uiAccess="false"/>
      </requestedPrivileges>
    </security>
  </trustInfo>
  <dependency>
    <dependentAssembly>
      <assemblyIdentity type="win32" name="Microsoft.Windows.Common-Controls" version="6.0.0.0" processorArchitecture="*" publicKeyToken="6595b64144ccf1df" language="*"/>
    </dependentAssembly>
  </dependency>
  <asmv3:application>
    <asmv3:windowsSettings>
      <dpiAwareness xmlns="http://schemas.microsoft.com/SMI/2016/WindowsSettings">PerMonitorV2</dpiAwareness>
    </asmv3:windowsSettings>
  </asmv3:application>
</assembly>
'@
[IO.File]::WriteAllText($manifest, $manifestXml, (New-Object Text.UTF8Encoding($false)))
$mt = Get-ChildItem 'C:\Program Files (x86)\Windows Kits\10\bin' -Filter mt.exe -Recurse -ErrorAction SilentlyContinue | Where-Object { $_.FullName -match '\\x64\\mt\.exe$' } | Sort-Object FullName -Descending | Select-Object -First 1
if (-not $mt) { throw '未找到 Windows SDK manifest 工具。' }

# 先给独立图形卸载器写入管理员 + 高分屏 + 现代控件清单（在封包进安装器之前写入，保证逐字节校验一致）
& $mt.FullName -nologo -manifest $manifest "-outputresource:$uninstaller;#1"
if ($LASTEXITCODE -ne 0) { throw '卸载器管理员权限清单写入失败。' }

Copy-Item -LiteralPath $stub -Destination $output -Force
& $mt.FullName -nologo -manifest $manifest "-outputresource:$output;#1"
if ($LASTEXITCODE -ne 0) { throw '安装包管理员权限清单写入失败。' }

$stream = [IO.File]::Open($output, [IO.FileMode]::Open, [IO.FileAccess]::Write, [IO.FileShare]::None)
try {
    [void]$stream.Seek(0, [IO.SeekOrigin]::End)
    $lengths = New-Object 'System.Collections.Generic.List[UInt64]'
    foreach ($name in $payload) {
        $source = [IO.File]::OpenRead((Join-Path $release $name))
        try {
            $lengths.Add([UInt64]$source.Length)
            $source.CopyTo($stream)
        }
        finally { $source.Dispose() }
    }
    $writer = New-Object IO.BinaryWriter($stream)
    $writer.Write([Text.Encoding]::ASCII.GetBytes('MMFREE03'))
    foreach ($length in $lengths) { $writer.Write([UInt64]$length) }
    $writer.Flush()
}
finally { $stream.Dispose() }

$hash = (Get-FileHash -LiteralPath $output -Algorithm SHA256).Hash.ToLowerInvariant()
$record = [ordered]@{name='Mnemosyne-Setup.exe';version=$releaseVersion;build=$releaseBuild;fileVersion=$releaseFileVersion;created=(Get-Date -Format 'yyyy-MM-dd HH:mm:ss');bytes=(Get-Item $output).Length;sha256=$hash;includes=$payload}
[IO.File]::WriteAllText((Join-Path $release 'Mnemosyne-Setup.json'), ($record | ConvertTo-Json -Depth 4), (New-Object Text.UTF8Encoding($false)))
Write-Output "Installer: $output"
Write-Output "SHA256: $hash"
