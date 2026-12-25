param([switch]$PrepareOnly)
$ErrorActionPreference='Stop'
[Console]::OutputEncoding=[Text.UTF8Encoding]::new($false)
Set-Location $PSScriptRoot
$q=$env:VCTAS_SEARCH_JOB|ConvertFrom-Json
$src=[IO.Path]::GetDirectoryName($q.movie)
$name=[IO.Path]::GetFileName($q.movie)
if($name -notin 'movie.vctas','branch.vctas'){throw 'Invalid take'}
$model=[int]$q.model
$start=[int]$q.start
$end=[int]$q.end
$lo=[int]$q.lo
$hi=[int]$q.hi
$origin=$start-1
$reader=[IO.BinaryReader]::new([IO.File]::OpenRead($q.movie))
try{$reader.BaseStream.Position=120;$frames=$reader.ReadInt64()}finally{$reader.Dispose()}
$target=[int][Math]::Min([long]$frames,[long]($hi+10))
if($model -lt 130 -or $model -gt 236 -or $start -lt 2 -or $end -lt $start -or $end -ge $hi -or $lo -lt $start -or $lo -gt $hi -or $hi -gt $target -or $target -gt 99999 -or $target-$origin -gt 1000 -or ($q.toward -and $hi+10 -gt $target)){throw 'Invalid search bounds'}
if(Get-Process gta-vc -ErrorAction SilentlyContinue){throw 'Close Vice City before searching'}
$provider=Join-Path $PSScriptRoot 'build\vehicle-lab\savestate.dll'
if((Get-FileHash -LiteralPath $provider).Hash -notin '8B82D76E2B4C2F718DCC61C170973D9CE23CBAE293383812A4ADE777C99255A4','9B8C054EFF727C81B9D6F9CC284A85395D8A8B322B6C9576F2608E6EAEC375C7'){throw 'Background loader changed'}
function StageVehicle($candidate){
 $r=.\launch-jp.ps1 -PrepareOnly -GameDirectory $q.game -SavestateDirectory $q.provider -TrafficMonitor -FromRun $src -Movie $name -FromFrameZero -Retake -MissionAudioClock -BatchFrames 1000 -PreviewFrame $target -AllowUserSettingsChange:([bool]$q.settings) -VirtualizedLoader -DiskCheckpointLoads -PreviewWithoutFade:([bool]$q.fade)
 $p=$r.RunDirectory
 if(!$p){throw 'No staged folder'}
 Copy-Item -LiteralPath $provider -Destination "$p\savestate.dll"
 if($candidate){Copy-Item -LiteralPath $candidate -Destination "$p\movie-input.vctas"}
 $m=Get-Content -LiteralPath "$p\manifest.json" -Raw|ConvertFrom-Json
 $m.SavestateFiles.'savestate.dll'=(Get-FileHash -LiteralPath "$p\savestate.dll").Hash
 $m.MovieSHA256=(Get-FileHash -LiteralPath "$p\movie-input.vctas").Hash
 $m|ConvertTo-Json -Depth 15|Set-Content -LiteralPath "$p\manifest.json" -Encoding utf8
 Set-Content -LiteralPath "$p\target-model.txt" -Value $model -Encoding ascii
 return $p
}
$budget=[int]$q.budget
$depth=[int]$q.depth
if($budget -lt 1 -or $budget -gt 2000 -or $depth -lt 1 -or $depth -gt 4){throw 'Invalid search limits'}
$dir=StageVehicle $null
"RUN $dir"
"TOTAL $budget"
$header="$origin $end $lo $hi $([int]$q.toward) $([int]$q.car) $budget $depth"
$header|Set-Content -LiteralPath "$dir\vehicle-scan.txt" -Encoding ascii
if($PrepareOnly){return}
& {
 .\tree-test.ps1 -RunDirectory $dir -Target $target -BackgroundVerify
 $finish=Select-String -Path "$dir\control*.log" -Pattern '^PCJ FINISH '|Select-Object -Last 1
 if(!$finish){throw "Replay or checkpoint failed. Check $dir"}
 $rows=@(Import-Csv -LiteralPath "$dir\keys.csv")
 "STATS $($rows.Count-2) $($rows[-1].duplicates)"
 if($finish.Line -match '^PCJ FINISH exhausted'){
  if(@(Import-Csv -LiteralPath "$dir\keys.csv").Count -le 2){throw 'No compatible input trials. Check Driving mode, existing mouse input and frame range.'}
  'NOHIT';return
 }
 if($finish.Line -notmatch '^PCJ FINISH hit=(\d+) trial=(\d+)'){throw 'Invalid result'}
 $at=[int]$Matches[1];$n=[int]$Matches[2]
 $rows=@(Import-Csv -LiteralPath "$dir\keys.csv")
 $winner=$rows|Where-Object {[int]$_.trial -eq $n}|Select-Object -First 1
 if(!$winner -or [int]$winner.spawnFrame -ne $at){throw 'Missing result row'}
  $ticks=@(Select-String -Path "$dir\control*.log" -Pattern '^TREE firstTick=(\d+)')
  $hitTick=Select-String -Path "$dir\control*.log" -Pattern '^TREE hitTick=(\d+)'|Select-Object -Last 1
  if(!$hitTick -or $ticks.Count -ne $rows.Count){throw 'Missing trial timers'}
  $firstTick=[int]$ticks[-1].Matches[0].Groups[1].Value
  $tick=[int]$hitTick.Matches[0].Groups[1].Value
 $segments=0
 $segment=[Collections.Generic.List[string]]::new()
 $marker="^frame (?:$start|1) timer=$firstTick "
 foreach($line in [IO.File]::ReadLines("$dir\traffic.log")){
  if($line -match $marker){$segments++;$segment.Clear();$offset=0;$found=0}
  if($segments -and $line -match '^frame \d+ timer=(\d+) '){$offset++;if([int]$Matches[1] -eq $tick){$found=$origin+$offset}}
  if($line -match "^add timer=$tick .* model=$model |^bike-(?:track|heading) timer="){$segment.Add($line)}
 }
 if($found -ne $at -or $segments -ne $rows.Count){throw 'Traffic log incomplete'}
 $adds=@($segment|Where-Object {$_ -match "^add timer=$tick .* model=$model "})
 if(!$adds.Count){throw 'No matching insertion'}
 $events=@($segment|Where-Object {$_ -match '^bike-(?:track|heading) timer=(\d+) ' -and [int]$Matches[1] -ge $tick -and [int]$Matches[1] -le $tick+10})
 if($q.toward -and $events.Count -lt 12){throw 'Missing direction trace'}
 "VERIFY $at"
 $candidate="$dir\vehicle-candidate.vctas"
 if(Test-Path -LiteralPath "$dir\search.cancel"){throw "Search cancelled"}
 $verify=StageVehicle $candidate
 "RUN $verify"
 .\tree-test.ps1 -RunDirectory $verify -Target $target -BackgroundVerify
 if((Get-FileHash -LiteralPath $candidate).Hash -ne (Get-FileHash -LiteralPath "$verify\movie-input.vctas").Hash){throw 'Movie differs'}
 if(!(Select-String -Path "$verify\control*.log" -Pattern "^movie verification: $target frames match$" -Quiet)){throw 'Frame mismatch'}
 $required=[Collections.Generic.HashSet[string]]::new()
 foreach($line in ($adds+$events)){[void]$required.Add($line)}
 foreach($line in [IO.File]::ReadLines("$verify\traffic.log")){[void]$required.Remove($line)}
 if($required.Count){throw 'Vehicle trace mismatch'}
 $label="Model $model - frame $at - "+[IO.Path]::GetFileName($dir).Substring(3,6)
 Set-Content -LiteralPath "$dir\movie.name.txt" -Value $label -Encoding utf8
 @("Source $($q.movie)","Camera $($winner.sequence) / $($rows.Count-2) trials / $($winner.duplicates) duplicate outcomes","Search $header","Verified through $target in $verify")+$adds|Set-Content -LiteralPath "$dir\movie.notes.txt" -Encoding utf8
 Copy-Item -LiteralPath $candidate -Destination "$dir\movie.vctas" -ErrorAction Stop
 "WIN $at $($winner.key) $($winner.start) $($winner.amount) $dir"
}
