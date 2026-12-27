# Roadbook | proposed missions

## First playable drive | Wrong Turn

Two friends steal a radio van and have to get a recording out of town. The driver sees the road, compass and fuel gauge. The navigator has a folded street map with a grease-pencil route and receives breaking reports. Put the first fork within sight of spawn. Give every fork a landmark visible from the cab and named on the map.

> "Left at the burning bus. Wait, the underpass is flooded. Keep going to the water tower. Take the alley after it."

At the fork, reveal one blocked link only to the navigator by radio. The driver can see the obstruction once close. A wrong turn costs a reverse under pressure or a longer loop, never an invisible fail gate. A navigator ping places a temporary bearing on the dash. Solo gets automatic callouts and the same map when stopped. Finish when the recording reaches a getaway vehicle. If the van dies, carry the recording on foot. No helicopter defense.

Prototype on two connected loops in one town, with a fixed departure and two possible exits. Validate that deleting either blocked link leaves a driveable route from spawn to exit. Use authored road widths and turn clearance. The existing pedestrian route check alone cannot guarantee a van fits. Time the first run with two players, then swap seats and randomize the closure. Expand to a second district only once the route still feels interesting on a repeat run.

## Three more ways to use the same roads

**Last Bus** | Rescue. Three calls overlap. One family is easy to reach, another knows a shortcut, a third has the only mechanic. Two spare seats force a decision. Deliver survivors to safety to free seats, then choose whether to go back before the evacuation window closes. Scale spare seats independently of human player count. Score rescues, never kills.

**Dinner Bell** | Infected diversion. One crew runs a siren van while an AI ambulance crosses town. Sound attracts infected and drains the battery. A passenger watches the ambulance through the helmet feed and calls when to cut the siren or circle back. Award success when the ambulance escapes. Requires a temporary noise lure in infected targeting and an ambulance escort assignment for the feed.

**Carbon Copy** | Mobile reconnaissance. Follow a suspected courier through traffic. At each handoff, identify the next vehicle by a detail the passenger can see, such as a missing tailgate. Get too close and the courier bolts. Lose sight and the last confirmed street stays on the map. Photograph the final depot and break contact. Destroying the courier loses the lead. Requires neutral traffic, tracking and photo validation.

## Implementation order

1. GroundGame currently possesses a body through the first controller. Assign a distinct living squad body per controller on the server first. Keep each player's ground pawn and helmet identity while riding. Start with four humans total. For a host plus four friends use a five-seat variant. Preserve AI squadmates with enough transport or an explicit second team.
2. Build a separate driveable pawn. VehicleUnit has AI orders and numeric truck riders. Reuse its art, wheel effects and surface response where practical. Test steering return, braking, low-speed reverse, curb impacts, suspension and camera stability on one block before networking.
3. Have each player's owned controller request a seat by vehicle and index. Server checks distance, life state and vacancy, fills one seat atomically and replicates occupants. Only the current driver supplies movement input. Keep the map and radio with the navigator. Rear seats handle spotting and repairs while stopped. Allow seat swaps at rest and clear stale inputs on driver loss.
4. Test simultaneous entry, driver disconnect at speed, passenger death, late join, rollover, blocked doors and destroyed vehicle. Brake on driver loss. Sweep for safe exits on both sides. Verify no duplicate bodies, free seats after disconnect, helmet continuity, and matching vehicle position under simulated latency.
5. For longer runs stream adjoining town sections ahead of the vehicle. Keep a coarse road graph resident. Measure driving speed against loading time and check aircraft sightlines, squad pathing and spawn budgets before extending mission distances.
