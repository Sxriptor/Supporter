STATUS: READY helicopter, enemy helicopter, player jet, enemy jet, wingman

For the lead, Drafts/Air/Air.patch contains all four C++ files and the six source edits below. Review and apply once from the project root with one path component stripped. To regenerate against a newer checkout use `cmd.exe /c "node Drafts/Air/prepare.cjs > Drafts/Air/Air.patch"` before copying any files. Check the exit code before using the output. The generator prints a diff only and stops on missing anchors or existing aircraft files. Keep the nine cpp blocks below in order.

Manual fallback only — copy just the .cpp and .h files to Source/Gunship/Air and make the edits below. Air session activation is standalone only while replicated possession is pending. Test in standalone mode. No build or Unreal run here. Lead should test possession, restart, weapons, shadows and HUD with
`Tools/tour.ps1 -Runs 'scout|-Helicopter -AirBot -Place=outpost -Day -AutoStart -TourEvery=6'`.
Do not use -AutoFire. Gunship.Air 0 keeps the current role, 1 selects Scout. -Helicopter overrides the menu. The world subsystem switches from the original plane on Briefing and restores it on Menu or Loading.

Scout starts airborne. W/S tilts forward/back, A/D banks, Space/Ctrl changes collective through a climb-rate assist, Q/E pedals, mouse adjusts nose attitude, left fires gun, right fires unguided rockets, V changes camera, N toggles night, F drops flares. Release to level while coasting. Apply opposite cyclic to brake. Guns and pods reload automatically.

## Movement pass

Copy AirMotion.cpp along with both other cpp files and the header. The pilot and AI use the same substepped integration. Scout tilts thrust with the fuselage, damps angular rates and assists vertical speed. Kestrel uses coordinated bank turns, gradual thrust, extra drag under load, reduced authority at low speed and a terrain pull-up assist. This is assisted flight. Terrain floors are 9 m and 25 m respectively, with no landing or building collision model.

Lead test: compare a five-second forward input then release versus actively pitching back. Compare level flight, a sustained turn and a boosted climb at the same starting speed. Check AI passes, low-speed recovery, low-altitude clearance and return turns on all maps. Movement equations checked separately, engine playtest pending.

## Friendly pilot

Gunship.Wingman 0 is solo, 1 adds Scout, 2 adds Kestrel. -WingHelicopter and -WingJet override that choice. Test with the normal gunship and with -Jet -AirBot -WingHelicopter or -Helicopter -AirBot -WingJet. The friendly aircraft blinks once per second. SQUAD indicates relative azimuth and range. AI prioritizes enemy aircraft and checks friendly clearance before firing at ground units. Friendly air kills count for the team. Existing MissionLocal::IsPlayers also treats friendly non-rifle blasts as player fire, including wingman mistakes.

An unpossessed friendly uses Auto. A future controller can Possess the same pawn to supply controls instead. The original mission still tracks one primary plane. No networking or split-screen support. Test AI survival, team identification, air-to-air engagement, shared scoring, role changes and solo play. No runtime testing here.

## Lead edits

In SGunshipHud.cpp change the early return condition to
```cpp
if (Hub->Phase == EMissionPhase::Menu || UGunshipHub::IsOnFoot(Controller)
	|| (Hub->Plane && Hub->Plane->ActorHasTag(TEXT("AirPilot"))))
```
Keep IsOnFoot unchanged. In SkyRig.cpp replace the line const bool bOnFoot = ... with
```cpp
const UGunshipHub* AirHub = UGunshipHub::Get(this);
const bool bOnFoot = UGunshipHub::IsOnFoot(this)
	|| (AirHub && AirHub->Plane && AirHub->Plane->ActorHasTag(TEXT("AirPilot")));
```
This reuses the existing DayCamera bypass. Keep fitting shadows for pilots by changing the if immediately before FitShadows() to `if (!UGunshipHub::IsOnFoot(this))`.

In SGunshipMenu.cpp replace the whole Gunship.Ground ROLE block with
```cpp
if (IConsoleVariable* Air = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Air")))
{
	const bool Foot = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Ground")) != nullptr;
	Choice(TEXT("ROLE"),
		[Settings, Air, Foot]() -> FString
		{
			if (Air->GetInt()) return Air->GetInt()==2 ? TEXT("JET") : TEXT("HELICOPTER");
			return Foot && Settings.IsValid() && Settings->bSquad ? TEXT("SQUAD") : TEXT("GUNNER");
		},
		[Settings, Air, Foot](int32 Dir)
		{
			if (!Settings.IsValid()) return;
			const int32 Count = Foot ? 4 : 3;
			const int32 Old = Air->GetInt() ? Air->GetInt() : Foot && Settings->bSquad ? 3 : 0;
			const int32 Next = (Old + Count + Dir) % Count;
			Settings->bSquad = Next == 3;
			Air->Set(Next == 3 ? 0 : Next, ECVF_SetByCode);
		});
}
```
For a wingman row add this next to ROLE:
```cpp
if (IConsoleVariable* Wing = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Wingman")))
{
	Choice(TEXT("WINGMAN"),
		[Wing]() -> FString { return Wing->GetInt()==2 ? TEXT("JET") : Wing->GetInt()==1 ? TEXT("HELICOPTER") : TEXT("OFF"); },
		[Wing](int32 Dir) { Wing->Set((Wing->GetInt()+Dir+3)%3, ECVF_SetByCode); });
}
```
Keep the existing start-time Ground setting. Jet slot is active. Do not combine command-line roles.

## Kestrel
Gunship.Air 2 or -Jet. W/S throttle, Shift boost, A/D bank and turn, Space/Ctrl pitch, mouse pitch and roll, Q/E turn through bank, middle button fires on LOCK. Gun, rockets, flares and views as Scout. Automatic rearm, speed floor and return turn. Test -Jet -AirBot -AutoStart and manual missile tracking. Untested.

## Enemy aircraft

Hostile Scout alternates a telegraphed squad attack and a flare-defeatable attack on the aircraft. Its visibility box intercepts shell sweeps. Damage uses distance to the oriented hull, including direct hits at the surface. Ground player traces should call TakeDamage on the hit actor. Pickup remains separate. No changes to shells, pickup or ground counts. OnBlast is already broadcast to aircraft independently of UnitForce, so do not apply it twice.

Without the following edits a hostile Scout and Kestrel appear at Playing for standalone testing and air kills only log. Apply all of these together to connect mission waves, cleanup and score.

In Shared/GunshipHub.h before UCLASS():
```cpp
#define GUNSHIP_AIR_EVENTS 1
DECLARE_MULTICAST_DELEGATE_OneParam(FOnAirWave, int32);
DECLARE_MULTICAST_DELEGATE_OneParam(FOnAirKill, bool);
```
In its public event list:
```cpp
FOnAirWave OnAirWave;
FOnAirKill OnAirKill;
FOnHubEvent OnClearAir;
```
At the start of AUnitForce::ClearAll():
```cpp
if (UGunshipHub* AirHub = UGunshipHub::Get(this)) AirHub->OnClearAir.Broadcast();
```
At the start of AMissionDirector::PlanWave:
```cpp
if (UGunshipHub* AirHub = GetHub()) AirHub->OnAirWave.Broadcast(Number);
```
After the HandleKill delegate binding in MissionDirector:
```cpp
Hub->OnAirKill.AddWeakLambda(this, [this](bool bJet)
{
	if (UGunshipHub* AirHub = GetHub())
	{
		++AirHub->VehicleKills;
		AirHub->Score += bJet ? 600 : 400;
		Say(TEXT("kill_vehicle"), 5.f);
	}
});
```
The second wave sends a jet to intercept a friendly aircraft. It warns for four seconds, extends through the pass, then turns back. Test a flare during warning, ignoring a warning, and killing the attacker before impact.

Test the first wave with a gunner, including 25 mm direct hits, splash, flares and a restart. All runtime checks pending.
