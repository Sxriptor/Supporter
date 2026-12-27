# Finding a draft voice recording

Search [Recording-Plan.csv](../Drafts/Recording-Plan.csv) for the WAV filename without `.wav`. Each row identifies one take. To find the audio from a row, open [Drafts/WAV](../Drafts/WAV/) and append `.wav` to the `Filename` value.

| Column | Meaning |
|---|---|
| Role, Usage | Who speaks and whether the clip is a system alert, radio call, local line or vocal effect |
| VoiceID | ElevenLabs voice assigned in [cast.csv](../Drafts/cast.csv) |
| Cue, Take | Intended game event and variant number |
| Words, EnglishMeaning | Script and English gloss where provided |
| Language, VoiceLanguage | Script language and language selected for synthesis |
| Delivery | Performance direction |

## Aircraft notifications

Filter **Role = System**. Anna Kim (`uyVNoMrnUku1dZyVEXwD`) voices both System and Commander. The system lines use English text with Korean selected for synthesis. The pilot shares some cues, so a cue or voice ID alone cannot identify the aircraft announcements.

| Announcement | WAV |
|---|---|
| Missile incoming! | [vo_missile_warning_3.wav](../Drafts/WAV/vo_missile_warning_3.wav) |
| Missile launch detected. | [vo_missile_warning_4.wav](../Drafts/WAV/vo_missile_warning_4.wav) |
| Deploy flares. | [vo_missile_warning_5.wav](../Drafts/WAV/vo_missile_warning_5.wav) |
| Missile evaded. | [vo_missile_defeated_3.wav](../Drafts/WAV/vo_missile_defeated_3.wav) |
| Threat cleared. | [vo_missile_defeated_4.wav](../Drafts/WAV/vo_missile_defeated_4.wav) |
| Damage detected. | [vo_plane_hit_3.wav](../Drafts/WAV/vo_plane_hit_3.wav) |
| Night vision enabled. | [vo_vision_night_2.wav](../Drafts/WAV/vo_vision_night_2.wav) |
| Thermal imaging enabled. | [vo_vision_thermal_2.wav](../Drafts/WAV/vo_vision_thermal_2.wav) |

This index describes the draft recordings. Unreal still uses the existing [radio catalog](RADIO.md). See [recording notes](../Drafts/Recording-Notes.md) before editing the draft plan.
