$ErrorActionPreference='Stop'
Push-Location (Split-Path $PSScriptRoot)
try {
New-Item -ItemType Directory -Path build -Force | Out-Null
& g++.exe -std=c++20 -O0 -Wall -Wno-missing-field-initializers -static -municode -mwindows -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -o build/Studio.exe studio.cpp -lole32 -loleaut32 -luuid -lgdi32 -lgdiplus
if ($LASTEXITCODE){throw 'Studio compile failed'}
$ErrorActionPreference="Stop"
$http=Start-Process -FilePath python.exe -ArgumentList '-m http.server 38437 --bind 127.0.0.1 --directory demo/site' -WindowStyle Hidden -PassThru
try {
Start-Sleep -Seconds 2
if($http.HasExited){throw 'Local demo server unavailable'}
$p=Start-Process -FilePath .\build\Studio.exe -WindowStyle Hidden -Wait -PassThru
Write-Output $p.ExitCode
Get-Content build/studio.txt
}finally{if(!$http.HasExited){$http.Kill()}}
if($p.ExitCode){throw 'Sample window capture or browser tab check failed.'}
} finally {Pop-Location}
