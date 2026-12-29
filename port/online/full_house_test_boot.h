/* port: who kills its own team is put out of the game, in the full house
   (PORT_TEST_SCENE 6). full_house_test.cpp and full_house_plans_test.cpp include
   this file. Start with boot_host_frame for the positions and boot_pad for the attack
   and the victim's request to remove the betrayer.

   In a game of teams the game counts, on the betrayer's own PC, how often its
   players killed one of their team; ten minutes take one off. Once the count is
   three, a teammate whom they killed can have them booted if its own PC has
   not asked too often. It has ten seconds to ask while it is dead, and asks
   by letting X go and then holding it. A client
   asks the host for that (simulation_event_request_player_boot), and the host puts the
   betrayer's whole PC out of the session (game_engine_boot_player 0x162d00). A
   dialog there says why.

   Here two teammates off the host's machine play it. The pair can share a
   client, in which case the victim gets no boot prompt. The host puts the first beside the
   second, again and again, and the second kills it. The others run about,
   and play on when the betrayer is gone. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_BOOT_H
#define PORT_ONLINE_FULL_HOUSE_TEST_BOOT_H

#include "player_betrayal_prompt.h"

enum
{
	/* milliseconds */
	BOOT_PUT_EVERY = 4000,		/* the host puts the two beside each other so often */
	BOOT_ROUND = 12000,		/* in each round of so long, by the shared clock, */
	BOOT_FIGHT = 8000,		/* the two fight for so long, and then run: a wall may be between them */
	BOOT_ATTACK_CYCLE_MS = 1000,
	BOOT_ATTACK_PRESS_MS = 800,
	BOOT_HOLD_AFTER = 1000		/* a dead player's X stays up for so long before it goes down */
};
static const real BOOT_NEAR = 5.0f;	/* nearer than this the betrayer fires, and the other waits for it, */
static const real BOOT_BLOW = 0.9f;	/* and nearer than this it hits with its weapon */

/* the first two players of one team who are not on the host's machine; every
   copy finds the same. False when there are none */
static bool boot_pair(long *victim, long *betrayer)
{
	const s_network_session_player *players = (const s_network_session_player *)voice_get_players();
	dword clients = 0;
	for (long i = 0; players && i < PLAYERS; i++)
		if ((voice_get_player_mask() >> i & 1) && players[i].member_index != voice_get_host_member())
			clients |= 1 << i;
	for (*victim = 0; *victim < PLAYERS; (*victim)++)
		for (*betrayer = *victim + 1; *betrayer < PLAYERS; (*betrayer)++)
			if ((clients >> *victim & 1) && (clients >> *betrayer & 1) && objective_team(*victim) == objective_team(*betrayer))
				return true;
	return false;
}

/* Sets the victim's and betrayer's controls and stops the other players
   from attacking while the pair exists. Outside the boot scene or without
   a pair, it leaves the normal controls alone. */
static void boot_pad(long local, s_pad_state *pad)
{
	static unsigned int dead_since;
	long player = house_local_player(local), victim, betrayer, unit;
	if (scene != SCENE_BOOT || player == NONE || !boot_pair(&victim, &betrayer))
		return;
	memset(pad->analog, 0, sizeof(pad->analog));
	if (player != victim && player != betrayer)
		return;
	if (voice_player_is_alive(player))
		dead_since = 0;
	else if (!dead_since)
		dead_since = marked(port_link_test_milliseconds());
	long prompted_betrayer;
	if (player == victim && dead_since && game_engine_has_betrayal_prompt(player, &prompted_betrayer) &&
		port_link_test_milliseconds() - dead_since > BOOT_HOLD_AFTER)
		pad->analog[PAD_USE] = 255;
	real at[3], there[3];
	if (port_link_test_shared_milliseconds() % BOOT_ROUND >= BOOT_FIGHT || !player_unit_position(player, at) ||
		!drawn_place(player == victim ? betrayer : victim, &unit, there) || separation(at, there) > BOOT_NEAR)
		return;
	pad->left_x = pad->left_y = pad->right_x = pad->right_y = 0;
	if (player != betrayer)
		return;
	vector3f along = aim_at_chest(at, there, EYES);
	real away;
	if (!normalize_aim(along, &away))
		return;
	look_along(local, &along);
	/* The betrayer moves closer while firing so it can strike with its weapon.
	   It does not have enough ammunition for three kills. */
	if (away > BOOT_BLOW)
		pad->left_y = 32767;
	if (port_link_test_milliseconds() % BOOT_ATTACK_CYCLE_MS < BOOT_ATTACK_PRESS_MS)
		pad->analog[away > BOOT_BLOW ? PAD_FIRE : PAD_BLOW] = 255;
}

/* The host moves the victim beside the betrayer when both are alive and far enough apart. */
static void boot_host_frame(void)
{
	static unsigned int last;
	static long turn;
	long victim, betrayer;
	real betrayer_at[3], victim_at[3], place[3];
	if (scene != SCENE_BOOT || !leads() || port_link_test_milliseconds() - last < BOOT_PUT_EVERY || !boot_pair(&victim, &betrayer) ||
		!voice_player_is_alive(victim) || !voice_player_is_alive(betrayer) || !player_unit_position(betrayer, betrayer_at) ||
		!player_unit_position(victim, victim_at) || separation(betrayer_at, victim_at) < OBJECTIVE_FAR ||
		!objective_beside(betrayer_at, turn++, place))
		return;
	if (objective_put(victim, place))
		last = port_link_test_milliseconds();
}

#endif
