# Air Ops | Claude handoff

AirOps.patch targets the live FieldOps integration with the three existing menu choices. It adds a fourth choice, AIR OPS. From the project root, check first. Skip application if SampleAirSite already exists.

```powershell
git apply --check --whitespace=error Source/Drafts/AirOps/AirOps.patch
git apply Source/Drafts/AirOps/AirOps.patch
```

Build with the usual UHT/editor workflow. Select GUNNER, HELICOPTER or JET and AIR OPS, or use -FieldOp=3 with a flying role. The draft treats a saved bSquad selection as Escort. Check for stale bSquad when switching from solo to hosting. No new assets, bindings or network messages.

## One shared contract with three flight tasks

Each aircraft can start working during the march. After squad arrival there are 90 seconds to finish. Each successful site earns 500 points. Secure two of three to go straight to extraction. The existing route fallback reduces the quota for short routes. The squad still has to reach each site. Existing ambient enemies, zombie rules and the helicopter finale remain.

| Crew | How to complete a site |
| --- | --- |
| AC-130 | Keep sensor impact within 20 m of the marker for two accumulated seconds in either thermal polarity. Switch to TV or night vision for two more. Changing thermal polarity alone does not confirm it. |
| Helicopter | Hold within 40 m horizontally and 15-65 m above the marker at up to 36 km/h for six seconds. Progress drains at half speed outside the envelope. The winch is a timed pickup abstraction. No cable, passenger or cargo model. |
| Jet | Pass within 140 m horizontally at 50-220 m above the marker. Climb to at least 250 m above it and fly at least 350 m away. Either order for the exit conditions is fine if both are met together. |

Helicopter and jet HUDs show relative turn, horizontal range and height above the site. Height is relative to the marker, so use terrain clearance separately. The director samples player-controlled aircraft roughly five times a second. Each aircraft keeps its own progress. The first complete report wins the site. The shared status shows the leading aircraft's task, which can change or belong to another pilot. For individual prompts later, replicate per-seat progress separately. No real contact identification, physical pickup or image capture is simulated.

## Test pass

- Play all three roles solo. Check that the first site can be finished before arrival and that the secured state survives until arrival. Relocating a stuck goal should discard stale progress.
- Test a helicopter fast crossing, steady hover, drift and recovery. Compare the speed gate against cockpit speed on a client with lag. Test a jet high pass, valid pass, shallow exit and climb. Verify that the second site requires a fresh pass.
- For AC-130 test thermal polarity switching, looking away, returning and confirming. Verify remote sensor aim and vision on the server before relying on guest credit.
- Mix aircraft. One pilot crosses the gate and another climbs out. No credit until the original jet clears both exit thresholds. Check a disconnect, bot wingman, timeout, late join, and a site completed during arrival. Watch for cockpit text clipping.
- Recheck menu wrap, prior modes 0-2, solo ground fallback and a zombie run. Existing generic briefing and loss lines may need replacement.

See FLIGHTBOARD.md for independent mission designs outside the squad route.
