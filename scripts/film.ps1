param(
    [Parameter(Mandatory)][ValidatePattern('^[a-z0-9_-]+$')][string]$Stage
)
$ErrorActionPreference = 'Stop'
Set-Location (Join-Path $PSScriptRoot '..')
$folder = (Resolve-Path "build/ui/$Stage").Path
$clips = Get-ChildItem -LiteralPath (Join-Path $folder 'frames') -Directory | Sort-Object Name
$lines = [Collections.Generic.List[string]]::new()
$lines.Add('ffconcat version 1.0')
$clock = [CultureInfo]::InvariantCulture
$last = ''
foreach ($clip in $clips) {
    if ($clip.Name -notmatch '^[0-9]+[a-z]?-[a-z0-9-]+$') { throw 'Unexpected clip name' }
    $files = @(Get-ChildItem -LiteralPath $clip.FullName -Filter '*.png' | Sort-Object { [long]$_.BaseName })
    $total = [long](Get-Content -Raw -LiteralPath (Join-Path $clip.FullName 'elapsed.txt'))
    if (!$files.Count -or $total -le 0) { throw 'Incomplete recording' }
    for ($i = 0; $i -lt $files.Count; $i++) {
        $frame = $files[$i]
        $end = if ($i+1 -lt $files.Count) { [long]$files[$i+1].BaseName } else { $total }
        $ms = $end - [long]$frame.BaseName
        if ($ms -le 0) { throw 'Non-positive frame interval' }
        $last = "file 'frames/$($clip.Name)/$($frame.Name)'"
        $lines.Add($last)
        $lines.Add('option framerate 1000')
        $lines.Add('duration ' + ($ms / 1000.0).ToString('F3', $clock))
    }
}
if (!$last) { throw 'No frame found' }
$lines.Add($last)
$lines.Add('option framerate 1000')
$index = Join-Path $folder 'film.ffconcat'
[IO.File]::WriteAllLines($index, $lines, [Text.Encoding]::ASCII)
$movie = Join-Path $folder 'interaction.mp4'
& ffmpeg -hide_banner -loglevel error -y -f concat -safe 0 -i $index -an -vf 'fps=30,format=yuv420p' -c:v libx264 -preset medium -crf 16 -movflags +faststart $movie
if ($LASTEXITCODE) { exit $LASTEXITCODE }
& ffprobe -v error -show_entries stream=width,height,codec_name,duration,nb_frames -of default=noprint_wrappers=1 $movie
exit $LASTEXITCODE
