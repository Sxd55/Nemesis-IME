$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$evidenceRoot = Join-Path $taskRoot 'artifacts/rea-20261021/memory/rime'
New-Item -ItemType Directory -Force -Path $evidenceRoot | Out-Null
$commit = '1b3417d2b6a11b5e50e0e1fa9dc396056aa11dce'
$files = @('src/rime/gear/memory.cc', 'src/rime/dict/user_dictionary.cc', 'src/rime/dict/user_db.cc', 'src/rime/algo/dynamics.h', 'LICENSE')
$manifest = @()
foreach ($relative in $files) {
    $destination = Join-Path $evidenceRoot ($relative.Replace('/', '__'))
    $url = "https://raw.githubusercontent.com/rime/librime/$commit/$relative"
    Invoke-WebRequest -Uri $url -OutFile $destination
    $manifest += [ordered]@{
        repository = 'https://github.com/rime/librime'
        commit = $commit
        source = $relative
        url = $url
        local = $destination
        sha256 = (Get-FileHash -LiteralPath $destination -Algorithm SHA256).Hash.ToLowerInvariant()
        bytes = (Get-Item -LiteralPath $destination).Length
    }
}
$manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $evidenceRoot 'manifest.json') -Encoding utf8
$manifest | ForEach-Object { [pscustomobject]$_ } | Select-Object source, sha256, bytes | ConvertTo-Json
