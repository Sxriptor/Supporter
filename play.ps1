# Usage: .\play.ps1 [any game switches]    Runs the game from the editor build, without packaging
param([Parameter(ValueFromRemainingArguments=$true)][string[]]$Switches)
& 'C:\Program Files\Epic Games\UE_5.9\Engine\Binaries\Win64\UnrealEditor.exe' "$PSScriptRoot\Gunship.uproject" -game -windowed -ResX=1280 -ResY=720 @Switches | Out-Null
