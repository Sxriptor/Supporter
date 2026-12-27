# Field Ops | Claude handoff

**Already integrated in the current working tree. Do not reapply FieldOps.patch.** The patch preserves the original standalone draft. Concurrent edits added the mission logic to MissionDirector and connected settings, menu and launch options. Use the live selector or launch options below instead of the archived console variable. The standalone draft passed MSVC /Zs. Build and playtest the integrated version separately.

| Launch option | Contract | What changes |
| --- | --- | --- |
| -FieldOp=0 | Standard | Existing checkpoint waves |
| -FieldOp=1 | Eyes Ahead | Bank four seconds with sensor impact within 18 m of the goal or a conscious ground player within 12 m horizontally. Start during the march. At arrival only 25 seconds remain. A mapped site lets the squad pass straight through. +300 per report. |
| -FieldOp=2 | Dead Air | At arrival an ambient group is requested. Bank 20 seconds with no counted hostiles within 45 m of squad center in a 60 second window. Intruders pause the transmission. +450 per link. |

Both need two successful sites out of three. One miss sends you to the reserve site if needed. Two misses end the mission. Success sends the squad directly to the original helicopter finale. A short route needs at most the available sites. An LZ-only fallback goes straight to extraction. March encounters and the existing zombie flag still apply. Dead Air uses CountNear, which excludes trucks and missile teams. The radio team is the existing squad.

## Playtest before merging

- Check mode 0 first. Then change modes between missions and verify fresh counters and unchanged briefing, scoring and boarding.
- In Eyes Ahead aim away halfway through, reacquire and verify retained progress. Confirm a downed ground player and unattended support plane cannot earn ground-only credit. In air-only play all registered plane views qualify, including bot views. Check server aim against client crosshair.
- Test success/success, miss/success/success and miss/miss. Confirm a relocated goal clears its sample, skipped legs remain navigable and the final wave still triggers. Check a one-site route and an LZ-only route.
- In Dead Air lure one infected across the boundary. Check pause, resume, timeout and squad death. Tune the radius against actual horde density. Existing ambient spawn caps can leave quiet sites.
- Inspect both HUDs at narrow resolutions and a joining client. NetLink already carries objective text and position. Sampling runs at roughly 5 Hz with a 0.4 s hitch cap. Existing radio briefing is generic. The generic mission loss VO may imply squad death on a missed quota.

## Next contracts and shared vehicles

See ROADBOOK.md for the driving prototype, map progression and four additional contracts. These are designs only.

