// @flags /O2 /arch:SSE /Gr
/* The simulation watcher (s_simulation_world_owner, kept in g_simulation_session_tracker) follows the machines
   and players of the network session for the simulation world. It turns changes in the session into player updates,
   makes and releases views of remote machines and lets the world take the role of host or client that the session gives
   it. Each view tracks one connection. A channel is the network observer's link to a session member.
   An authority view follows the host. The watcher also tells the joining screen how far this machine has got, and
   finds the machines and players again after a game state is loaded.
   Start at simulation_watcher_update, at the end.

   The authority is the machine whose world decides what happens: the host, or this machine itself in a local game.
   A player's slot is a number from 0 to 15, which means the same in the session, the watcher and the world. A player
   handle has the slot in its low 16 bits. The bits above it are the salt, which changes when the slot gets a new player.
   Members are the session's machines. Machines are told apart by address, since their slots move when one leaves.

   A network game is synchronous or distributed. In a synchronous game the host sends tick updates without the
   running flag or actor controls. The client applies the updates but skips the running part of each tick.
   In a distributed game the host sends changes to individual entities.
   On the authority a player is confirmed once the watcher and all clients that take part know the player. */

#include "base_definitions.h"
#include <string.h>
#include "simulation_view_records.h"
#include "simulation_controller_action.h"
#include "simulation_event_dispatch_and_controls.h"
#include "globals.h"
#include "game_loop.h"
#include "game_state_modules.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "session_channel_observer.h"

#include "simulation_session_tracking.h"
#include "loading.h"
#include "cache_copy_requests.h"
#include "link_connection.h"
#include "record_pool.h"
#include "simulation_player_updates.h"
#include "simulation_world_and_updates.h"
#include "network_session_host_and_peers.h"
#include "player_lifecycle.h"
#include "network_memory_dispose.h"
#include "simulation_remote_machine_view.h"
#include "texture_cache_bitmaps.h"
#include "network_session_leader_query.h"
#include "network_session_state_queries.h"
#include "network_session_leave_query.h"
#include "game_option_records.h"

enum
{
	k_latest_departure_time = 0x7fffffff  /* The search for the earliest departure starts at this maximum tick value. */
};

CHECK_OFFSET(XNADDR, abEnet, 0xa);
CHECK_OFFSET(s_network_observer, owners, 0x14);
CHECK_SIZE(s_network_observer_owner, 0x24);

/* Returns the session's list of machines and players, or null while the session is unused or has no list yet.
   The session stores the list inline starting at membership_version. */
static inline s_network_session_membership *watcher_session_membership(c_network_game_session *session)
{
	s_network_session_membership *result = 0;
	if (session->state && session->membership_version != NONE)
		result = (s_network_session_membership *)&session->membership_version;
	return result;
}

/* Tells the world the address of this machine. */
static inline void simulation_world_set_local_address(c_simulation_world_state *world, const s_machine_address *address)
{
	world->local_address = *address;
	world->has_local_address = 1;
}

// Fills the watcher's machine list from the network session, or from the game options if the game has no session, and
// finds the local machine in it. The options may give no valid local address or one that matches no machine. Then
// local_member_index stays NONE and the world keeps the local machine it had.
// machine_addresses holds six-byte Ethernet addresses (s_machine_address, a part of XNADDR) as 32-bit words for copying.
// @retail 0x83000
void simulation_watcher_initialize_machines(s_simulation_world_owner *watcher)
{
	// The running game stores its options starting at game_mode.
	s_game_options *options = (s_game_options *)&g_current_game->game_mode;
	if (g_current_game->game_mode == _game_mode_campaign_level || g_current_game->game_mode == _game_mode_multiplayer)
	{
		c_network_game_session *session = 0;
		if (g_network_subsystems_running && network_session_manager_get_any_session(&session) &&
			watcher_session_membership(session))
			watcher->session = session;
	}
	// The watcher owns the simulation channels for this session.
	if (watcher->session)
	{
		s_network_session_membership *membership = 0;
		long local = NONE;
		s_network_observer *observer = 0;
		if (watcher->session->state && watcher->session->membership_version != NONE)
		{
			local = watcher->session->local_member_index;
			membership = (s_network_session_membership *)&watcher->session->membership_version;
		}
		if (g_session_lifecycle_state.initialized)
			observer = (s_network_observer *)g_session_lifecycle_state.observer;
		watcher->observer = observer;
		// The cast is right because the watcher is built as a c_lifecycle_watcher, which has the methods of a channel owner.
		observer->owners[_simulation_channel_owner].channel_owner = (c_network_channel_owner *)watcher;
		observer->owners[_simulation_channel_owner].key_index = NONE;
		observer->owners[_simulation_channel_owner].uses_local_addresses = NONE;

		// The session packs members into consecutive slots.
		dword mask = (1 << membership->member_count) - 1;
		s_machine_address machines[k_machine_mask_bits];
		memset(machines, 0, sizeof(machines));
		for (long i = 0; i < membership->member_count; i++)
			machines[i] = membership->members[i].identity.machine;
		watcher->machine_update_number = watcher->session->membership_change_count;
		watcher->membership_version = membership->version;
		watcher->machine_mask = mask;
		watcher->local_member_index = local;
		memcpy(watcher->machine_addresses, machines, sizeof(machines));
		simulation_world_set_local_address(watcher->world, &((s_machine_address *)watcher->machine_addresses)[local]);
		watcher->world->local_member_index = watcher->local_member_index;
		watcher->has_machine_changes = true;
		watcher->needs_player_acknowledgment = true;
	}
	else
	{
		// The options give the local machine's address apart from the list. The last occupied slot with that address
		// counts.
		watcher->machine_mask = options->machine_mask;
		memcpy(watcher->machine_addresses, options->machines, sizeof(options->machines));
		watcher->has_machine_changes = false;
		watcher->local_member_index = NONE;
		if (options->local_machine_valid)
		{
			for (long i = 0; i < k_machine_mask_bits; i++)
			{
				if ((watcher->machine_mask & (1 << i)) &&
					!memcmp(&((s_machine_address *)watcher->machine_addresses)[i],
						&options->local_machine, sizeof(s_machine_address)))
					watcher->local_member_index = i;
			}
		}
		if (watcher->local_member_index != NONE)
		{
			simulation_world_set_local_address(watcher->world,
				&((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index]);
			watcher->world->local_member_index = watcher->local_member_index;
		}
	}
}

// Returns how far this machine has come in joining (e_connection_stage), for the joining screen. A local game comes
// first, then a map that is still being copied, then the world's connection state and last the session's state.
// The stage is _connection_stage_none if none of them gives one, and always without a world, even with a session.
// @retail 0x83db0
long simulation_watcher_get_connection_stage(s_simulation_world_owner *watcher)
{
	long result = _connection_stage_none;
	if (watcher->world)
	{
		// A local game needs neither a map transfer nor a network connection here.
		if (watcher->world->role == _world_local)
		{
			result = _connection_stage_local_game;
			goto done;
		}
		// Giving up on the copy, like finding the map cached, ends the wait for the cache.
		if (g_loading_awaited_map_name)
		{
			long location = map_location_get(g_loading_awaited_map_name);
			if (location != _map_location_cached && location != _map_location_failed)
			{
				result = _connection_stage_waiting_for_map;
				goto done;
			}
		}
		// Only in a game or match do we check the world and session connection states.
		if (g_session_lifecycle_state.initialized &&
			(g_session_lifecycle_state.state == _session_manager_state_in_game ||
				g_session_lifecycle_state.state == _session_manager_state_in_match))
		{
			c_simulation_world_state *world = watcher->world;
			if (world->role != _world_synchronous_client && world->role != _world_distributed_client)
			{
				switch (world->connection_state)
				{
				case _world_connection_joining:
					result = _connection_stage_hosting;
					break;
				case _world_connection_suspending:
					result = _connection_stage_host_handoff;
					break;
				case _world_connection_suspended:
					result = _connection_stage_disbanding;
					break;
				case _world_connection_running:
					result = _connection_stage_running;
					break;
				}
				if (result)
					goto done;
			}
			else
			{
				switch (world->connection_state)
				{
				case _world_connection_suspended:
					result = _connection_stage_leaving;
					break;
				case _world_connection_running:
					result = _connection_stage_running;
					break;
				case _world_connection_joining:
					result = _connection_stage_joining_world;
					break;
				}
				if (result)
					goto done;
			}
			// Until the world has a stage, show the underlying session transition.
			if (watcher->session)
			{
				switch (watcher->session->state)
				{
				case _network_session_state_joining:
					result = _connection_stage_joining_session;
					break;
				case _network_session_state_leaving_join:
					result = _connection_stage_leaving_join;
					break;
				case _network_session_state_established:
					result = _connection_stage_in_session;
					break;
				case _network_session_state_leaving:
					result = _connection_stage_leaving;
					break;
				case _network_session_state_hosting:
					result = _connection_stage_hosting;
					break;
				case _network_session_state_disbanding:
					result = _connection_stage_disbanding;
					break;
				case _network_session_state_host_handoff:
					result = _connection_stage_host_handoff;
					break;
				case _network_session_state_host_transition:
					result = _connection_stage_host_transition;
					break;
				case _network_session_state_election:
					result = _connection_stage_election;
					break;
				}
				if (result)
					goto done;
			}
		}
	}
done:
	return result;
}

// Returns true and copies the player and machine lists when an acknowledgment is due or force is set.
// Copies the machine mask and addresses, the player keys and two player masks, one for all occupied slots
// and one for players still in the game. Clears the request for an acknowledgment, the message in which
// a client tells the host which players it knows. Otherwise returns false and leaves the outputs untouched.
// @retail 0x83a40
bool simulation_watcher_get_players(s_simulation_world_owner *watcher, long *machine_mask, dword *player_mask,
	dword *in_game_mask, dword *machine_addresses, t_player_key *keys, bool force)
{
	bool result = false;

	if (force || watcher->needs_player_acknowledgment)
	{
		*machine_mask = watcher->machine_mask;
		memcpy(machine_addresses, watcher->machine_addresses, sizeof(watcher->machine_addresses));
		*player_mask = watcher->players.player_mask;
		*in_game_mask = simulation_player_collection_get_active_mask(&watcher->players);
		memset(keys, 0, k_player_control_count * sizeof(keys[0]));
		for (long i = 0; i < k_player_control_count; i++)
		{
			if (watcher->players.player_mask & (1 << i))
				memcpy(keys[i], watcher->players.players[i].key, sizeof(keys[i]));
		}
		watcher->needs_player_acknowledgment = false;
		result = true;
	}
	return result;
}

/* Returns the last slot with this address in the watcher's list, or NONE. */
// @retail 0x83b80
long simulation_watcher_find_machine(const s_simulation_world_owner *watcher, const s_machine_address *address)
{
	long result = NONE;
	for (long i = 0; i < k_machine_mask_bits; i++)
	{
		if ((watcher->machine_mask & (1 << i)) &&
			!memcmp(&((const s_machine_address *)watcher->machine_addresses)[i], address, sizeof(s_machine_address)))
			result = i;
	}
	return result;
}

/* A player of the session (s_network_session_player) as the watcher reads it. The user ID and its flags form one key,
   and the assigned properties appear as configuration words. */
struct s_simulation_session_player
{
	t_player_key key;
	long machine_index;     /* the session member whose machine the player is on */
	long user_index;        /* the player's user slot on that machine, 0 to 3 */
	long controller_index;  /* NONE until the player supplies settings */
	byte requested_properties[sizeof(s_player_properties)];
	dword configuration[k_player_configuration_words];
	long voice_flags;
};

CHECK_SIZE(s_simulation_session_player, sizeof(s_network_session_player));
CHECK_OFFSET(s_simulation_session_player, user_index, 0x10);
CHECK_OFFSET(s_simulation_session_player, controller_index, 0x14);
CHECK_OFFSET(s_simulation_session_player, configuration, 0xa8);

/* Returns true if the session's slot is empty or its player differs from the watcher's in key, machine address,
   user slot or controller index. A new configuration does not count. */
// @retail 0x83c20
bool simulation_player_changed(const s_machine_address *machines, dword player_mask,
	const s_simulation_session_player *players, long player_index, const s_simulation_watcher_player *player)
{
	bool result = true;
	if (player_mask & (1 << player_index))
	{
		const s_simulation_session_player *session_player = &players[player_index];
		if (!memcmp(player->key, session_player->key, sizeof(player->key)) &&
			!memcmp(&player->machine, &machines[session_player->machine_index], sizeof(s_machine_address)) &&
			player->user_index == session_player->user_index &&
			player->controller_index == session_player->controller_index)
		{
			result = false;
		}
	}
	return result;
}

/* Finds out how to make room for a player at player_index. The caller swaps that slot with *slot, unless *slot is NONE
   or player_index itself. Then it removes whoever is at player_index if *remove_occupant is true.
   A returning player gets back the last record with the same key. Otherwise a departed occupant moves
   to a free slot, or the earliest departure loses its record if all slots are full. */
// @retail 0x83c90
void simulation_player_collection_find_slot(const s_simulation_player_collection *collection,
	long player_index, const t_player_key *key, long *slot, bool *remove_occupant)
{
	long slot_index;
	long returning_player_slot = NONE;
	*remove_occupant = (collection->player_mask & (1 << player_index)) != 0;
	*slot = NONE;

	dword bit = 1 << player_index;
	slot_index = 0;
	dword player_mask = collection->player_mask;
	for (; slot_index < k_player_control_count; slot_index++)
	{
		const s_simulation_watcher_player *player = &collection->players[slot_index];
		if ((player_mask & (1 << slot_index)) && player->has_left_game && !memcmp(player->key, key, sizeof(t_player_key)))
			returning_player_slot = slot_index;
	}
	if (returning_player_slot == player_index)
	{
		*remove_occupant = false;
	}
	else if (returning_player_slot != NONE)
	{
		*slot = returning_player_slot;
		*remove_occupant = false;
	}
	else if ((player_mask & bit) && collection->players[player_index].has_left_game)
	{
		long earliest = k_latest_departure_time;
		for (long i = 0; i < k_player_control_count; i++)
		{
			if (!(collection->player_mask & (1 << i)))
			{
				*slot = i;
				*remove_occupant = false;
				return;
			}
			if (collection->players[i].has_left_game && collection->players[i].time < earliest)
			{
				*slot = i;
				earliest = collection->players[i].time;
			}
		}
	}
}

/* Tells whether the watcher's current list has a machine with this address. */
static __forceinline bool watcher_machine_present(const s_simulation_world_owner *watcher,
	const s_machine_address *address)
{
	for (long i = 0; i < k_machine_mask_bits; i++)
	{
		if ((watcher->machine_mask & (1 << i)) &&
			!memcmp(&((const s_machine_address *)watcher->machine_addresses)[i], address, sizeof(s_machine_address)))
			return true;
	}
	return false;
}

/* Returns the world's player in this slot, or null if the slot is empty or out of range.
   Pass the slot alone. world_player_get also accepts a player index with upper bits that
   distinguish successive occupants of the slot (the salt). */
static __forceinline s_simulation_world_player *simulation_world_player_try_get(c_simulation_world_state *world,
	long index)
{
	s_simulation_world_player *result = 0;
	if (index >= 0 && index < sizeof(world->players) / sizeof(world->players[0]))
	{
		s_simulation_world_player *player = &world->players[index];
		if (player->player_index != NONE)
			result = player;
	}
	return result;
}

// Marks the watcher's players whose machine address is missing from the current list as having left. On the authority
// it also invalidates their world slots, if occupied, so that they cannot be confirmed again.
// The game finds departures on its own in players_set_machines when it receives the list. It goes by each player's
// machine index and skips players without one.
// Resets player_update_number so the watcher checks the session's players again.
// @retail 0x84270
void simulation_watcher_update_machines(s_simulation_world_owner *watcher)
{
	for (long i = 0; i < k_player_control_count; i++)
	{
		s_simulation_watcher_player *player = &watcher->players.players[i];
		if ((watcher->players.player_mask & (1 << i)) && !player->has_left_game &&
			!watcher_machine_present(watcher, &player->machine))
		{
			s_simulation_player_update update;
			update.type = _player_change_leave;
			update.player_index = i;
			memcpy(update.key, player->key, sizeof(update.key));
			simulation_player_collection_apply_update(&watcher->players, &update);

			c_simulation_world_state *world = watcher->world;
			if (world->role != _world_synchronous_client && world->role != _world_distributed_client)
			{
				long index = i & k_player_slot_mask;
				if (simulation_world_player_try_get(world, index) != 0)
				{
					s_simulation_world_player *world_player = &world->players[i];
					if (world_player->is_confirmed)
						world_player->is_confirmed = false;
					world_player->is_invalidated = true;
				}
			}
		}
	}
	watcher->checked_machine_mask = watcher->machine_mask;
	memcpy(watcher->checked_machine_addresses, watcher->machine_addresses, sizeof(watcher->checked_machine_addresses));
	watcher->player_update_number = NONE;
}

// Returns true if the watcher slot holds an active player with this key.
// player_index is used as it is, so it has to be a valid slot. A handle with a salt would read past the array.
// @retail 0x83bd0
bool simulation_watcher_player_valid(long player_index, const s_simulation_world_owner *watcher, const t_player_key *key)
{
	bool result = false;
	if (watcher->players.player_mask & (1 << player_index))
	{
		const s_simulation_watcher_player *player = &watcher->players.players[player_index];
		if (!memcmp(key, player->key, sizeof(t_player_key)) && !player->has_left_game)
			result = true;
	}
	return result;
}

/* Starts the watcher over, without machines and players. */
// @retail 0x82fa0
void simulation_watcher_reset(s_simulation_world_owner *watcher)
{
	watcher->machine_update_number = NONE;
	watcher->membership_version = NONE;
	watcher->player_update_number = NONE;
	watcher->local_member_index = NONE;
	watcher->machine_mask = 0;
	memset(watcher->machine_addresses, 0, sizeof(watcher->machine_addresses));
	watcher->has_machine_changes = false;
	simulation_player_collection_clear(&watcher->players);
	watcher->checked_machine_mask = 0;
	memset(watcher->checked_machine_addresses, 0, sizeof(watcher->checked_machine_addresses));
	watcher->needs_player_acknowledgment = true;
}

/* Rebuilds the watcher's players, and the machine list last checked for departures, from the game's own lists.
   The current machine list stays unchanged. An acknowledgment of the players becomes due, but the next
   check of the session's players cancels it if it finds no changes. That check does not wait for a new change.
   On the authority every player loses the confirmation. simulation_world_confirm_players gives it back to those who
   still qualify. Inlining is off to match the original's code. */
#pragma auto_inline(off)
// @retail 0x83510
void simulation_watcher_rebuild_players(s_simulation_world_owner *watcher)
{
	simulation_player_collection_clear(&watcher->players);
	simulation_player_collection_build(&watcher->players);
	s_players_globals *game_players = (s_players_globals *)g_local_player_assignments;
	watcher->checked_machine_mask = game_players->machine_valid_mask;
	memcpy(watcher->checked_machine_addresses, game_players->machine_addresses, sizeof(watcher->checked_machine_addresses));
	watcher->player_update_number = NONE;
	watcher->needs_player_acknowledgment = true;
	c_simulation_world_state *world = watcher->world;
	if (world->role != _world_synchronous_client && world->role != _world_distributed_client)
		simulation_world_unconfirm_players(world);
}
#pragma auto_inline(on)

/* Invalidates the world slot of a player who left and takes back the confirmation. The slot cannot be confirmed
   again until its controller is set up again, even for the same player. Only the authority does this, and only
   for an occupied slot.
   player_index is a slot without a salt. Nothing checks here that the occupant is the player who left. */
// @retail 0x83570
void simulation_watcher_invalidate_player(s_simulation_world_owner *watcher, long player_index)
{
	c_simulation_world_state *world = watcher->world;
	if (world->role != _world_synchronous_client && world->role != _world_distributed_client)
	{
		if (world_player_get(world, player_index))
		{
			s_simulation_world_player *player = &world->players[player_index];
			if (player->is_confirmed)
				player->is_confirmed = false;
			player->is_invalidated = true;
		}
	}
}

/* Returns true if the watcher has changes for the next tick: a new machine list, even without a session, or a
   live in-game session whose membership change count differs from player_update_number. That number is the count at
   the last player check. Functions here set it to NONE to force another check without a new change.
   Returns false without a world or on a synchronous client, which gets changes in queued ticks. */
// @retail 0x835c0
bool simulation_watcher_changed(s_simulation_world_owner *watcher)
{
	bool result = false;
	c_simulation_world_state *world = watcher->world;
	if (world && world->role != _world_synchronous_client)
	{
		if (watcher->has_machine_changes)
			result = true;
		c_network_game_session *session = watcher->session;
		if (session && SESSION_STATE_IS_LIVE(session->state) && session->session_mode == _network_session_mode_in_game &&
			watcher->player_update_number != session->membership_change_count)
			result = true;
	}
	return result;
}

void simulation_view_open_channel(c_simulation_view *view,
	s_network_observer *observer, const XNADDR *address, long channel_index);

// Creates a view of the remote machine and returns true if it attaches the view to the channel.
// Both the observer channel and its link must be established. The view type names the remote machine's role.
// Each session member starts with its identity, the full XNADDR passed here.
// The address is read through a volatile pointer to match the original's code.
// @retail 0x84630
bool simulation_watcher_create_view(long channel_index, s_simulation_world_owner *watcher,
	long machine_index, const XNADDR *address)
{
	bool result = false;
	c_simulation_world_state *world = watcher->world;
	if (world->view_creation_enabled && channel_index != NONE &&
		network_session_channel_has_member(watcher->session, channel_index))
	{
		s_network_observer_channel *channel = &(watcher->observer)->channels[channel_index];
		if (channel->state == _network_observer_channel_state_established)
		{
			// The link_connection_get lookup is written out to match the original's code.
			s_link_connection *connection = &((s_link_connection *)g_link_connections)[channel->connection_index];
			if (connection->state == _link_connection_state_established)
			{
				// A host expects a client, and a client expects the host.
				short type;
				switch (world->role)
				{
				case _world_synchronous_authority:
					type = _view_synchronous_client;
					break;
				case _world_distributed_authority:
					type = _view_distributed_client;
					break;
				case _world_synchronous_client:
					type = _view_synchronous_authority;
					break;
				case _world_distributed_client:
					type = _view_distributed_authority;
					break;
				default:
					__assume(0);
				}
				s_machine_address machine =
					*(const s_machine_address *)(*(const XNADDR *const volatile *)&address)->abEnet;
				simulation_world_create_view(type, &machine, machine_index, 0);
				// Only the host needs an address to distinguish its views.
				world = watcher->world;
				c_simulation_view *view;
				if (simulation_world_has_authority(world))
					view = simulation_world_find_view_by_address(world, &machine);
				else
					view = simulation_world_get_authority_view(world);
				if (view)
				{
					simulation_view_open_channel(view, watcher->observer, address, channel_index);
					result = true;
				}
			}
		}
	}
	return result;
}

CHECK_SIZE(s_network_session_member_state, 0x14);
CHECK_OFFSET(c_network_game_session, member_states, 0x72dc);
CHECK_OFFSET(s_network_session_member_state, has_channel, 1);
CHECK_OFFSET(s_network_session_member_state, channel_index, 4);

// Maintains the client's view of the host and returns false only when the world has given up.
// A missing or failed view disconnects the world. If the world can retry and has no view,
// it tries to open one on the host's channel. A missing channel can wait for another update.
// @retail 0x84560
bool simulation_watcher_update_authority_view(s_simulation_world_owner *watcher)
{
	c_simulation_view *view = 0;
	s_view_iterator iterator = { k_authority_view_mask, 0 };
	world_next_view(watcher->world, &iterator, &view);
	if (!view || view->failure_reason)
		simulation_world_disconnect(watcher->world);

	if (watcher->world->connection_state != _world_connection_gave_up)
	{
		view = 0;
		iterator.mask = k_authority_view_mask;
		iterator.index = 0;
		world_next_view(watcher->world, &iterator, &view);
		if (!view)
		{
			c_network_game_session *session = watcher->session;
			long member = session->host_member_index;
			long channel = NONE;
			if (member >= 0 && member < session->member_count)
			{
				// Read has_channel and channel_index from session->member_states[member].
				// The host lookup uses byte addressing to match the original's code.
				byte *entry = (byte *)session + (long)offsetof(c_network_game_session, member_states) +
					member * (long)sizeof(s_network_session_member_state);
				if (entry[offsetof(s_network_session_member_state, has_channel)])
					channel = *(long *)(entry + (long)offsetof(s_network_session_member_state, channel_index));
			}
			simulation_watcher_create_view(channel, watcher, member, (const XNADDR *)&session->members[member].identity);
		}
		return true;
	}
	return false;
}

/* Fills one player update. Departures and removals use the watcher's player, additions and
   settings use the session's player. Only an addition uses the machine address.
   simulation_player_collection_swap fills the remaining kind, a swap. */
static __forceinline void player_update_set(s_simulation_player_update *update, long type, long player_index,
	const s_simulation_watcher_player *player, const s_simulation_session_player *session_player,
	const s_machine_address *machine)
{
	switch (type)
	{
	case _player_change_leave:
	case _player_change_remove:
		update->type = type;
		update->player_index = player_index;
		memcpy(update->key, player->key, sizeof(update->key));
		break;
	case _player_change_add:
	{
		long controller_index = session_player->controller_index;
		long user_index = session_player->user_index;
		update->player_index = player_index;
		update->type = type;
		memcpy(update->key, session_player->key, sizeof(update->key));
		update->machine = *machine;
		update->has_left_game = false;
		update->user_index = user_index;
		update->controller_index = controller_index;
		memcpy(update->configuration, session_player->configuration, sizeof(update->configuration));
		break;
	}
	case _player_change_configuration:
		update->player_index = player_index;
		update->type = type;
		memcpy(update->key, session_player->key, sizeof(update->key));
		memcpy(update->configuration, session_player->configuration, sizeof(update->configuration));
		break;
	}
}

/* Removes the player from a slot of the watcher and fills the update for it, which keeps the old key. */
static __forceinline void collection_remove_player(s_simulation_player_collection *collection,
	long player_index, s_simulation_player_update *update)
{
	player_update_set(update, _player_change_remove, player_index, &collection->players[player_index], NULL, NULL);
	simulation_player_collection_apply_update(collection, update);
}

/* Adds a session player to the same slot of the watcher and appends the updates for it. The addition always comes
   last. A swap and a removal come before it if simulation_player_collection_find_slot asks for them, which an empty
   slot does only when the player has a saved record elsewhere. */
static __forceinline void watcher_player_add(s_simulation_world_owner *watcher,
	long player_index, const s_simulation_session_player *session_player,
	const s_machine_address *machine, long *count, s_simulation_player_update *updates)
{
	s_simulation_player_update *update;
	long slot;
	bool remove_occupant;
	simulation_player_collection_find_slot(&watcher->players, player_index, &session_player->key, &slot, &remove_occupant);
	if (slot != NONE && slot != player_index)
		simulation_player_collection_swap(&watcher->players, player_index, &updates[++*count - 1], slot);
	if (remove_occupant)
		collection_remove_player(&watcher->players, player_index, &updates[++*count - 1]);
	update = &updates[++*count - 1];
	player_update_set(update, _player_change_add, player_index, NULL, session_player, machine);
	simulation_player_collection_apply_update(&watcher->players, update);
}

// Brings the watcher's players into line with the session and appends an update to updates for each change.
// Checks only a live in-game session whose change count differs from the watcher's player_update_number.
// Resetting that number to NONE forces another check.
// Records departures before applying configuration changes and adding players to the watcher.
// Skips a new player if the session has no controller index for that player yet.
// Also skips the player if another active player on the same machine already uses
// that user slot or controller index.
// @retail 0x83610
void __stdcall simulation_watcher_collect_player_updates(s_simulation_world_owner *watcher,
	long *count, s_simulation_player_update *updates)
{
	long initial_count = *count;
	c_network_game_session *session = watcher->session;
	if (session && SESSION_STATE_IS_LIVE(session->state) && session->session_mode == _network_session_mode_in_game &&
		watcher->player_update_number != session->membership_change_count)
	{
		s_machine_address machines[k_machine_mask_bits];
		for (long i = 0; i < session->member_count; i++)
			machines[i] = session->members[i].identity.machine;

		// The watcher records departures before it reuses any slots.
		for (long i = 0; i < k_player_control_count; i++)
		{
			s_simulation_watcher_player *player = &watcher->players.players[i];
			if ((watcher->players.player_mask & (1 << i)) && !player->has_left_game &&
				simulation_player_changed(machines, session->player_mask,
					(const s_simulation_session_player *)session->players, i, player))
			{
				s_simulation_player_update *update = &updates[++*count - 1];
				player_update_set(update, _player_change_leave, i, player, NULL, NULL);
				simulation_player_collection_apply_update(&watcher->players, update);
				simulation_watcher_invalidate_player(watcher, i);
			}
		}

		// Existing players need only their changed properties. New arrivals need a free controller.
		for (long i = 0; i < k_player_control_count; i++)
		{
			if (!(session->player_mask & (1 << i)))
				continue;
			const s_simulation_session_player *session_player = (const s_simulation_session_player *)&session->players[i];
			s_simulation_watcher_player *player = &watcher->players.players[i];
			s_simulation_player_update *update;
			if ((watcher->players.player_mask & (1 << i)) && !player->has_left_game)
			{
				if (!memcmp(session_player->configuration, player->configuration, sizeof(player->configuration)))
					continue;
				update = &updates[++*count - 1];
				player_update_set(update, _player_change_configuration, i, NULL, session_player, NULL);
				simulation_player_collection_apply_update(&watcher->players, update);
			}
			else
			{
				const s_machine_address *machine = &machines[session_player->machine_index];
				if (session_player->controller_index == NONE)
					continue;
				// Two players on one machine cannot share a user slot or controller.
				bool conflict = false;
				for (long j = 0; j < k_player_control_count; j++)
				{
					const s_simulation_watcher_player *other = &watcher->players.players[j];
					if ((watcher->players.player_mask & (1 << j)) && !other->has_left_game &&
						!memcmp(&other->machine, machine, sizeof(*machine)) &&
						(other->user_index == session_player->user_index ||
							other->controller_index == session_player->controller_index))
					{
						conflict = true;
						break;
					}
				}
				if (conflict)
					continue;
				watcher_player_add(watcher, i, session_player, machine, count, updates);
			}
		}
		watcher->player_update_number = watcher->session->membership_change_count;
		watcher->needs_player_acknowledgment = *count > initial_count;
	}
}

// Restores the local machine and rebuilds the watcher's players from the loaded game state.
// Normally it looks up the world's local address in the saved machine list. If the list lacks it, the game has no
// local machine. With k_load_local_machine_only this machine becomes the only one, in slot zero. It gets the local
// address saved in the game state, or an all-zero address if the game state marks that as invalid.
// @retail 0x83370
void __stdcall simulation_watcher_after_game_state_load(void *watcher_address, dword flags)
{
	s_simulation_world_owner *watcher = (s_simulation_world_owner *)watcher_address;
	if (!(flags & k_load_local_machine_only))
	{
		s_players_globals *game_players = (s_players_globals *)g_local_player_assignments;
		dword mask = game_players->machine_valid_mask;
		const s_machine_address *machines = game_players->machine_addresses;
		c_simulation_world_state *world = watcher->world;
		s_machine_address addresses[k_machine_mask_bits];
		s_machine_address local = world->local_address;
		long index = NONE;
		memcpy(addresses, machines, sizeof(addresses));
		for (long i = 0; i < k_machine_mask_bits; i++)
			if ((mask & (1 << i)) && !memcmp(&addresses[i], &local, sizeof(local)))
				index = i;
		if (index == NONE)
			players_set_local_machine(0);
		else
			players_set_local_machine(&addresses[index]);
		watcher->has_machine_changes = true;
		simulation_watcher_rebuild_players(watcher);
	}
	else
	{
		s_players_globals *game_players = (s_players_globals *)g_local_player_assignments;
		bool valid = game_players->local_machine_valid;
		s_machine_address local;
		if (valid)
			local = game_players->local_machine_address;
		watcher->machine_mask = 1;
		watcher->local_member_index = 0;
		memset(watcher->machine_addresses, 0, sizeof(watcher->machine_addresses));
		if (valid)
			((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index] = local;
		simulation_world_set_local_address(watcher->world,
			&((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index]);
		watcher->world->local_member_index = watcher->local_member_index;
		players_set_machines(watcher->machine_mask, (s_machine_address *)watcher->machine_addresses);
		players_set_local_machine(&((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index]);
		watcher->has_machine_changes = false;
		simulation_watcher_rebuild_players(watcher);
	}
}

/* These destructors take apart a view's control, event and entity channels and its packet client. They have nothing to
   do. They are defined here so that releasing a view destroys its parts in place, as in the original. */
inline c_control_replicator::~c_control_replicator()
{
}
inline c_replication_event_channel::~c_replication_event_channel()
{
}
inline c_replication_entity_channel::~c_replication_entity_channel()
{
}
inline c_replication_packet_client::~c_replication_packet_client()
{
}

// Maintains the host's views of its clients and returns true unless the world has given up.
// Releases failed views in any case, but tries to open missing ones only if the world has not given up.
// If a view cannot open yet, the host can try again on the next update.
// The current view pointer reuses the space for the unused current_member argument to match the original's code. The
// loop reads the local member from the session.
// @retail 0x843f0
bool __stdcall simulation_watcher_update_client_views(s_simulation_world_owner *watcher, long current_member)
{
	c_simulation_view **view_address = (c_simulation_view **)&current_member;
	// Only machines with surviving views count as present.
	dword present = 0;
	s_view_iterator iterator;
	iterator.mask = NONE;  // Every view type has its bit set.
	iterator.index = 0;
	while (world_next_view(watcher->world, &iterator, view_address))
	{
		c_simulation_view *view = *view_address;
		if (view->failure_reason)
		{
			if (view->type)
			{
				if (view->channel_index != NONE)
					simulation_view_close_channel(view);
				if (view->world)
					view->detach();
				view->type = _view_unused;
			}
			c_replication_view_storage *storage = (c_replication_view_storage *)view->data;
			long index = view->datum_index;
			record_pool_release((s_record_pool *)g_simulation_views, index);
			if (storage)
			{
				storage->~c_replication_view_storage();
				record_pool_release((s_record_pool *)g_simulation_distributed_views, index);
			}
		}
		else
			present |= 1 << view->machine_index;
	}

	// The host tries new and replacement views in session order.
	if (watcher->world->connection_state != _world_connection_gave_up)
	{
		c_network_game_session *session = watcher->session;
		long local = session->local_member_index;
		for (long i = 0; i < session->member_count; i++)
		{
			if (i != local && !(present & (1 << i)))
			{
				long channel = NONE;
				c_network_game_session *current = watcher->session;
				if (i >= 0 && i < current->member_count)
				{
					s_network_session_member_state *entry = &current->member_states[i];
					if (entry->has_channel)
						channel = entry->channel_index;
				}
				simulation_watcher_create_view(channel, watcher, i, (const XNADDR *)&session->members[i].identity);
			}
		}
		return true;
	}
	return false;
}

/* Returns the first slot in the mask whose machine has this address, or NONE. */
static __forceinline long watcher_find_current_machine(dword mask,
	const s_machine_address *machines, s_machine_address address)
{
	for (long i = 0; i < k_machine_mask_bits; i++)
		if ((mask & (1 << i)) && !memcmp(&machines[i], &address, sizeof(address)))
			return i;
	return NONE;
}

// Takes over the session's members as the new machine list and returns true, also if change_count shows that the
// watcher has this list already. Moves the views to the machines' new slots and releases the views of departed
// machines. On the authority it also invalidates the confirmed players of those machines.
// A new list without the local machine changes nothing and returns false.
// @retail 0x83f00
bool __stdcall simulation_watcher_apply_membership(s_simulation_world_owner *watcher, long change_count,
	long count, long membership_version, const s_session_member *members)
{
	bool result = true;
	if (!(watcher->machine_update_number == change_count))
	{
		// The views stay unchanged if the new list omits this machine.
		dword mask = (1 << count) - 1;
		s_machine_address machines[k_machine_mask_bits];
		memset(machines, 0, sizeof(machines));
		for (long i = 0; i < count; i++)
			machines[i] = members[i].identity.machine;
		c_simulation_world_state *world = watcher->world;
		long local = watcher_find_current_machine(mask, machines, world->local_address);
		if (local == NONE)
		{
			result = false;
			goto done;
		}
		if (local != world->local_member_index)
			world->local_member_index = local;

		// Addresses identify machines even when a departure shifts the remaining members down a slot.
		c_simulation_view *view;
		s_view_iterator iterator;
		iterator.mask = NONE;  // Every view type has its bit set.
		iterator.index = 0;
		while (world_next_view(watcher->world, &iterator, &view))
		{
			long member = watcher_find_current_machine(mask, machines, view->address);
			if (member == NONE)
			{
				if (view->type)
				{
					if (view->channel_index != NONE)
						simulation_view_close_channel(view);
					if (view->world)
					{
						// Only the view of a synchronous client can hold a join buffer. This memory from the texture
						// cache holds the saved game on its way to the client. It goes back to the cache before the
						// view is detached.
						if (view->type == _view_synchronous_client && view->buffer)
						{
							view->join_queue.size = 0;
							view->join_queue.data = 0;
							texture_cache_take_back_block((long)view->buffer);
							view->buffer = 0;
							view->buffer_size = 0;
						}
						c_simulation_world_state *previous_world = view->world;
						previous_world->views[view->world_index] = 0;
						previous_world->view_count--;
						view->world_index = NONE;
						view->world = 0;
					}
					view->type = _view_unused;
				}
				c_replication_view_storage *storage = (c_replication_view_storage *)view->data;
				long index = view->datum_index;
				record_pool_release((s_record_pool *)g_simulation_views, index);
				if (storage)
				{
					storage->~c_replication_view_storage();
					record_pool_release((s_record_pool *)g_simulation_distributed_views, index);
				}
			}
			else if (member != view->machine_index)
				view->machine_index = member;
		}

		// Revoke confirmation and invalidate confirmed slots whose machines disappeared.
		// The cast reads the world slot as an s_simulation_controller, which has the machine address as a field of its
		// own. The world's record keeps the address and two unused bytes in one array.
		world = watcher->world;
		if (world->role != _world_synchronous_client && world->role != _world_distributed_client)
		{
			for (long i = 0; i < k_player_control_count; i++)
			{
				world = watcher->world;
				s_simulation_world_player *player = &world->players[i & k_player_slot_mask];
				if (player->player_index != NONE && player->is_confirmed &&
					watcher_find_current_machine(mask, machines,
						((s_simulation_controller const *)&world->players[i])->machine) == NONE)
				{
					if (world->players[i].is_confirmed)
						world->players[i].is_confirmed = false;
					world->players[i].is_invalidated = true;
				}
			}
		}

		// Save the new machine list for the next tick and request a player acknowledgment.
		watcher->machine_update_number = change_count;
		watcher->membership_version = membership_version;
		watcher->machine_mask = mask;
		watcher->local_member_index = watcher->world->local_member_index;
		memcpy(watcher->machine_addresses, machines, sizeof(machines));
		watcher->has_machine_changes = true;
		watcher->needs_player_acknowledgment = true;
	}
done:
	return result;
}

// Updates the world's role, machines and views and returns true if the simulation can continue. A local game always can.
// If the session is in no state to update views, the world frees its views and disconnects. The result is still true,
// so that a later update can open them again. A world that has given up stays so.
// Returns false without a world or a usable session, or if the change of role, the new machine list or the update of
// the views fails. simulation_update then calls simulation_halt, after which the world no longer tries to connect.
// @retail 0x83220
bool simulation_watcher_update(s_simulation_world_owner *watcher)
{
	bool result = true;
	c_simulation_world_state *world = watcher->world;
	if (!world)
		goto failed;
	if (world->role == _world_local)
		goto done;
	if (!g_session_lifecycle_state.initialized || (g_session_lifecycle_state.state != _session_manager_state_in_game &&
		g_session_lifecycle_state.state != _session_manager_state_in_match))
		goto failed;
	{
		c_network_game_session *session = watcher->session;
		if (!session || !session->state)
			goto failed;
		bool can_update_views;
		if (session->is_session_host())
			can_update_views = session->state == _network_session_state_hosting;
		else
			can_update_views = network_session_is_live(session);
		if (can_update_views)
		{
			// Until the view update, result holds the session's host role and authority the world's old role.
			result = session->is_session_host();
			bool authority = simulation_world_has_authority(world);
			if (!result && authority)
			{
				if (!simulation_world_become_client(world))
					goto failed;
			}
			else if (result && !authority)
			{
				if (!simulation_world_become_authority(world))
					goto failed;
			}
			if (network_session_has_begun_leaving(watcher->session))
			{
				if (result)
					simulation_world_suspend_authority(watcher->world);
				else
					simulation_world_suspend_client(watcher->world);
			}

			// Apply the new member indices before looking up channels.
			long host_member, local_member;
			s_network_session_membership *membership =
				(s_network_session_membership *)network_session_get_membership_block(watcher->session,
					&local_member, &host_member);
			long change_count = watcher->session->membership_change_count;
			if (!simulation_watcher_apply_membership(watcher, change_count,
				membership->member_count, membership->version, membership->members))
				goto failed;
			if (simulation_world_has_authority(watcher->world))
				result = simulation_watcher_update_client_views(watcher, local_member);
			else
				result = simulation_watcher_update_authority_view(watcher);
		}
		else
			simulation_world_disconnect(world);
	}
	return result;
failed:
	result = false;
done:
	return result;
}
