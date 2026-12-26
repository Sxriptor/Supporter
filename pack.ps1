# Makes the standalone game in Saved\Build\Windows. Run Gunship.exe there. -To another folder if that one is being played.
param([string]$To = "$PSScriptRoot\Saved\Build")
$project = "$PSScriptRoot\Gunship.uproject"
& 'C:\Program Files\Epic Games\UE_5.9\Engine\Build\BatchFiles\RunUAT.bat' BuildCookRun "-project=$project" -noP4 -platform=Win64 -clientconfig=Development -build -cook -map=/Engine/Maps/Entry -stage -pak -iostore -prereqs -archive "-archivedirectory=$To" -unattended -utf8output
exit $LASTEXITCODE
