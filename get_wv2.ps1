$ErrorActionPreference = 'Stop'
$dir = "C:\Users\24122\Desktop\AIITEMS\SAVAGE\matmul_free_input_poc\tsf_tip"
$dest = "$dir\webview2_sdk"
$zipPath = "$dir\wv2.zip"

Write-Host "Downloading Microsoft.Web.WebView2 package..."
Invoke-WebRequest -Uri "https://www.nuget.org/api/v2/package/Microsoft.Web.WebView2/1.0.2903.40" -OutFile $zipPath

Write-Host "Extracting package..."
Expand-Archive -Path $zipPath -DestinationPath $dest -Force
Remove-Item $zipPath -Force

Write-Host "Verifying files..."
Get-ChildItem -Path $dest -Recurse -Filter "WebView2.h" | Select-Object FullName
Get-ChildItem -Path $dest -Recurse -Filter "*WebView2Loader*" | Select-Object FullName
Write-Host "Done!"
