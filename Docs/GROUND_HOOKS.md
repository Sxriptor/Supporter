# Putting the ground player into the game

Everything is in `Source/Gunship/Ground/`. It includes only `Shared/` (and `Gunship.h`), and no other folder includes it.
Without the role it does nothing, so the gunner's game stays as it is. Only hook 1 is needed; the others make it nicer.

Try it: `.\play.ps1 -Ground -AutoStart -Place=outpost -Day`

## How it works
- `UGroundGame` (world subsystem) sleeps until the role is chosen and the squad exists, then sets everything up. Nobody has to spawn it.
- `AGroundPawn` is the player. It borrows one of the six squad members: that unit is hidden, carried along and takes the hits, so enemies,
  mission, loss rule and pick-up need no change. When it dies the player goes on as the nearest living one.
- `AGroundGunner` takes the plane's place in `Hub->Plane` and passes everything on to the real plane. It fires the strikes the player marks,
  covers the squad and drops flares.
- `AGroundProps` puts cover along the way.

## Hook 1, needed: bullets hurt units (Units/GroundUnit.h and .cpp)
Without it the rifle fires but does no damage, and the log says so. In the class, below `Hurt`:

	/** A bullet from a player on the ground. */
	virtual float TakeDamage(float Damage, const FDamageEvent& Event, AController* By, AActor* Causer) override;

In the .cpp:

	float AGroundUnit::TakeDamage(float Damage, const FDamageEvent& Event, AController* By, AActor* Causer)
	{
		FBlast Cause;
		Cause.Location = GetChest();
		Cause.Radius = 1.f;
		Cause.Damage = Damage;
		Cause.Weapon = EGunWeapon::Ground;
		Cause.Team = ETeam::Friendly;
		Hurt(Damage, Cause);
		return Damage;
	}

## Hook 2: choosing the role in the menu (UI/SGunshipMenu)
Before the mission starts, 1 for the squad and 0 for the gunner. It stays set until it is changed, so set it both ways:

	if (IConsoleVariable* Role = IConsoleManager::Get().FindConsoleVariable(TEXT("Gunship.Ground")))
	{
		Role->Set(bSquad ? 1 : 0, ECVF_SetByCode);
	}

`GunshipSettings` can hold the choice as well if it should be saved. `GunshipGameMode` needs no change.

## Hook 3: sound (Audio/SoundDirector)
- `PlaneLoop` and `WindLoop` are the inside of the plane. Make them much quieter if the player's pawn is not an `APlaneBase`.
- `PlayFromGround` delays sounds by the way to the plane. For a player on the ground use the way to the camera.
  Loudness is right already: the gunner reports the player's place as `Aim`.

## Hook 4: things Ground/ does from outside that would be cleaner inside
- `Look/SkyRig::FitShadows`: Ground sets the shadow distance to 140 m with 3 cascades each time the sky changes it. Skip it for such a pawn.
- `Look/SkyRig::ApplyVision`: Ground turns off the TV picture through the viewport's show flags. **That does nothing in a Shipping build.**
  Skip `Add(DayCamera)` if the player's pawn is not an `APlaneBase`.
- `UI/SGunshipHud::OnPaint`: Ground finds this widget by its type name and hides it. Better: draw nothing if the pawn is not an `APlaneBase`.

## Hook 5: score (Mission/MissionDirector::HandleKill)
Rifle kills count as nobody's (`Weapon == Ground`), so they give no score. They are only on the ground HUD.

## Keys
WASD, Shift runs, Ctrl or C crouches, Space jumps, left button fires, right button aims, R reloads, N night vision,
1 2 3 or wheel choose the plane's gun, F marks the target. Esc, P as before.

## For tests
`-Ground` chooses the role, `-GroundBot` lets the player walk, aim, shoot and call strikes by itself. Do not add `-AutoFire`: then two gunners shoot.

	Tools/tour.ps1 -Runs 'ground|-Place=outpost -Day -AutoStart -Ground -GroundBot -TourEvery=8'
