param([switch]$Test,[switch]$Demo,[switch]$Isolated)
if($Isolated){ $Demo = $true }
if($Demo){ $Test = $true }
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Path build -Force | Out-Null
    & windres.exe --input rift.rc --output build/rift.o --output-format coff
    if ($LASTEXITCODE) { throw 'Failed to compile resources.' }
    $target = if($Test){'build/RiftTest.exe'}else{'Rift.exe'}
    $source = if($Test){'test.cpp'}else{'rift.cpp'}
    $opt=if($Test){'-O0'}else{'-O2'}
    & g++.exe -std=c++20 $opt -Wall -Wextra -Wno-missing-field-initializers -municode -mwindows -static -s -DUNICODE -D_UNICODE -DNOMINMAX -D_WIN32_WINNT=0x0A00 -o $target $source build/rift.o -ldwmapi -ldcomp -ld3d11 -ldxgi -ld3dcompiler_47 -ld2d1 -ldwrite -lshell32 -lole32 -loleaut32 -lgdi32 -luuid -lwindowscodecs -lgdiplus -lwinmm
    if ($LASTEXITCODE) { throw 'Failed to build Rift. Quit any running copy before rebuilding.' }
    Get-Item -LiteralPath $target | Select-Object FullName,Length
    if($Test) {
        $runArgs = if($Isolated){'--isolated'}elseif($Demo){'--demo'}else{'--test'}
        $process=Start-Process -FilePath $target -WindowStyle Hidden -PassThru -Wait -ArgumentList $runArgs
        Get-Content -LiteralPath build/test.txt
        if($process.ExitCode){ throw "Rift integration test failed ($($process.ExitCode))." }
        if($Demo){
            & ffmpeg.exe -y -loglevel error -f rawvideo -video_size 1280x800 -framerate 30 -pixel_format bgra -i build/sample.bgra -c:v libx264 -preset veryfast -crf 17 -pix_fmt yuv420p -movflags +faststart build/flight.mp4
            if($LASTEXITCODE){ throw 'Demo encoding failed.' }
            Remove-Item -LiteralPath 'build/sample.bgra'
        }
    }
} finally {
    Pop-Location
}
