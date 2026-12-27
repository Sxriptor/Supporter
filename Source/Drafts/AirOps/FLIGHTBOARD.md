# Flight board | six standalone missions for future implementation

These are proposals. AirOps.patch implements the shared contract described in HANDOFF.md only. Each mission below has its own ending. For standalone work, separate squad-specific CheckEnd and WatchPlane assumptions from aircraft loss and contract failure before reusing the director.

## AC-130

### Lights Out
The power fails halfway through an evacuation. Three rooftops are blinking. Only one has the stranded crew. Listen to the radio for a randomized rhythm, search in night vision and match the group in thermal. Hold aim through a complete matching cycle to dispatch a rescue helicopter. The first incorrect call costs time and reveals a second clue. Once the crew boards, keep the pickup alive until it crosses town limits. Score remaining time and clean identification.

Start with three accessible courtyards, the existing pickup actor and timed strobe components. Add a visual rhythm strip for players without audio. In co-op a helicopter player can perform the pickup, with AI fallback on disconnect.

### The Long Exposure
A civilian convoy breaks apart in heavy traffic. A radio operator in one vehicle calls turns and landmarks. Follow the correct vehicle through two underpasses without a permanent target marker. A lost track triggers a delayed street report. At the destination identify the safe house by watching which door the passenger enters. End on a correct photo. A shot into the convoy fails the contract.

Use authored vehicle splines and existing street names. Score unbroken observation time. Randomize the vehicle, turns and destination together so every clue stays true.

## Helicopter

### One Seat Left
Two flood islands, three stranded groups, a closing weather window. The last seat can carry a medic who stabilizes the second group or a mechanic who reopens a nearer landing pad. Choose the first pickup, then commit to the consequences. Deliver people to the hospital before the final siren. A partial rescue counts, with a full rescue earning the best debrief.

Extend the hover gate with a passenger manifest, visibly occupied seats and a hospital unload zone. Start with dry elevated courtyards and simulated road closures. Water simulation is optional.

### Dead Battery
In a zombie blackout, carry a generator under the helicopter to a clinic. High acceleration makes it swing. Lower it into a lit courtyard while a friend in the gunship calls drift and watches the entrances. If it lands outside, a ground crew can drag it the last few meters while exposed. Win when the clinic lights return.

Prototype a damped pendulum and cable length, then add load collision. Give solo pilots a downward camera and a projected drop circle. Score load condition and recovery time.

## Jets

### False Alarm
Three radar tracks appear during a storm. One is a friendly flight with a dead transponder. Fly close enough to read its markings, then rock the wings to guide it toward a safe corridor. A hostile aircraft arrives during the escort. Decide who stays with the lost pilot and who intercepts. Win when the friendly crosses the boundary alive. Firing on it voids the mission.

Start with one neutral flight path and the existing hostile air opponent. Use a timed proximity and viewing-angle check for identification. Provide a button alternative to the wing-rock gesture. Solo gets an AI escort after identification.

### Last Light
Photograph a moving storm front before sunset. Three survey strips are available, but the light will only last for two. The short strip has rough air. The long one requires a clean turn around a ridge. Choose the order, line up the aircraft and keep the wings level through each exposure. Bring the film back across the home gate. No combat or ground squad required.

Use paired gates with an ordered crossing test, roll threshold and a shared daylight clock. Bank completed strips so a bad run costs only time. In co-op each jet can take a different strip, but each must bring its own recording home.
