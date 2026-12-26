# Runs several test tours at once. Each item: "name|switches". Pictures end up in Saved/Tour, the summary on screen.
param([string[]]$Runs, [int]$Limit = 240)
$exe='C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$jobs = foreach ($r in $Runs) { $n,$s = $r -split '\|',2; $a = "`"$PSScriptRoot\..\Gunship.uproject`" -game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -nosound -unattended -Tour=$n -abslog=`"$PSScriptRoot\..\Saved\Tour\$n.log`" $s"
  [pscustomobject]@{Name=$n; P=(Start-Process $exe $a -PassThru -WindowStyle Hidden)} }
$end=(Get-Date).AddSeconds($Limit)
foreach ($j in $jobs) { $left=[int][Math]::Max(1,($end-(Get-Date)).TotalMilliseconds); if (-not $j.P.WaitForExit($left)) { "$($j.Name): stopped after the time limit"; Stop-Process -Id $j.P.Id -Force } }
foreach ($j in $jobs) { "== $($j.Name)"; Select-String -Path "$PSScriptRoot\..\Saved\Tour\$($j.Name).log" -Pattern 'LogGunship|Fatal|Ensure|Assertion|Script Stack' | ForEach-Object { $l=$_.Line -replace '^\[[^\]]*\]\[[^\]]*\]',''; $l.Substring(0,[Math]::Min(230,$l.Length)) } | Select-Object -Last 45 }
