Push-Location (Split-Path $PSScriptRoot)
try {
$ErrorActionPreference='Stop'
$movie='build/flight.mp4'
$frames=[int](& ffprobe.exe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 $movie)
if ($frames -lt 165 -or $frames -gt 205){throw "Unexpected demo duration $frames"}
$drop=[int][Math]::Round(($frames-36)*1000/30)
Write-Output "Frames $frames, Drop at $drop ms"
& ffmpeg.exe -v error -y -i $movie -i assets/shot.wav -i assets/jump.wav -filter_complex "[1:a]adelay=333:all=1[a];[2:a]adelay=${drop}:all=1[b];[a][b]amix=inputs=2:normalize=0,volume=9dB,apad[s]" -map 0:v -map "[s]" -c:v copy -c:a aac -movflags +faststart -shortest previews/window-throw.mp4
if ($LASTEXITCODE) {throw 'Video encoding failed'}
# Keep the flight and drop at native speed. Tighten only the scripted mouse
# movements and the stationary frames at the two ends of the GIF loop.
$dropFrame=$frames-36
$firstMove=$dropFrame-96
$cut=$frames-6
$timing="select='gte(n,6)*lt(n,$cut)*if(between(n,$firstMove,$($dropFrame-1)),not(eq(mod(n-$firstMove,3),1)),1)',setpts=N/(30*TB),fps=25"
& ffmpeg.exe -v error -y -i $movie -filter_complex "[0:v]$timing,scale=900:-2:flags=lanczos,split[s0][s1];[s0]palettegen=stats_mode=full[p];[s1][p]paletteuse=dither=bayer:bayer_scale=3:diff_mode=rectangle" -loop 0 previews/window-throw.gif
if ($LASTEXITCODE) {throw 'GIF encoding failed'}
& ffmpeg.exe -loglevel error -y -i previews/window-throw.gif -vf "select='not(mod(n,5))',scale=330:-2,tile=4x6" -frames:v 1 build/inspect.jpg
Get-ChildItem previews/window-throw.* | Select-Object Name,Length
} finally {Pop-Location}
