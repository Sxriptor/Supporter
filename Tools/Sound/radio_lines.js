// The words of the radio. Order matters: it is the order they were spoken in the recordings, see radio.js.
// Change a word here and the recording no longer matches: record that voice again.
'use strict';
module.exports = {
	crew: { speaker: 'FIRE CONTROL', voice: 'Jonathan - Calm & Precise Instructor (0F6wBri3KtnolnAMTeIU)', tags: '[calm, focused]', lines: [
		['brief_1', 'Nightjar is on station. A friendly squad is crossing this town on foot. We are their cover.'],
		['brief_2', 'Our people wear a strobe that blinks once a second. If it blinks, do not shoot it.'],
		['brief_3', 'Anyone else with a weapon is a target. Keep the squad alive until the pick-up.'],
		['weapons_free', 'Guns are hot. You are clear to fire.', 'All three guns are yours. Fire when ready.'],
		['kill_1', 'Target down.', 'That one is finished.', 'He is down. Next.'],
		['kill_multi', 'Several down. Nice grouping.', 'That cleared the whole group.', 'Multiple targets down.'],
		['kill_vehicle', 'Vehicle destroyed.', 'It is burning. That vehicle is done.'],
		['good_hit', 'Good effect.', 'On target. Keep it there.'],
		['miss', 'No effect. Adjust your aim.', 'That missed. Try again.'],
		['danger_close', 'Careful. Friendlies are right next to that.', 'That is very near our people. Small gun only.'],
		['friendly_hit', '[urgent] Check fire, check fire! That was one of ours!', '[urgent] Stop shooting! You are hitting friendlies!'],
		['reload_105', '[calm, focused] One-oh-five is loading.', 'Big gun is reloading. Stand by.'],
		['gun_25', 'Twenty-five is up.', 'Switching to the twenty-five.'],
		['gun_40', 'Forty is up.', 'Switching to the forty.'],
		['gun_105', 'One-oh-five is up.', 'Howitzer selected.'],
		['missile_warning', '[urgent] Missile launch! Flares, flares!', '[urgent] Missile in the air! Drop flares now!'],
		['missile_defeated', '[relieved] It went for the flares. We are clear.', '[calm, focused] It lost us. Back to work.'],
		['plane_hit', '[urgent] We are hit! Still flying, but we cannot take many of those!', '[urgent] That one got us! She is holding together!'],
		['vision_night', '[calm, focused] Night vision on.'],
		['vision_thermal', 'Thermal on.'],
		['idle_1', 'Check the rooftops and the side streets.', 'Quiet for now. Keep looking.', 'Watch the roads. They will bring trucks.']
	] },
	squad: { speaker: 'BADGER', voice: 'Jacob L. - Military & Tactical Commander (qQ6yw8h6WDUGtFoZPHRq)', tags: '[breathless]', lines: [
		['squad_moving', 'Badger is moving. Keep an eye on us.', 'We are up and heading for the next point.'],
		['squad_contact', '[shouting] Contact! They are shooting at us!', '[shouting] Taking fire! Taking fire!', '[shouting] Enemy to our front! We need some help here!'],
		['squad_pinned', '[shouting] We are pinned down! We cannot move until you clear them!', '[shouting] We are stuck behind this wall! Get them off us!'],
		['squad_vehicle', '[shouting] Vehicle coming our way! Take it out!', '[shouting] They have a truck! Stop it before it gets here!'],
		['squad_armor', '[shouting] Armor! We have nothing that can stop that!', '[shouting] Heavy armor on the road! Use something big!'],
		['squad_checkpoint', '[breathless] Checkpoint reached. Catching our breath.', 'We made it to the checkpoint. Thanks, Nightjar.'],
		['squad_lz', 'We are at the landing zone. Send in our ride.', 'Landing zone in sight. Cover us while we wait.'],
		['squad_man_down', '[shouting] Man down! We lost one!', '[shouting] One of my people is down!'],
		['squad_thanks', '[relieved] Nice shooting, Nightjar. We owe you.', '[relieved] That did it. Thank you up there.'],
		['squad_aboard', '[shouting] Everybody is in! Get us out of here!']
	] },
	pilot: { speaker: 'FERRY ONE', voice: 'David - Airline Captain (EaCGZNIZYoLgxVzmLOPI)', tags: '[calm]', lines: [
		['helo_inbound', 'Ferry One is inbound. Please keep the area clear.', 'Nightjar, this is Ferry One, on the way to the landing zone.'],
		['helo_landing', 'Ferry One is on the ground. Load up, quickly.', 'Wheels down. Bring them in.'],
		['helo_leaving', 'Ferry One is lifting off. Everyone is on board.', 'We are away. Thanks for the cover, Nightjar.']
	] },
	control: { speaker: 'LANTERN', voice: 'Calista - Calm Audiobook Narrator (0hCAMhPPlNpvPvVya9c4)', tags: '[serious, professional]', lines: [
		['mission_won', 'All units, Lantern. The squad is out and safe. Good work, Nightjar.', 'Lantern to Nightjar. Pick-up confirmed. Bring her home.'],
		['mission_lost', 'Nightjar, Lantern. We have lost contact with the squad. Return to base.', 'All units, Lantern. The mission is over. Come home.'],
		['mission_lost_friendly_fire', 'Nightjar, cease fire. You have hit our own people. Your guns are locked. Return to base.']
	] }
};
