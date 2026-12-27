# Draft voice recordings

Use the [voice lookup guide](../Docs/VOICE-MAP.md) for direct links to all eight aircraft announcements. In [Recording-Plan.csv](Recording-Plan.csv), filter `Role` to `System` to isolate them. Anna Kim also voices Commander, and Pilot shares warning cues.

For any file in [WAV](WAV/), search the CSV's `Filename` column without the extension. For example, `vo_missile_warning_3` identifies [Missile incoming!](WAV/vo_missile_warning_3.wav). The row includes the ElevenLabs voice ID, cue, take, text and language settings. Unreal does not load this draft CSV.

## Updating the plan

Run `py Drafts/recording_plan.py` from the project root after editing. It replaces Recording-Plan.csv only. Keep the original 65 lines in Nightjar-Voice-Lines.csv and append new takes to extra-lines.txt so existing take numbers stay stable.

Add a row to cast.csv with a unique role name, ElevenLabs voice ID, gender and language. Add matching lines in extra-lines.txt. Reuse a cue to add alternative takes, or give a new event its own cue. Adding another ID under an existing role redistributes that role's takes, so use unique names to preserve existing assignments.

Example for another Arabic lookout

`Lookout Two|enemy_ar_air|frightened|فوقنا!=Above us!`

For recording, audition each voice first. Read only Words. Blank Words indicate a nonverbal performance described in Delivery. Arabic uses colloquial Levantine wording. Chinese uses Mandarin. Review pronunciation before batching.

Playback suggestions for future integration

- Pick one take per event. A direct squad call and its radio relay convey the same news. Avoid playing both.
- Give missile and friendly fire warnings priority. Skip routine hit confirmations during urgent calls. Leave quiet stretches between kills.
- Keep each enemy's voice consistent for its lifetime. Use nearby spatial audio for shouts and cries. Reserve ground dialogue for a ground listener or a deliberate monitoring feed.
- The draft has no live playback hooks. Several names overlap shipped audio. Render to a separate staging folder before replacing anything.
