# Usage: .\build.ps1 [Editor|Game]   Editor builds need the Unreal editor closed.
param([ValidateSet('Editor','Game')][string]$Kind = 'Editor')
$target = if ($Kind -eq 'Editor') { 'GunshipEditor' } else { 'Gunship' }
& 'C:\Program Files\Epic Games\UE_5.9\Engine\Build\BatchFiles\Build.bat' $target Win64 Development "-Project=$PSScriptRoot\Gunship.uproject" -WaitMutex -MaxParallelActions=5
exit $LASTEXITCODE

