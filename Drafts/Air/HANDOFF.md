# Gunship aircraft handoff

**For the integration lead | 26 December 2026 | Unreal Engine 5.9**

**Ready for first integration.** The draft covers the Scout helicopter and Kestrel jet as player vehicles, enemies and AI wingmen. The mission stays the same. Protect the squad on its way to pickup. The aircraft use original procedural LowPoly models. No external model downloads are needed.

At handoff, Source/Gunship/Air is absent. The patch matched the output of a fresh generation against the workspace, and its ten file changes were checked in memory. Compilation, gameplay, performance and screenshots are still pending.

## First steps

1. Start at the Gunship project root. Read Docs/AIR.md for the brief and Docs/AIR_HOOKS.md for the exact integration snippets. Coordinate with the other agents before editing shared files or starting a build. The draft agent stays in Drafts/Air and Docs/AIR_HOOKS.md and does not run Git, Unreal or builds.
2. Review Drafts/Air/Air.patch. It adds AirFlight.h, AirFlight.cpp, AirMotion.cpp and AirJet.cpp under Source/Gunship/Air. It also updates SGunshipMenu, SGunshipHud, SkyRig, GunshipHub, UnitForce and MissionDirector. Check for concurrent changes before applying.
3. If the checkout changed, run `node Drafts/Air/prepare.cjs` to preview a fresh diff. The generator reads the nine ordered C++ blocks in Docs/AIR_HOOKS.md. If it reports a mismatch, inspect the affected file and reconcile manually. Preserve other agents' edits.
4. Apply the reviewed unified diff once from the project root with one path component stripped. Alternatively, copy only the four C++ files and make the six manual edits in Docs/AIR_HOOKS.md. Use one route. Keep the patch, generator and this document outside Source.
5. Confirm GUNSHIP_AIR_EVENTS is defined and the wave, kill and cleanup hooks are wired together. Without those hooks both enemies spawn at Playing for testing and air kills only log. Aircraft already receive OnBlast directly. Avoid applying blast damage twice.
6. When the build slot is free, the lead should build the editor target and test in standalone mode. Record the first compiler error or test outcome in Docs/AIR_RESULTS.md with launch flags, logs and capture paths.

## First test runs

Use separate runs. Leave -AutoFire off. Look for LogGunship entries containing Air, including take-off, hit, kill and lost.

| Run | Launch flags | What to verify |
| --- | --- | --- |
| Scout | `-Helicopter -AirBot -Place=outpost -Day -AutoStart -TourEvery=6` | Possession, cockpit HUD, squad tracking, firing and terrain clearance |
| Kestrel | `-Jet -AirBot -WingHelicopter -AutoStart` | Jet passes, helicopter escort, team recognition and scoring |
| Gunship | `-WingJet -AutoStart` | Original gunner HUD, jet escort, enemy helicopter then jet, warning and flare timing |
| Manual | `-Helicopter` then `-Jet` separately | Camera, weapons, handling, restart and return to menu |
| Regression | Default launch with wingman off | Gunner and available squad roles, pickup, mission completion and clean restart |

Capture each cockpit and outside view in daylight. Check thermal visibility from the gunship, HUD overlap, shadows and frame rate with an escort and enemies active. Verify that the original gunship returns after a role change and old aircraft disappear.

## Controls and flight goals

Both aircraft use left mouse for guns, right mouse for rockets, F for flares, V for outside view and N for night vision.

**Scout** uses W/S for forward and back tilt, A/D for bank, Q/E for pedals, Space/Ctrl for climb and descent, and mouse for nose attitude. Hold forward for five seconds, release, then repeat with opposite cyclic to brake. Releasing should level the aircraft while momentum carries it forward. Check that braking feels deliberate and hover is manageable.

**Kestrel** uses W/S for throttle, Shift for boost, A/D for bank, Q/E for assisted turns, Space/Ctrl for pitch, mouse for pitch and roll, and middle mouse for a locked missile. Compare level flight, a sustained bank and a boosted climb from the same speed. Check that turns cost speed and thrust takes time to build.

The handling target is believable weight and inertia with forgiving controls. AirMotion.cpp contains the shared flight integration and rotor movement. AirJet.cpp contains jet handling. Tune after manual flights. Current assists include minimum terrain clearances of 9 m for Scout and 25 m for Kestrel. Landing and building collision are absent.

## Future second pilot

UAirSession currently activates only in standalone mode. AAirFlight owns its camera, weapons and movement. Human and AI pilots supply FAirCommand inputs. The unpossessed friendly is the starting point for a second pilot. Network possession, replication, split-screen and mission support for multiple human aircraft remain untested or unimplemented. Keep the standalone guard until those systems are connected.
