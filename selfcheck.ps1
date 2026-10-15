param([string]$LogPath)
$pat = "有汉字输出的用例|验收：|简拼：|长词：|定向复测|P95=|分页自测|学习|复载|\[data\]|\[mem\]|\[parity\]|\[selfcheck\]"
Get-Content $LogPath -Encoding UTF8 | Select-String -Pattern $pat | ForEach-Object { $_.Line }
