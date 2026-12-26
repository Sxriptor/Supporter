# Online test on one PC: a host, a guest who comes in late, and a host who goes away before the guest does.
param([string]$Name='net', [string]$HostArgs='', [string]$GuestArgs='', [int]$Late=12, [int]$HostFor=50, [int]$After=12)
$exe='C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
function Start-Copy($n,$s) { Start-Process $exe "`"$PSScriptRoot\..\Gunship.uproject`" -game -RenderOffscreen -windowed -ResX=1280 -ResY=720 -nosound -unattended -Tour=$n -abslog=`"$PSScriptRoot\..\Saved\Tour\$n.log`" $s" -PassThru -WindowStyle Hidden }
$h = Start-Copy "${Name}_host" "-Host -AutoStart $HostArgs"
Start-Sleep $Late
$g = Start-Copy "${Name}_guest" "-Join=127.0.0.1 $GuestArgs"
Start-Sleep ($HostFor - $Late)
if (-not $h.HasExited) { Stop-Process -Id $h.Id -Force }
Start-Sleep $After
"guest still running: $(-not $g.HasExited)"
if (-not $g.HasExited) { Stop-Process -Id $g.Id -Force }
foreach ($n in "${Name}_host","${Name}_guest") { "== $n"; Select-String "$PSScriptRoot\..\Saved\Tour\$n.log" -Pattern 'LogGunship|Fatal|Ensure|Assertion|Script Stack' | ForEach-Object { $l=$_.Line -replace '^\[[^\]]*\]\[[^\]]*\]LogGunship: ',''; $l.Substring(0,[Math]::Min(210,$l.Length)) } | Select-Object -Last 34 }
