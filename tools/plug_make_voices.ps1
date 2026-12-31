# Plug: records every buyer line with your ElevenLabs voices into mods\plug_lines (and VODKA's mods\plug_lines).
# Reads plug_eleven.ini (your key and voice IDs) and plug_lines.txt (the lines). Lines already recorded are skipped;
# run with -Redo to record them all again (after changing a voice).
param([switch]$Redo)
$ErrorActionPreference = 'Stop'
$here = Split-Path -Parent $MyInvocation.MyCommand.Path
$ini = @{}
foreach ($l in Get-Content (Join-Path $here 'plug_eleven.ini')) { if ($l -match '^\s*([a-z_]+)\s*=\s*(.*)$') { $ini[$matches[1]] = $matches[2].Trim() } }
if (-not $ini['api_key']) { Write-Host "Put your ElevenLabs API key and voice IDs in plug_eleven.ini first (it opens now)."; Start-Process notepad (Join-Path $here 'plug_eleven.ini'); exit 1 }
$voices = @{ 'nm' = $ini['nice_guy']; 'nf' = $ini['nice_girl']; 'sm' = $ini['street_guy']; 'sf' = $ini['street_girl'] }
$model = if ($ini['model']) { $ini['model'] } else { 'eleven_v3' }
$out = Join-Path $here 'plug_lines'
New-Item -ItemType Directory -Force -Path $out | Out-Null
function Wav([byte[]]$pcm, [string]$path, [int]$rate) {
  $ms = New-Object IO.MemoryStream; $w = New-Object IO.BinaryWriter($ms)
  $w.Write([Text.Encoding]::ASCII.GetBytes('RIFF')); $w.Write([int](36 + $pcm.Length)); $w.Write([Text.Encoding]::ASCII.GetBytes('WAVEfmt '))
  $w.Write([int]16); $w.Write([int16]1); $w.Write([int16]1); $w.Write([int]$rate); $w.Write([int]($rate * 2)); $w.Write([int16]2); $w.Write([int16]16)
  $w.Write([Text.Encoding]::ASCII.GetBytes('data')); $w.Write([int]$pcm.Length); $w.Write($pcm); $w.Flush()
  [IO.File]::WriteAllBytes($path, $ms.ToArray())
}
function Say([string]$voice, [string]$text, [string]$mdl) {
  $body = [Text.Encoding]::UTF8.GetBytes((@{ text = $text; model_id = $mdl } | ConvertTo-Json -Compress))
  $tmp = [IO.Path]::GetTempFileName()
  Invoke-WebRequest -UseBasicParsing -Method Post -Uri "https://api.elevenlabs.io/v1/text-to-speech/$($voice)?output_format=pcm_24000" `
    -Headers @{ 'xi-api-key' = $ini['api_key'] } -ContentType 'application/json' -Body $body -OutFile $tmp | Out-Null
  $b = [IO.File]::ReadAllBytes($tmp); Remove-Item $tmp; return ,$b
}
$made = 0; $skipped = 0; $failed = 0
foreach ($l in Get-Content (Join-Path $here 'plug_lines.txt') -Encoding UTF8) {
  if ($l -match '^\s*#' -or -not $l.Trim()) { continue }
  $p = $l.Split('|'); if ($p.Count -lt 4) { continue }
  foreach ($g in 'm', 'f') {
    $key = $p[0] + $g; $vid = $voices[$key]
    if (-not $vid) { continue }
    $file = Join-Path $out ("{0}_{1}.wav" -f $key, $p[1])
    if ((Test-Path $file) -and -not $Redo) { $skipped++; continue }
    Write-Host ("  {0}  {1}" -f $key, $p[2])
    $text = if ($model -eq 'eleven_v3') { $p[3] } else { ($p[3] -replace '\[[^\]]*\]\s*', '').Trim() }  # only v3 acts out the tags
    try { $pcm = Say $vid $text $model }
    catch {
      try { $pcm = Say $vid (($p[3] -replace '\[[^\]]*\]\s*', '').Trim()) 'eleven_multilingual_v2'; $model = 'eleven_multilingual_v2' }
      catch { Write-Host "    failed: $($_.Exception.Message)"; $failed++; continue }
    }
    Wav $pcm $file 24000; $made++
  }
}
$vodka = Join-Path $env:LOCALAPPDATA 'VODKA\mods'
if (Test-Path $vodka) { New-Item -ItemType Directory -Force -Path (Join-Path $vodka 'plug_lines') | Out-Null; Copy-Item (Join-Path $out '*.wav') (Join-Path $vodka 'plug_lines') -Force }
Write-Host ""
Write-Host "Recorded $made, already there $skipped, failed $failed. Copied to VODKA too: $([bool](Test-Path $vodka))"
if ($failed -gt 0) { Write-Host "Failures: check the API key and the voice IDs in plug_eleven.ini." }
