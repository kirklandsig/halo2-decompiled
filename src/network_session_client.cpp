// @flags /O2 /Ob1 /Gr
/* NETWORK_SESSION_CLIENT.CPP: the session client's request queue, the
   session owner and the joining state's helpers */

#include "base_definitions.h"
#include <xtl.h>
#include <xonline.h>
#include <string.h>
#include "globals.h"
#include "session_states.h"
#include "party_and_match_sessions.h"
#include "network_configuration_records.h"
#include "online_tasks.h"
#include "window_channels.h"
#include "dialog_screens.h"

#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

struct s_session_summary
{
	long machine_count;
	s_session_id machine_ids[16];
	XUID machine_users[16];
	long machine_times[16];
	long player_count;
	XUID player_users[16];
	long player_values248[16];
	long player_values288[16];
	long player_machines[16];

	bool remove_machine(s_session_id *id);
};
long __stdcall session_summary_find_player(void *summary, long user);
long session_summary_get_player_value(s_session_summary *summary, long player_index, long variant_index);
long network_session_find_member(c_network_game_session *session, const s_session_member_identity *identity);
void network_session_disband_member(c_network_game_session *session, long member_index);
__declspec(noinline) long network_session_cancel_reservations(c_network_game_session *session, const s_session_id *id);
bool network_session_host_set_summary(c_network_game_session *session, const s_session_summary *summary);

/* disbands the other members that share the machine id, cancels its
   reservations and takes the machine out of the published summary */
// @retail 0x6d380
void __stdcall session_client_remove_machine(c_session_client *client, const s_session_id *id)
{
	{
		c_network_game_session *session = client->session;
		long current = session->current_member;
		long found = 0;
		long count = session->member_count;
		s_session_member_identity members[16];
		for (long i = 0; i < count; i++)
		{
			if (i != current && !memcmp(&session->members[i].id, id, sizeof(*id)))
			{
				memcpy(&members[found], session->members[i].words, sizeof(members[found]));
				found++;
			}
		}
		if (found > 0)
		{
			long remaining = found;
			s_session_member_identity *member = members;
			do
			{
				session = client->session;
				long index = network_session_find_member(session, member);
				if (index != NONE && index != session->current_member &&
					session->state != 7 && session->state != 6 && session->state != 8)
					network_session_disband_member(session, index);
				member++;
			}
			while (--remaining);
		}
	}
	network_session_cancel_reservations(client->session, id);
	s_session_summary *source = (s_session_summary *)session_get_data_4a00(client->session);
	if (source)
	{
		s_session_summary summary = *source;
		if (summary.remove_machine((s_session_id *)id))
			network_session_host_set_summary(client->session, &summary);
	}
}

// Fills one player entry of the game from a session player: machine, controller, name, rating and team.
// @retail 0x6e910
void session_player_table_build_entry(const s_network_session_player *player, const s_session_machine *machines,
	const byte *variant, s_session_summary *summary, char default_team, s_session_player *output, long variant_index)
{
	output->active = true;
	output->has_left_game = false;
	output->machine = machines[player->member_index];
	output->index = (short)player->slot;
	output->controller = player->controller_index;
	memcpy(&output->id, player, sizeof(output->id));
	memcpy(output->name, player->assigned_properties, sizeof(player->assigned_properties));
	if (variant_index != NONE)
	{
		long index = session_summary_find_player(summary, (long)player);
		if (index != NONE)
		{
			*(long *)((byte *)output + 0xa0) = variant_index;
			*(long *)((byte *)output + 0xa8) = *(long *)((byte *)summary + 0x288 + index * 4);
			*(short *)((byte *)output + 0xa6) = *(short *)((byte *)summary + 0x248 + index * 4);
			*(short *)((byte *)output + 0xa4) = (short)session_summary_get_player_value(summary, index, variant_index);
		}
	}
	if (variant && output->team_index != 0xff)
	{
		if (variant[0x48] & 1)
		{
			long team;
			if ((char)output->team_index < 0)
				team = 0;
			else if ((char)output->team_index > 7)
				team = 7;
			else
				team = (char)output->team_index;
			output->team_index = (byte)team;
		}
		else
			output->team_index = default_team;
	}
}

// Queues a join request with its address, if there are fewer than 30; false if it could not.
// @retail 0x6dd00
bool c_session_client::session_client_add_request(long a, s_session_remote *remote)
{
	bool result = false;
	if (request_count < 30)
	{
		s_allocator_globals *globals = g_network_heap.allocator;
		s_session_request *request = (s_session_request *)globals->allocator->allocate(sizeof(s_session_request), 0, 0);
		if (!request)
		{
			globals->allocator->compact(0);
			request = (s_session_request *)globals->allocator->allocate(sizeof(s_session_request), 0, 0);
		}
		if (request)
			globals->count++;
		if (request)
		{
			request->remote = *remote;
			memcpy(request->sender_address, (const void *)a, sizeof(request->sender_address));
			request->next = requests;
			requests = request;
			request_count++;
			result = true;
		}
	}
	return result;
}

static __forceinline void join_request_release_memory(s_allocator_globals *arg_0, s_session_request *arg_1)
{
 arg_0->allocator->release(arg_1, NONE);
 if (arg_1)
  arg_0->count--;
}

// @retail 0x6ddb0
void session_client_remove_request(c_session_client *client, s_session_request *request)
{
	s_session_request **link = &client->requests;
	while (*link && *link != request)
		link = &(*link)->next;
	if (*link == request)
	{
		*link = (*link)->next;
		long info;
		g_network_heap.allocator->allocator->get_info(request, &info);
		join_request_release_memory(g_network_heap.allocator, request);
		client->request_count--;
	}
}

// Tells whether a request with the same key is in the queue already.
// @retail 0x6de10
bool c_session_client::session_client_has_request_from(s_session_remote *remote)
{
	s_session_request *request = requests;
	bool found = false;
	for (; request; request = request->next)
	{
		if (found)
			break;
		if (!memcmp(request->remote.member_identity, remote->member_identity, sizeof(remote->member_identity)))
			found = true;
	}
	return found;
}

// @retail 0x6de50
void s_session_owner::session_owner_initialize(long unknown40, long unknown44, void *unknown2c, c_network_game_session *session_a, c_network_game_session *session_c, c_network_game_session *session_b, void *unknown3c)
{
	s_session_owner_view *owner = (s_session_owner_view *)this;
	memset(owner->states, 0, sizeof(owner->states));
	owner->mode = 0;
	owner->unknown40 = unknown40;
	owner->channel_monitor = unknown44;
	owner->session_list = unknown2c;
	owner->session_a = session_a;
	owner->session_c = session_c;
	owner->session_b = session_b;
	owner->client = unknown3c;
	owner->is_updating_state = false;
	owner->is_changing_state = false;
	owner->failed = false;
}

// Asks for a change to another session state, with the data to hand to it.
// @retail 0x6df60
inline void session_owner_request_state(s_session_owner *o, long a, long b, long c)
{
	o->failed = true;
	o->error_code = a;
	o->data_size = b;
	long *data = o->data;
	*data = 0;
	if (o->data_size > 0)
		memcpy(data, (const void *)c, o->data_size);
}

// @retail 0x6e0f0
inline bool network_session_members_ready(c_network_game_session *session, dword *unready_mask)
{
	dword mask = 0;
	bool ready = true;
	for (long i = 0; i < session->member_count; i++)
	{
		if (session->members[i].map_status <= 2)
		{
			mask |= 1 << i;
			ready = false;
		}
	}
	if (unready_mask)
		*unready_mask = mask;
	return ready;
}

// @retail 0x6f090
void session_state_joining_initialize(c_session_state_joining *state_, s_session_owner *owner)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)state_;
	state->owner = (s_session_owner_view *)owner;
	state->index = 5;
	state->exits_on_party_loss = true;
	state->skip_cleanup = false;
	state->owner->states[5] = (c_session_state *)state_;
	state->join_result = 16;
	state->lookup_task_index = NONE;
	state->qos_lookup_index = NONE;
	state->has_target_parameters = false;
	state->needs_target_lookup = false;
	state->can_join_private = false;
	state->is_target_ready = false;
	state->last_target_send_time = 0;
	state->has_started_party_join = false;
	state->has_started_connection = false;
	state->is_cancel_requested = false;
	state->last_cancel_request_time = 0;
}

// @retail 0x6fc80
void session_state_joining_check_target(c_session_state_joining *state_)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)state_;
	c_network_game_session *local_0 = state->owner->session_c;
	long session_state = *(volatile long *)&local_0->state;
	if (session_state != 1)
	{
		if (session_state != 0)
		{
			if (SESSION_STATE_IS_LIVE(session_state))
				state->is_target_ready = true;
		}
		else
		{
			state->join_result = 16;
		}
	}
}

void online_task_close(long task_index);
void qos_release(long handle);

/* clears the joining state's progress */
static inline void session_state_joining_reset(s_session_state_joining_view *state)
{
	state->has_target_parameters = false;
	state->needs_target_lookup = false;
	state->can_join_private = false;
	state->is_target_ready = false;
	state->last_target_send_time = 0;
	state->has_started_party_join = false;
	state->has_started_connection = false;
	state->is_cancel_requested = false;
	state->last_cancel_request_time = 0;
}

// Ends the joining: releases the search and probe, leaves the target session and clears the progress.
// @retail 0x6f0f0
void c_session_state_joining::session_state_joining_clean_up()
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	c_network_game_session *session = state->owner->session_c;
	if (!state->join_result)
		state->join_result = 16;
	if (state->lookup_task_index != NONE)
	{
		online_task_close(state->lookup_task_index);
		state->lookup_task_index = NONE;
	}
	if (state->qos_lookup_index != NONE)
	{
		qos_release(state->qos_lookup_index);
		state->qos_lookup_index = NONE;
	}
	if (session->state && !network_session_has_begun_leaving(session))
		network_session_leave(session, false);
	session_state_joining_reset(state);
}

/* a random value in [lower, upper) from the second seed */
static inline short session_random_range(short lower, short upper)
{
	dword *seed = &g_random_seeds->seed;
	*seed = *seed * 0x19660d + 0x3c6ef35f;
	return lower + (short)(((upper - lower) * (*seed >> 16)) >> 16);
}

// @retail 0x70190
void c_session_state_matchmaking::session_state_matchmaking_initialize(s_session_owner *owner)
{
	s_session_state_matchmaking_view *state = (s_session_state_matchmaking_view *)this;
	session_state_initialize((s_session_state_view *)state, (s_session_owner_view *)owner, 6, true, false);
	bool &initial_flag = state->is_search_active;
	initial_flag = false;
	long &first_zero = state->search_results;
	first_zero = 0;
	long &second_zero = state->previous_results;
	second_zero = 0;
	long &third_zero = state->seen_session_ids;
	third_zero = 0;
	state->online_query_index = NONE;
	state->quality_probe_index = NONE;
	state->initial_probe_index = NONE;
	state->mode = 1;
	state->extra_search_time = session_random_range(0, (short)g_network_configuration.extra_search_time);
	state->extra_gather_time = session_random_range(0, (short)g_network_configuration.extra_gather_time);
	state->is_timing_hosting = false;
	state->hosting_attempt_count = 0;
	state->hosting_success_count = 0;
	state->successful_hosting_time = 0;
	state->is_timing_search = false;
	state->search_attempt_count = 0;
	state->search_success_count = 0;
	state->successful_search_time = 0;
}

// Sets an error when the present state rules out joining or the local machine does not lead its session.
// @retail 0x6f1a0
void c_session_state_joining::session_state_joining_check_allowed()
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	s_session_owner_view *owner = state->owner;
	long mode = owner->mode;
	c_network_game_session *session = owner->session_a;
	if (mode != 1 && mode != 0 && mode != 4 && mode != 9)
		state->join_result = 15;
	if (!state->join_result)
	{
		if (session->state && !network_session_local_is_leader(session))
			state->join_result = 14;
	}
}

// Starts joining a session that is known by its id only and has to be looked up online first.
// @retail 0x6f200
void c_session_state_joining::session_state_joining_begin_by_id(bool flag, const void *target, long count, const void *entries)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	state->join_result = 0;
	state->can_join_private = flag;
	session_state_joining_check_allowed();
	if (!state->join_result)
	{
		s_session_owner *owner = (s_session_owner *)state->owner;
		memcpy(state->target, target, sizeof(state->target));
		state->entry_count = count;
		memset(state->entries, 0, sizeof(state->entries));
		memcpy(state->entries, entries, count * 12);
		state->needs_target_lookup = true;
		session_owner_request_state(owner, 5, 0, 0);
	}
}

// Sets an error when the session has another version or network, is full, or cannot be joined now.
// @retail 0x6f2b0
void c_session_state_joining::session_state_joining_check_description(const s_session_description *description, long count)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	long minimum_version = *(volatile long *)&description->compatible_build;
	long version = *(volatile long *)&description->build;
	if (description->protocol == 4 && version >= 0x2651 && minimum_version <= 0x2651)
	{
		if (description->network_kind == (online_logon_connected() ? 2 : 1))
		{
			short kind = description->mode;
			if (kind == 0)
			{
				if (count > description->public_open_count)
					state->join_result = 7;
			}
			else if (kind == 1 && state->can_join_private)
			{
				if (count > description->private_open_count)
					state->join_result = 7;
			}
			else
			{
				state->join_result = 8;
			}
		}
		else
		{
			state->join_result = 10;
		}
	}
	else
	{
		state->join_result = 9;
	}
	short status = description->state;
	if (status == 7 || status == 8 || status == 6)
		state->join_result = 12;
	if (description->state == 5)
		state->join_result = 13;
}

// Starts joining a session whose description and address a search has found.
// @retail 0x6f3a0
void c_session_state_joining::session_state_joining_begin_with_description(const s_session_description *description, long count, const void *entries)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)this;
	state->join_result = 0;
	session_state_joining_check_allowed();
	if (!state->join_result)
		session_state_joining_check_description(description, count);
	if (!state->join_result)
	{
		s_session_owner *owner = (s_session_owner *)state->owner;
		state->entry_count = count;
		memset(state->entries, 0, sizeof(state->entries));
		memcpy(state->entries, entries, count * 12);
		state->part.uses_local_key = description->unlisted;
		*(XNKID *)state->part.session_id = description->kid;
		*(XNKEY *)state->part.session_key = description->key;
		*(XNADDR *)state->part.host_address = description->address;
		state->part.network_mode = description->network_kind;
		state->has_target_parameters = true;
		session_owner_request_state(owner, 5, 0, 0);
	}
}

static inline long session_time_get(void)
{
	long time;
	if (g_network_time_is_fixed)
		time = g_network_time_fixed_value;
	else
		time = GetTickCount();
	return time;
}

void network_session_set_mode(c_network_game_session *session, long mode);
bool network_session_parameters_set_mode(c_network_game_session *session, long mode);
bool network_session_parameters_set_data5ddc(c_network_game_session *session, const s_parameters_part *data);
bool network_session_id_differs(c_network_game_session *session, const s_parameters_part *part);
long network_clock_elapsed(long time);

// @retail 0x6f9d0
void session_state_joining_request_host_mode(c_session_state_joining *state_)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)state_;
	c_network_game_session *session = state->owner->session_a;
	c_network_game_session *target = state->owner->session_c;
	state->has_started_party_join = true;
	if (session->is_session_host())
	{
		long target_state = target->state;
		if (!target_state)
		{
			state->join_result = 16;
		}
		else if (target_state > 2 && target_state <= 8)
		{
			network_session_set_mode(session, 17);
			state->party_transfer_start_time = session_time_get();
		}
	}
}

// @retail 0x6fbe0
void session_state_joining_check_ready(c_session_state_joining *state_)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)state_;
	c_network_game_session *session = state->owner->session_a;
	c_network_game_session *target = state->owner->session_c;
	state->has_started_party_join = true;
	if (session_state_is_live(target))
	{
		if (session->is_session_host())
		{
			long start = state->party_ready_time;
			long now = session_time_get();
			if (session->member_count == 1 || now - start > g_network_configuration.party_departure_time)
				state->is_target_ready = true;
		}
		else
		{
			state->is_target_ready = true;
		}
	}
	else
	{
		state->join_result = 16;
	}
}

// @retail 0x6f800
void __stdcall session_state_joining_set_mode(c_session_state_joining *state_)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)state_;
	c_network_game_session *session = state->owner->session_a;
	if (session->type != 1)
	{
		long last = state->last_cancel_request_time;
		if (!last || session_time_get() - last > g_network_configuration.join_cancel_retry_time)
		{
			network_session_parameters_set_mode(session, 1);
			state->last_cancel_request_time = session_time_get();
		}
	}
}

// @retail 0x6f880
void __stdcall session_state_joining_send_target(c_session_state_joining *state_)
{
	s_session_state_joining_view *state = (s_session_state_joining_view *)state_;
	c_network_game_session *session = state->owner->session_a;
	if (state->has_target_parameters && network_session_id_differs(session, &state->part))
	{
		if (session->type != 15)
		{
			long last = state->last_target_send_time;
			if (!last || network_clock_elapsed(last) > g_network_configuration.join_target_retry_time)
			{
				network_session_parameters_set_data5ddc(session, &state->part);
				network_session_parameters_set_mode(session, 15);
				state->last_target_send_time = session_time_get();
			}
		}
	}
	else
	{
		state->join_result = 16;
	}
}

/* sets the session's machine limit while it is live and hosting */
static inline bool session_set_machine_limit(c_network_game_session *session, long value)
{
	bool result = false;
	if (SESSION_STATE_IS_LIVE(session->state))
	{
		if (session->is_session_host())
		{
			session->max_member_count = value;
			session->update_count++;
			result = true;
		}
	}
	return result;
}

// Build missing session tables from member addresses and players with assigned controllers.
// @retail 0x6e720
bool network_session_build_game_roster(c_network_game_session *session)
{
	bool result = false;
	if (session->state == 5)
	{
		const s_unknown_108 *stored_machines = NULL;
		const s_unknown_3648 *stored_players = NULL;
		if (session->has_game_roster)
		{
			stored_machines = &session->game_machines;
			stored_players = &session->game_players;
		}

		if (!stored_machines || !stored_players)
		{
			const byte *variant = session->multiplayer_rules;
			s_session_summary *summary = (s_session_summary *)session_get_data_4a00(session);
			s_unknown_108 machines;
			s_session_player players[16];
			memset(&machines, 0, sizeof(machines));
			memset(players, 0, sizeof(players));

			long member_count = session->member_count;
			machines.data[0] = (1 << member_count) - 1;
			s_session_machine *addresses = (s_session_machine *)&machines.data[1];
			for (long member_index = 0; member_index < member_count; member_index++)
				addresses[member_index] = *(s_session_machine *)((byte *)session->members[member_index].words + 0xa);

			for (long i = 0; i < 16; i++)
			{
				// With both copies here, the compiler loads the mask separately and delays
				// the variant index load until the call.
				dword roster;
				memcpy(&roster, &session->player_mask, sizeof(roster));
				long variant_index;
				memcpy(&variant_index, &session->matchmaking_list_index, sizeof(variant_index));
				if ((roster & (1 << i)) && session->players[i].controller_index != NONE)
					session_player_table_build_entry(&session->players[i], addresses,
						variant, summary, (char)i, &players[i], variant_index);
			}

			session->set_data_4f24(&machines, (s_unknown_3648 *)players);
			if (session_state_is_live(session) && session->selected_difficulty != NONE)
			{
				session->set_value_4994(2);
				session_set_machine_limit(session, 1);
			}
		}
		result = true;
	}
	return result;
}

void window_manager_sign_out();
void window_manager_reset_all_windows();
bool __stdcall dialog_callback_dashboard_network_configuration(long controller);
bool __stdcall dialog_callback_sign_out_to_main_menu(long controller);
bool __stdcall pause_game_quit_confirmed(long controller);
void network_session_check_tracking(c_network_game_session *session);
void network_session_close(c_network_game_session *session);

static inline bool session_dialog_is(c_ui_screen *screen, long id)
{
 bool result = false;
 if (screen && screen->screen_id >= 7 &&
     (screen->screen_id <= 8 || screen->screen_id == 0xf0))
  if (((c_dialog_screen *)screen)->dialog_id == id) result = true;
 return result;
}

// Closes all windows and both sessions and shows the lost connection dialog to a signed in user.
// @retail 0x6d270
void online_connection_lost_leave_sessions(void)
{
 window_manager_sign_out();
 window_manager_reset_all_windows();
 long id = 0x38;
 dialog_choice_callback accept = dialog_callback_dashboard_network_configuration;
 bool choice = true;
 if (g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 1 && !g_current_game_options->is_cooperative)
 {
  choice = false;
  id = 0xb8;
  accept = pause_game_quit_confirmed;
 }
 bool present = session_dialog_is(g_window_manager.windows_1[4].current, id);
 if (!session_dialog_is(g_window_manager.windows_1[4].next, id) && !present)
 {
  if (choice)
   dialog_choice_show(1, id, 4, (word)-1, accept, dialog_callback_sign_out_to_main_menu, 0);
  else
   dialog_ok_show(1, id, 4, (word)-1, accept, 0);
 }
 c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
 if (session->state)
 {
  network_session_check_tracking(session);
  network_session_close(session);
 }
 session = (c_network_game_session *)g_session_lifecycle_state.session_b;
 if (session->state)
 {
  network_session_check_tracking(session);
  network_session_close(session);
 }
}


struct s_session_join_request;
long network_session_evaluate_join_request(c_network_game_session *session, const s_session_join_request *request);
bool network_session_reply_join_request(c_network_game_session *session, long address, const s_session_join_request *request, long reason);

// Answers every queued join request with the reason given, or with its own result, and empties the queue.
// @retail 0x6dc60 standard
void __stdcall session_client_answer_all_requests(c_session_client *client, long reason)
{
 s_session_request *request = client->requests;
 while (request)
 {
  s_session_request *next = request->next;
  long rejection = reason;
  if (!rejection)
   rejection = network_session_evaluate_join_request(client->session,
    (const s_session_join_request *)&request->remote);
  network_session_reply_join_request(client->session, (long)request->sender_address,
   (const s_session_join_request *)&request->remote, rejection);
  session_client_remove_request(client, request);
  request = next;
 }
}

long session_lobby_get_mode(void);

// Closes the sessions and tells the player when the network transport shuts down.
// @retail 0x6cad0
void __stdcall network_sessions_on_link_lost(long unused)
{
 long const *argument_reference = &unused;
 if (g_online_logon_task_index != NONE)
  online_connection_lost_leave_sessions();
 else
 {
  long state = session_lobby_get_mode();
  if ((state == 2 || state == 3) && g_current_game_options && g_current_game_options->is_running && g_current_game_options->state == 2)
  {
   c_network_game_session *session = (c_network_game_session *)g_session_lifecycle_state.session_a;
   if (session->state)
   {
    network_session_check_tracking(session);
    network_session_close(session);
   }
   session = (c_network_game_session *)g_session_lifecycle_state.session_b;
   if (session->state)
   {
    network_session_check_tracking(session);
    network_session_close(session);
   }
   dialog_ok_show(1, 0x3a, 4, (word)-1, 0, 0);
  }
 }
}


struct s_match_result_data
{
 XNKEY key;
 XNKID id;
 XNADDR address;
 DWORD public_filled, public_open, private_filled, private_open;
 long properties[7];
};
struct s_qos_target
{
 XNKID kid;
 XNKEY key;
 XNADDR xna;
};
#include "network_qos.h"
bool online_match_get_found_session(long task_index, s_match_result_data *result);
long online_match_session_find(XNKID const *session_id);
long qos_lookup(long kind, long count, long bits_per_second, s_qos_target *targets);
bool qos_is_complete(long handle);
bool session_description_decode_buffer(long size, const byte *data, void *description);

PRIVATE __forceinline bool qos_result_decode_description(const s_qos_result *arg_0, s_session_description *arg_1)
{
 return session_description_decode_buffer(arg_0->data_size, arg_0->data, arg_1);
}

// Looks the target session up online, then probes its host for the description and checks it.
// @retail 0x6f4b0
void session_state_joining_update_lookup(c_session_state_joining *self)
{
 s_session_state_joining_view *state = (s_session_state_joining_view *)self;
 if (state->is_cancel_requested)
 {
  state->join_result = 1;
  return;
 }
 if (state->lookup_task_index != NONE)
 {
  switch (online_task_poll(state->lookup_task_index))
  {
  case 0: goto local_1;
  case 1: return;
  case 2:
   {
    s_match_result_data result;
    if (online_match_get_found_session(state->lookup_task_index, &result))
    {
     s_qos_target target;
     target.kid = result.id;
     target.key = result.key;
     target.xna = result.address;
     state->qos_lookup_index = qos_lookup(1, 1, g_network_configuration.join_probe_bandwidth, &target);
     if (state->qos_lookup_index == NONE)
      state->join_result = 4;
    }
    else
     state->join_result = 3;
   }
   break;
  default: break;
  }
  online_task_close(state->lookup_task_index);
  state->lookup_task_index = NONE;
 }
 else if (state->qos_lookup_index != NONE)
 {
  if (!qos_is_complete(state->qos_lookup_index))
   return;
  s_qos_result result;
  if (qos_target_result(state->qos_lookup_index, 0, &result))
  {
   struct { s_session_description description; byte remaining[0x714 - sizeof(s_session_description)]; } buffer;
   s_session_description *description = &buffer.description;
   if (qos_result_decode_description(&result, description))
   {
    self->session_state_joining_check_description(description, state->entry_count);
    state->needs_target_lookup = false;
    state->can_join_private = false;
    if (!state->join_result)
    {
     state->part.network_mode = description->network_kind;
     state->part.uses_local_key = description->unlisted;
     *(XNKID *)state->part.session_id = description->kid;
     *(XNKEY *)state->part.session_key = description->key;
     *(XNADDR *)state->part.host_address = description->address;
     state->has_target_parameters = true;
    }
   }
   else
    state->join_result = 6;
  }
  else
   state->join_result = 5;
  qos_release(state->qos_lookup_index);
  state->qos_lookup_index = NONE;
 }
 else
 {
  state->lookup_task_index = online_match_session_find((const XNKID *)(state->target + 0x28));
  if (state->lookup_task_index == NONE)
   state->join_result = 16;
 }
local_1:
 return;
}

bool __stdcall network_session_join(c_network_game_session *session, long mode, long local,
 const XNKID *kid, const XNKEY *key, const s_session_member_identity *host,
 long count, const dword *identities, const long *values, const long *other_values,
 bool reserve, long timeout, const s_session_id *id, const void *extra);

// Copies the session's player identities into an aligned local table: by index with the count incremented after
// each copy when all players are taken, otherwise the stored entries in one copy whose byte size is bound to a
// const long & (that binding keeps the count in its register across the copy, as retail does).
// @retail 0x6fe90 standard
bool __stdcall session_state_joining_connect(c_session_state_joining *state, bool all_players, bool reserve)
{
 c_network_game_session *current = state->owner->session_a;
 c_network_game_session *joining = state->owner->session_c;
 long count = 0;
 network_session_close(joining);
 __declspec(align(8)) dword identities[16][3];
 memset(identities, 0, sizeof(identities));
 if (all_players)
 {
  for (long i = 0; i < 16; i++)
   if (current->player_mask & (1 << i))
   {
    memcpy(identities[count], &current->players[i], 12);
    count++;
   }
 }
 else
 {
  count = *(long *)((byte *)state + 0xb0);
  const long &bytes = count * 12;
  memcpy(identities, (byte *)state + 0xb4, bytes);
 }
 long first[16];
 long second[16];
 for (long j = 0; j < 16; j++)
 {
  first[j] = NONE;
  second[j] = NONE;
 }
 s_session_id id;
 memset(&id, 0, sizeof(id));
 if (network_session_join(joining, *(long *)((byte *)state + 0xac), *(long *)((byte *)state + 0x6c),
  (const XNKID *)((byte *)state + 0x70), (const XNKEY *)((byte *)state + 0x78),
  (const s_session_member_identity *)((byte *)state + 0x88), count, identities[0], first, second,
  reserve, g_network_configuration.join_reservation_time, &id, 0))
  return true;
 if (SESSION_STATE_IS_LIVE(current->state))
 {
  if (current->is_session_host())
   network_session_set_mode(current, 1);
 }
 *(long *)((byte *)state + 0x104) = 16;
 return false;
}

// Advances the joining of a machine that is in no session: connects, then watches the target.
// @retail 0x6fcc0
void session_state_joining_update_alone(c_session_state_joining *self)
{
 s_session_state_joining_view *state = (s_session_state_joining_view *)self;
 if (state->is_cancel_requested)
  state->join_result = 1;
 else if (!state->has_target_parameters)
  state->join_result = 1;
 else
 {
  if (!state->has_started_connection)
  {
   if (session_state_joining_connect(self, false, true))
    state->has_started_connection = true;
  }
  if (state->has_started_connection)
   session_state_joining_check_target(self);
 }
}

// Takes the target the leader set, asks it to admit all players of the party and goes to the next step.
// @retail 0x6f940
void session_state_joining_reserve_for_party(c_session_state_joining *self)
{
 s_session_state_joining_view *state = (s_session_state_joining_view *)self;
 c_network_game_session *session = state->owner->session_a;
 state->has_started_party_join = true;
 long value = session->state;
 if (value == 5 || value == 6 || value == 7 || value == 8)
 {
  if (session_state_is_live(session) && session->has_join_destination)
  {
   memcpy(&state->part, session->join_destination, 0x44);
   state->has_target_parameters = true;
   if (session_state_joining_connect(self, true, true))
    network_session_set_mode(session, 16);
  }
  else
   state->join_result = 16;
 }
 else
 {
  volatile long unused = value;
 }
}


bool network_session_players_match(c_network_game_session *session, c_network_game_session *other);

// Joins the target with the local players; the host waits until all players of the party are there.
// @retail 0x6fa60
void session_state_joining_transfer_party(c_session_state_joining *self)
{
 s_session_state_joining_view *state = (s_session_state_joining_view *)self;
 c_network_game_session *current = state->owner->session_a;
 c_network_game_session *joining = state->owner->session_c;
 state->has_started_party_join = true;
 if (current->type == 17)
 {
  if (current->is_session_host())
  {
   if (session_state_is_live(joining))
   {
    if (network_session_players_match(current, joining))
    {
     network_session_set_mode(current, 18);
     state->party_ready_time = g_network_time_is_fixed ? g_network_time_fixed_value : GetTickCount();
    }
    else if (network_clock_elapsed(state->party_transfer_start_time) > g_network_configuration.party_transfer_time)
     state->join_result = 16;
   }
   else
    state->join_result = 16;
  }
  else
  {
   if (!joining->state && session_state_is_live(current) &&
    network_session_get_data5ddc(current, &state->part))
   {
    long local = current->current_member;
    state->entry_count = 0;
    long i = 0;
    do
    {
     if ((current->player_mask & (1 << i)) && current->players[i].member_index == local)
     {
      memcpy(state->entries + state->entry_count * 12, &current->players[i], 12);
      state->entry_count++;
     }
     i++;
    } while (i < 16);
    state->has_target_parameters = true;
    session_state_joining_connect(self, false, false);
   }
  }
 }
}

// Enabling this queue processor currently changes shared call conventions.

// Advances the joining of a whole session to another one, by the step the session is in.
// @retail 0x6f700
void session_state_joining_update_with_party(c_session_state_joining *self)
{
 s_session_state_joining_view *state = (s_session_state_joining_view *)self;
 bool cancelled = state->is_cancel_requested;
 c_network_game_session *session = state->owner->session_a;
 if (cancelled)
 {
  bool local = false;
  if (session_state_is_live(session)) local = session->current_member == session->leader_index;
  if (local)
  {
   if (session->type == 1)
    state->join_result = 1;
   else
    session_state_joining_set_mode(self);
  }
  else
   goto failed;
 }
 else
 {
  switch (session->type)
  {
  case 15: session_state_joining_reserve_for_party(self); return;
  case 16: session_state_joining_request_host_mode(self); return;
  case 17: session_state_joining_transfer_party(self); return;
  case 18: session_state_joining_check_ready(self); return;
  }
  bool local = false;
  if (session_state_is_live(session)) local = session->current_member == session->leader_index;
  if (!local)
  {
   state->join_result = session->type == 1 ? 1 : 16;
   return;
  }
  if (!state->has_started_party_join)
  {
   session_state_joining_send_target(self);
   return;
  }
failed:
  state->join_result = 16;
 }
}
