# Squad helmet preview for Claude

Everything is in SquadHelmet.patch. Apply once from the project root when ready. The draft has no active module files.

```powershell
git apply --check --whitespace=error Source/Drafts/SquadHelmet/SquadHelmet.patch
git apply Source/Drafts/SquadHelmet/SquadHelmet.patch
```

If the check fails, merge the affected hunks into your current work. Preserve any newer co-op ownership model. Run your usual full editor build with UHT because GroundPawn.h adds a replicated property. Include the new untracked Source/Gunship/Mission/SquadHelmet.inl when staging. No asset imports, new modules or input settings are needed.

## Behavior

During Playing, [ opens left and ] opens right. Press the same key to close or the opposite key to move the same feed. The local controller owns one noninteractive Slate overlay at layer 15 and destroys it on phase exit or EndPlay. The menu suppresses capture when ticking. A paused standalone world may freeze the view behind the menu.

Mission/SquadHelmet.inl renders a local 512 x 288 color capture at up to 24 Hz with 99 degree horizontal FOV, mild vignette and no sensor post-process material or motion blur. It uses the existing lighting and low-poly meshes. Units/SoldierUnit supplies the animated head position, restrained roll and launcher pitch. The feed hides its wearer and the viewer pawn from the capture only. No video network traffic.

The candidate pool is the force's friendly soldiers. Exclude self, dead, retired, hidden, indoor and boarded units. Prefer another human over AI, retain the current wearer within that tier and choose uniformly among ties on acquisition. No eligible wearer blanks the image and retries every quarter second. Ground players use replicated aim and standing/crouched eye height, so the remote view approximates the player's view without local weapon effects.

## Co-op dependency

Ground/GroundGame.cpp currently starts one ground player via GetFirstPlayerController. This patch does not change spawning, possession or authority. GroundPawn::Become sets a separate replicated weak HelmetLink on authority so observers can match a remote pawn with PlayerState to its friendly soldier. Ensure the server calls Become on each assignment and replacement, and both actors are replicated and relevant to observers. If your co-op branch already replicates the assignment, use that in HelmetUnit and drop the duplicate link. A friend means another human in the same friendly squad. Aircrew do not qualify. If multiple friendly squads are introduced, filter by squad ID too.

## Checks after integration

- Solo air and ground. Try [ [ ] [ ] ] and verify open, close, open, move, move, close. Keep flying or firing throughout. Confirm no self feed.
- Follow a runner through crouch and dive. Inspect walls, exposure at night, HUD overlap at 720p and ultrawide, and aircraft occlusion. Tune eye offset in HelmetPose and panel size in Resize after visual review.
- Kill or extract the wearer. Expect a cut at the next capture and no stale image when all are gone. Spawn a replacement and check recovery.
- With two networked ground roles, check host and client. Join while AI is displayed, turn and crouch, die, take another body, then disconnect. Verify player priority, fallback and reacquisition.
- Pause, resume, restart and travel. Check for duplicate overlays and profile GPU cost open vs closed. Check both bracket keys on target keyboard layouts.

Draft validation used git apply --check and MSVC /Zs with UE 5.9 editor include settings and existing generated headers. UHT regeneration, linking, PIE, multiplayer and visual/performance checks remain for the main build.
