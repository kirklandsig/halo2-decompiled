/* port: The full house copies find, join and leave a session. Start at
   join_the_house and leave_the_house for a single visit or join_again_and_again
   for repeated attempts. full_house_test.cpp and full_house_plans_test.cpp
   include this file. */
#ifndef PORT_ONLINE_FULL_HOUSE_TEST_MEET_H
#define PORT_ONLINE_FULL_HOUSE_TEST_MEET_H

#include "network_session_description.h"

/* Wait up to 15 seconds and return true if the session reaches both counts. */
static bool wait_for_house_size(long members, long players)
{
	unsigned int start = port_link_test_milliseconds();
	c_network_game_session *s;
	bool matches;
	for (;;)
	{
		s = session();
		matches = s && s->member_count == members && s->player_count == players;
		if (matches)
			break;
		if (port_link_test_milliseconds() - start >= 15000)
			break;
		frame();
		pace();
	}
	printf("%sthe session: %ld member(s) of %ld, %ld player(s) of %ld, state %ld, after %u ms\n", who,
		s ? s->member_count : -1L, members, s ? s->player_count : -1L, players, s ? s->state : -1L,
		port_link_test_milliseconds() - start);
	fflush(NULL);
	return matches;
}

/* True once play has ended and the menu map has loaded, even if the session stays open. */
static bool game_over_and_menu_loaded(void)
{
	return g_session_lifecycle_state.state != _session_manager_state_in_game && menu_is_loaded();
}

/* True once the session is closed, play has ended and the main menu has loaded. */
static bool back_at_main_menu(void)
{
	return session()->state == _network_session_state_none && game_over_and_menu_loaded();
}

/* Report and return whether this copy is back at the main menu.
   Leaving voluntarily and being booted both wait for the same three conditions.
   Both callers check the reported result even if the last frame completes the return. */
static bool report_return_to_menu(unsigned int start)
{
	bool left = back_at_main_menu();
	const char *result = left ? "out of the session and at the main menu" : "timed out waiting to return to the main menu";
	printf("%s%s after %u ms; session state %ld, owner state %ld\n", who, result,
		port_link_test_milliseconds() - start, session()->state, g_session_lifecycle_state.state);
	return left;
}

/* Run frames until done or until limit milliseconds have passed since start.
   These waits must stay quiet. frames would print status every two seconds. */
static void wait_for_session_change(unsigned int start, unsigned int limit, bool (*done)(void))
{
	while (port_link_test_milliseconds() - start < limit && !done())
	{
		frame();
		pace();
	}
}

/* Leave the session, as the quit of the menus does. Wait up to a minute and
   return true if this copy is then out of the session and at its main menu. */
static bool leave_the_house(void)
{
	step("leaves");
	house_pads_still();
	/* the main menu takes one signed-in player: the others sign out first
	   (player_slot_sign_out 0x190d4b). In a game the flag says that the player
	   meant to leave: without it the game would show that the connection
	   was lost, and wait for a press */
	for (long i = 1; i < locals; i++)
		player_slot_sign_out(i);
	session_lobby_begin_leave(0);
	if (g_session_lifecycle_state.state == _session_manager_state_in_game)
		g_session_lobby_state.leave_was_chosen = true;
	unsigned int start = port_link_test_milliseconds();
	wait_for_session_change(start, 60000, back_at_main_menu);
	session_status("after leaving");
	status("after leaving");
	return report_return_to_menu(start);
}

/* The identifier of the session that this copy belongs to, and whether a client
   has read it. The host writes it into DIR/hosting (open_the_house), and its
   clients read it (look_for_the_house) and pick that session from their list.
   With PORT_TEST_HOUSES 2 or more there are so many sessions on the network. */
static s_session_id house_id;
static bool house_id_known;

/* Count all listed sessions and return the first matching menu index, or NONE.
   Without a known host identifier, the first entry is enough. */
static long find_the_house(long *listed)
{
	long first = NONE;
	*listed = 0;
	for (long i = session_search_menu_next(NONE); i != NONE; i = session_search_menu_next(i))
	{
		(*listed)++;
		if (first != NONE)
			continue;
		const s_session_description *description = (const s_session_description *)session_search_menu_get_description(i);
		if (!house_id_known || (description && memcmp(&description->session_id, &house_id, sizeof(house_id)) == 0))
			first = i;
	}
	return first;
}

/* Finds the session and asks to join it with every local user.
   Returns the join result (_session_join_result_*, include/network/session_states.h),
   which may still be pending after 20 seconds. Returns NONE if the session
   is missing when the search ends. The search waits up to 15 seconds for
   both the target and the expected number of sessions. found gives the
   search time in milliseconds. took gives the join time in milliseconds,
   or 0 if the copy makes no attempt to join. */
static long try_to_join(unsigned int *found, unsigned int *took)
{
	*took = 0;
	session_search_menu_open(false);
	long index = NONE, houses = port_link_test_setting_number("PORT_TEST_HOUSES", 1), listed = 0;
	unsigned int start = port_link_test_milliseconds();
	while ((index == NONE || listed < houses) && port_link_test_milliseconds() - start < 15000)
	{
		frame();
		pace();
		index = find_the_house(&listed);
	}
	if (houses > 1)
	{
		printf("%sthe list has %ld session(s) of %ld, this one's own in place %ld\n", who, listed, houses, index);
		check(listed == houses, "every session on the network is on the list");
	}
	*found = port_link_test_milliseconds() - start;
	if (index == NONE)
	{
		/* the game counts who has the search open: opened again by the next
		   try, it would go on through every session after it */
		session_search_menu_close();
		return NONE;
	}
	start = port_link_test_milliseconds();
	s_session_state_joining_view *joining = (s_session_state_joining_view *)&g_session_lifecycle_state.state_joining;
	session_search_menu_join(index);
	while (joining->join_result == _session_join_result_pending && port_link_test_milliseconds() - start < 20000)
	{
		frame();
		pace();
	}
	*took = port_link_test_milliseconds() - start;
	session_search_menu_close();           /* as the list's screen does when the player leaves it for the lobby */
	return joining->join_result;
}

static bool join_the_house(void)
{
	unsigned int found, took;
	long result = try_to_join(&found, &took);
	printf("%sfound the session after %u ms; the join ended with %ld after %u ms\n", who, found, result, took);
	check(result != NONE, "the session is on the system link list within 15 s");
	check(result == _session_join_result_joined, "the join succeeds (2)");
	return result == _session_join_result_joined;
}

/* A new join needs both the session and its manager to be idle. */
static bool session_is_closed(void)
{
	return session()->state == _network_session_state_none && g_session_lifecycle_state.state == _session_manager_state_none;
}

/* Wait up to limit milliseconds and return true if another join can begin. */
static bool on_its_own(unsigned int limit)
{
	wait_for_session_change(port_link_test_milliseconds(), limit, session_is_closed);
	return session_is_closed();
}

/* scene 4, a client: joins and leaves until the time is over */
static void join_again_and_again(unsigned int milliseconds)
{
	unsigned int start = port_link_test_milliseconds(), longest = 0, total_join_ms = 0;
	long tries = 0, successful_joins = 0, unseen = 0, stuck = 0;
	/* where datagrams are lost, a leaver's last word can be: the host then
	   keeps its channel for some seconds, and a join that comes meanwhile
	   fails */
	unsigned int rest = (unsigned int)port_link_test_setting_number("PORT_TEST_REST", 12000);
	while (port_link_test_milliseconds() - start < milliseconds)
	{
		unsigned int found, took, now = port_link_test_milliseconds();
		long result = try_to_join(&found, &took);
		if (result == NONE)
		{
			unseen++;
			continue;
		}
		tries++;
		printf("%stry %ld at %u ms: found after %u ms, ended with %ld after %u ms; members %ld\n", who, tries, now - start, found, result,
			took, session()->member_count);
		fflush(NULL);
		if (result == _session_join_result_joined)
		{
			successful_joins++;
			total_join_ms += took;
			if (took > longest)
				longest = took;
			frames(500, NULL);
			session_lobby_leave_both(session_party_machine_count() <= 1);
		}
		if (!on_its_own(20000))
			stuck++;
		frames(rest, NULL);
	}
	printf("%sjoins: %ld of %ld held, %u ms each on the average, %u ms at most; %ld time(s) no session on the list for 15 s\n", who,
		successful_joins, tries, successful_joins ? total_join_ms / (unsigned int)successful_joins : 0, longest, unseen);
	check(successful_joins > 0, "a join holds");
	check(stuck == 0, "after every one the copy is on its own again");
}

#endif
