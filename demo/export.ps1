Push-Location (Split-Path $PSScriptRoot)
try {
    $ErrorActionPreference='Stop'
    $movie='build/flight.mp4'
    $frames=[int](& ffprobe.exe -v error -select_streams v:0 -show_entries stream=nb_frames -of csv=p=0 $movie)
    $cue=ConvertFrom-StringData (Get-Content -Raw -LiteralPath build/cues.txt)
    $previous=-1
    foreach($event in 'pick','shot','travel','pick2','shot2','drop'){
        if(!$cue.ContainsKey($event) -or [int]$cue[$event] -le $previous){throw "Missing or out-of-order cue $event"}
        $previous=[int]$cue[$event]
    }
    if([Math]::Abs($frames-($previous*30/1000+32)) -gt 1){throw 'Recording does not match the event log.'}
    # Capture times come from the recorded frames, independent of GPU speed.
    $mix="[0:a]adelay=$($cue.pick):all=1[a];[1:a]adelay=$($cue.shot):all=1[b];[2:a]adelay=$($cue.travel):all=1[c];" +
         "[3:a]adelay=$($cue.pick2):all=1[d];[4:a]adelay=$($cue.shot2):all=1[e];[5:a]adelay=$($cue.drop):all=1[f];" +
         "[a][b][c][d][e][f]amix=inputs=6:normalize=0,volume=8dB,apad=pad_dur=1[s]"
    & ffmpeg.exe -v error -y -i assets/tick.wav -i assets/shot.wav -i assets/jump.wav -i assets/tick.wav -i assets/shot.wav -i assets/jump.wav -filter_complex $mix -map "[s]" -c:a pcm_s16le build/demo-mix.wav
    if ($LASTEXITCODE) {throw 'Audio mix failed'}
    & ffmpeg.exe -v error -y -i $movie -i build/demo-mix.wav -map 0:v -map 1:a -c:v copy -c:a aac -movflags +faststart -shortest previews/window-throw.mp4
    if ($LASTEXITCODE) {throw 'Video encoding failed'}
    & ffmpeg.exe -v error -y -i $movie -filter_complex "[0:v]fps=25,scale=840:-2:flags=lanczos,split[s0][s1];[s0]palettegen=stats_mode=full[p];[s1][p]paletteuse=dither=bayer:bayer_scale=3:diff_mode=rectangle" -loop 0 previews/window-throw.gif
    if ($LASTEXITCODE) {throw 'GIF encoding failed'}
    & ffmpeg.exe -loglevel error -y -i previews/window-throw.gif -vf "select='not(mod(n,7))',scale=300:-2,tile=5x8" -frames:v 1 build/inspect.jpg
    Get-ChildItem previews/window-throw.* | Select-Object Name,Length
} finally {Pop-Location}
