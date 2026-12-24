// @flags /O2 /arch:SSE /Gr
/* The simulation watcher (g_simulation_session_tracker), which follows the machines and players of the
   network session for the simulation world. It turns changes in the session into player updates, makes and
   releases the views of the other machines, and lets the world take the role of host or client that the
   session gives it. */

#include "base_definitions.h"
#include <string.h>
#include "simulation_view_records.h"
#include "simulation_event_dispatch_and_controls.h"
#include "globals.h"
#include "network_session_records.h"
#include "party_and_match_sessions.h"
#include "session_channel_observer.h"

extern char const *g_loading_awaited_map_name;
long map_location_get(char const *map_name);

extern bool g_network_subsystems_running;
bool network_session_manager_get_any_session(c_network_game_session **session);

/* the place in the session's channel monitor where the watcher makes itself known */
struct s_watcher_session_link
{
	byte unknown00[0x80];
	s_simulation_world_owner *watcher;
	long key_index;
	long uses_local_transport;
};

/* the machines that the game options name, for a game without a session */
struct s_watcher_machine_options
{
	byte unknown00[0x270];
	dword mask;
	s_machine_address machines[16];
	bool local_valid;
	s_machine_address local;
};

/* the members of a session, from its membership_version on; host holds that version and not a member */
struct s_watcher_membership
{
	long host;
	long unknown04;
	long count;
	s_session_member members[16];
};

static inline s_watcher_membership *watcher_session_membership(c_network_game_session *session)
{
	s_watcher_membership *result = 0;
	if (session->state && session->membership_version != NONE)
		result = (s_watcher_membership *)&session->membership_version;
	return result;
}

static inline void simulation_world_set_local_address(c_simulation_world_state *world, const s_machine_address *address)
{
	world->local_address = *address;
	world->has_local_address = 1;
}

// Sets up the machines of the watcher and the local one from the session, or else from the game options. The
// address of a machine is the six bytes at offset 10 of its session member.
// @retail 0x83000
void simulation_watcher_initialize_machines(s_simulation_world_owner *watcher)
{
	s_watcher_machine_options *options = (s_watcher_machine_options *)g_current_game_options;
	if (g_current_game_options->state == 1 || g_current_game_options->state == 2)
	{
		c_network_game_session *session = 0;
		if (g_network_subsystems_running && network_session_manager_get_any_session(&session) &&
			watcher_session_membership(session))
			watcher->session = session;
	}
	if (watcher->session)
	{
		s_watcher_membership *members = 0;
		long local = NONE;
		s_watcher_session_link *link = 0;
		if (watcher->session->state && watcher->session->membership_version != NONE)
		{
			local = watcher->session->current_member;
			members = (s_watcher_membership *)&watcher->session->membership_version;
		}
		if (g_session_lifecycle_state.initialized)
			link = (s_watcher_session_link *)g_session_lifecycle_state.channel_monitor;
		*(s_watcher_session_link **)watcher->observer = link;
		link->watcher = watcher;
		link->key_index = NONE;
		link->uses_local_transport = NONE;
		dword mask = (1 << members->count) - 1;
		s_machine_address machines[16];
		memset(machines, 0, sizeof(machines));
		for (long i = 0; i < members->count; i++)
			machines[i] = *(s_machine_address *)((byte *)&members->members[i] + 10);
		watcher->machine_update_number = watcher->session->membership_change_count;
		watcher->unknown14 = members->host;
		watcher->machine_mask = mask;
		watcher->local_member_index = local;
		memcpy(watcher->machine_addresses, machines, sizeof(machines));
		simulation_world_set_local_address(watcher->world, &((s_machine_address *)watcher->machine_addresses)[local]);
		*(long *)(watcher->world->local_member_index + 1) = watcher->local_member_index;
		watcher->has_machine_changes = true;
		watcher->needs_player_acknowledgment = true;
	}
	else
	{
		watcher->machine_mask = options->mask;
		memcpy(watcher->machine_addresses, options->machines, sizeof(options->machines));
		watcher->has_machine_changes = false;
		watcher->local_member_index = NONE;
		if (options->local_valid)
		{
			for (long i = 0; i < 16; i++)
			{
				if ((watcher->machine_mask & (1 << i)) &&
					!memcmp(&((s_machine_address *)watcher->machine_addresses)[i], &options->local, sizeof(s_machine_address)))
					watcher->local_member_index = i;
			}
		}
		if (watcher->local_member_index != NONE)
		{
			simulation_world_set_local_address(watcher->world, &((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index]);
			*(long *)(watcher->world->local_member_index + 1) = watcher->local_member_index;
		}
	}
}

// Returns the stage of joining as a number that session_join_get_progress turns into a text: 1 a local game,
// 2 a map that is not ready yet, 3 a running world, 0 none of all. The others tell what the world or, when
// that says nothing, the session is doing.
// @retail 0x83db0
long simulation_watcher_get_connection_stage(s_simulation_world_owner *watcher)
{
	long result = 0;
	if (watcher->world)
	{
		if (watcher->world->state == 1)
		{
			result = 1;
			goto done;
		}
		if (g_loading_awaited_map_name)
		{
			long location = map_location_get(g_loading_awaited_map_name);
			if (location != 3 && location != 4)
			{
				result = 2;
				goto done;
			}
		}
		if (g_session_lifecycle_state.initialized && (g_session_lifecycle_state.state == 3 || g_session_lifecycle_state.state == 8))
		{
			c_simulation_world_state *world = watcher->world;
			if (world->state != 3 && world->state != 5)
			{
				switch (world->connection_state)
				{
				case 3: result = 4; break;
				case 5: result = 5; break;
				case 6: result = 6; break;
				case 4: result = 3; break;
				}
				if (result) goto done;
			}
			else
			{
				switch (world->connection_state)
				{
				case 6: result = 13; break;
				case 4: result = 3; break;
				case 3: result = 10; break;
				}
				if (result) goto done;
			}
			if (watcher->session)
			{
				switch (watcher->session->state)
				{
				case 1: result = 11; break;
				case 2: result = 12; break;
				case 3: result = 9; break;
				case 4: result = 13; break;
				case 5: result = 4; break;
				case 6: result = 6; break;
				case 7: result = 5; break;
				case 8: result = 7; break;
				case 9: result = 8; break;
				}
				if (result) goto done;
			}
		}
	}
done:
	return result;
}

// Gets the machines and players of the watcher when they changed since the last call, or at any time with
// force set. unknown1c gets the mask of the machines and state their addresses. in_game_mask leaves out the
// players who have left the game.
// @retail 0x83a40
bool simulation_watcher_get_players(s_simulation_world_owner *watcher, long *unknown1c, dword *player_mask, dword *in_game_mask, dword *state, t_player_key *keys, bool force)
{
	bool result = false;

	if (force || watcher->needs_player_acknowledgment)
	{
		*unknown1c = watcher->machine_mask;
		memcpy(state, watcher->machine_addresses, sizeof(watcher->machine_addresses));
		*player_mask = watcher->players.player_mask;
		*in_game_mask = simulation_player_collection_get_active_mask(&watcher->players);
		memset(keys, 0, 16 * sizeof(keys[0]));
		for (long i = 0; i < 16; i++)
		{
			if (watcher->players.player_mask & (1 << i))
				memcpy(keys[i], watcher->players.players[i].key, sizeof(keys[i]));
		}
		watcher->needs_player_acknowledgment = false;
		result = true;
	}
	return result;
}

/* Finds the machine with an address among those of the watcher, or NONE. */
// @retail 0x83b80
long simulation_watcher_find_machine(const s_simulation_world_owner *watcher, const s_machine_address *address)
{
	long result = NONE;
	for (long i = 0; i < 16; i++)
	{
		if ((watcher->machine_mask & (1 << i)) && !memcmp(&((const s_machine_address *)watcher->machine_addresses)[i], address, sizeof(s_machine_address)))
			result = i;
	}
	return result;
}

/* a player of the session's game (0x13c bytes) */
struct s_simulation_session_player
{
	dword key[3];
	long machine_index;
	long controller_index;
	long owner_gamepad_index;
	byte unknown18[0xa8 - 0x18];
	dword configuration[0x24];
	byte unknown138[0x13c - 0x138];
};

/* Tells whether the session has another player in a slot than the watcher, or none, or the same player on
   another machine or controller. A new configuration does not count. */
// @retail 0x83c20
bool simulation_player_changed(const s_machine_address *machines, dword player_mask, const s_simulation_session_player *players, long player_index, const s_simulation_owner_player *player)
{
	bool result = true;
	if (player_mask & (1 << player_index))
	{
		const s_simulation_session_player *session_player = &players[player_index];
		if (!memcmp(player->key, session_player->key, sizeof(player->key)) &&
			!memcmp(&player->machine, &machines[session_player->machine_index], sizeof(s_machine_address)) &&
			player->controller_index == session_player->controller_index &&
			player->gamepad_index == session_player->owner_gamepad_index)
		{
			result = false;
		}
	}
	return result;
}

/* Finds out how to clear slot player_index for the player with a key. slot gets the slot to swap it with, or
   NONE: the one where this player was before leaving, or, if the wanted slot keeps another player who has
   left, a free one or else that of the player who left first. occupied tells whether what is then in the
   wanted slot has to be removed. */
// @retail 0x83c90
void simulation_player_collection_find_slot(const s_simulation_player_collection *collection, long player_index, const t_player_key *key, long *slot, bool *occupied)
{
	long slot_index;
	long found = NONE;
	*occupied = (collection->player_mask & (1 << player_index)) != 0;
	*slot = NONE;

	dword bit = 1 << player_index;
	slot_index = 0;
	dword player_mask = collection->player_mask;
	for (; slot_index < 16; slot_index++)
	{
		const s_simulation_owner_player *player = &collection->players[slot_index];
		if ((player_mask & (1 << slot_index)) && player->has_left_game && !memcmp(player, key, sizeof(t_player_key)))
			found = slot_index;
	}
	if (found == player_index)
	{
		*occupied = false;
	}
	else if (found != NONE)
	{
		*slot = found;
		*occupied = false;
	}
	else if ((player_mask & bit) && collection->players[player_index].has_left_game)
	{
		long earliest = 0x7fffffff;
		for (long i = 0; i < 16; i++)
		{
			if (!(collection->player_mask & (1 << i)))
			{
				*slot = i;
				*occupied = false;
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

static __forceinline bool watcher_machine_present(const s_simulation_world_owner *watcher, const s_machine_address *address)
{
	for (long i = 0; i < 16; i++)
	{
		if ((watcher->machine_mask & (1 << i)) && !memcmp(&((const s_machine_address *)watcher->machine_addresses)[i], address, sizeof(s_machine_address)))
			return true;
	}
	return false;
}

/* The world's record of a player, or null when it has none. */
static __forceinline s_simulation_world_player *simulation_world_player_try_get(c_simulation_world_state *world, long index)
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

// Makes the players leave whose machines have gone, and marks them as changed in the world of a host. Then
// remembers the machines as those the players were checked against (unknownbcc and unknownbd0).
// @retail 0x84270
void simulation_watcher_update_machines(s_simulation_world_owner *watcher)
{
	for (long i = 0; i < 16; i++)
	{
		s_simulation_owner_player *player = &watcher->players.players[i];
		if ((watcher->players.player_mask & (1 << i)) && !player->has_left_game && !watcher_machine_present(watcher, &player->machine))
		{
			s_simulation_player_update update;
			update.type = 0;
			update.player_index = i;
			memcpy(update.key, player->key, sizeof(update.key));
			simulation_player_collection_apply_update(&watcher->players, &update);

			c_simulation_world_state *world = watcher->world;
			if (world->state != 3 && world->state != 5)
			{
				long index = i & 0xffff;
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
	watcher->unknownbcc = watcher->machine_mask;
	memcpy(watcher->unknownbd0, watcher->machine_addresses, sizeof(watcher->unknownbd0));
	watcher->player_update_number = NONE;
}

// Tells whether a slot of the watcher has the player with this key and the player has not left the game.
// @retail 0x83bd0
bool simulation_watcher_player_valid(long player_index, const s_simulation_world_owner *watcher, const t_player_key *key)
{
	bool result = false;
	if (watcher->players.player_mask & (1 << player_index))
	{
		const s_simulation_owner_player *player = &watcher->players.players[player_index];
		if (!memcmp(key, player->key, sizeof(t_player_key)) && !player->has_left_game)
			result = true;
	}
	return result;
}

/* src/simulation_player_updates.cpp */
void simulation_player_collection_clear(s_simulation_player_collection *collection);
void simulation_player_collection_build(s_simulation_player_collection *collection);

/* src/simulation_world_and_updates.cpp */
void simulation_world_unconfirm_players(c_simulation_world_state *world);

/* Starts the watcher over, without machines and players. */
// @retail 0x82fa0
void simulation_watcher_reset(s_simulation_world_owner *watcher)
{
	watcher->machine_update_number = NONE;
	watcher->unknown14 = NONE;
	watcher->player_update_number = NONE;
	watcher->local_member_index = NONE;
	watcher->machine_mask = 0;
	memset(watcher->machine_addresses, 0, sizeof(watcher->machine_addresses));
	watcher->has_machine_changes = false;
	simulation_player_collection_clear(&watcher->players);
	watcher->unknownbcc = 0;
	memset(watcher->unknownbd0, 0, sizeof(watcher->unknownbd0));
	watcher->needs_player_acknowledgment = true;
}

/* the game's machines (g_local_player_assignments), as the watcher copies them; count is the mask of those
   present, and machines holds their addresses */
struct s_watcher_machines
{
	byte unknown00[0x2c];
	long count;
	dword machines[0x18];
};

/* Builds the watcher's players again from those of the game. On a host all players must then be confirmed
   again. */
#pragma auto_inline(off)
// @retail 0x83510
void simulation_watcher_rebuild_players(s_simulation_world_owner *watcher)
{
	simulation_player_collection_clear(&watcher->players);
	simulation_player_collection_build(&watcher->players);
	s_watcher_machines *machines = (s_watcher_machines *)g_local_player_assignments;
	watcher->unknownbcc = machines->count;
	memcpy(watcher->unknownbd0, machines->machines, sizeof(watcher->unknownbd0));
	watcher->player_update_number = NONE;
	watcher->needs_player_acknowledgment = true;
	c_simulation_world_state *world = watcher->world;
	if (world->state != 3 && world->state != 5)
		simulation_world_unconfirm_players(world);
}
#pragma auto_inline(on)

#define NUMBEROF(array) (sizeof(array) / sizeof((array)[0]))

/* Marks a player as changed in the world of a host, so that the player is no longer confirmed. */
// @retail 0x83570
void simulation_watcher_mark_player(s_simulation_world_owner *watcher, long player_index)
{
	c_simulation_world_state *world = watcher->world;
	if (world->state != 3 && world->state != 5)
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

#define SESSION_STATE_IS_LIVE(state) ((state) > 2 && (state) <= 8)

/* Tells whether the watcher has news for the world: its machines changed, or the members of the session did
   since it last looked. A client that only runs the host's ticks (world state 3) gets the news in them
   instead. */
// @retail 0x835c0
bool simulation_watcher_changed(s_simulation_world_owner *watcher)
{
	bool result = false;
	c_simulation_world_state *world = watcher->world;
	if (world && world->state != 3)
	{
		if (watcher->has_machine_changes)
			result = true;
		c_network_game_session *session = watcher->session;
		if (session && SESSION_STATE_IS_LIVE(session->state) && session->type == 4 && watcher->player_update_number != session->membership_change_count)
			result = true;
	}
	return result;
}

bool network_session_channel_has_member(c_network_game_session *session, long channel_index);
bool simulation_world_has_authority(c_simulation_world_state *world);
c_simulation_view *simulation_world_get_authority_view(c_simulation_world_state *world);
c_simulation_view *simulation_world_find_view_by_address(c_simulation_world_state *world, const s_machine_address *address);
void __stdcall simulation_world_create_view(short type, const s_machine_address *address, long value, long unused);
void simulation_view_open_channel(c_simulation_view *view, s_network_observer *observer, const XNADDR *address, long channel_index);

// Creates a view of a machine and attaches it to its channel, if that is established. value is the index of
// the machine, and the type of the view follows from the state of the world. The address is read through a
// volatile pointer to match the original's code.
// @retail 0x84630
bool simulation_watcher_create_view(long channel_index, s_simulation_world_owner *watcher, long value, const XNADDR *address)
{
 bool result = false;
 c_simulation_world_state *world = watcher->world;
 if (world->can_create_views && channel_index != NONE &&
  network_session_channel_has_member(watcher->session, channel_index))
 {
  s_network_observer_channel *channel = &(*(s_network_observer **)watcher->observer)->channels[channel_index];
  if (channel->state == 7)
  {
   s_link_connection *connection = &((s_link_connection *)g_link_connections)[channel->connection_index];
   if (connection->state == 5)
   {
    short type;
    switch (world->state)
    {
    case 2: type = 2; break;
    case 4: type = 4; break;
    case 3: type = 1; break;
    case 5: type = 3; break;
    default: __assume(0);
    }
    s_machine_address machine = *(const s_machine_address *)((const byte *)*(const XNADDR *const volatile *)&address + 0xa);
    simulation_world_create_view(type, &machine, value, 0);
    world = watcher->world;
    c_simulation_view *view;
    if (simulation_world_has_authority(world))
     view = simulation_world_find_view_by_address(world, &machine);
    else
     view = simulation_world_get_authority_view(world);
    if (view)
    {
     simulation_view_open_channel(view, *(s_network_observer **)watcher->observer, address, channel_index);
     result = true;
    }
   }
  }
 }
 return result;
}

struct s_view_iterator
{
 dword mask;
 long index;
};
bool world_next_view(c_simulation_world_state *world, s_view_iterator *iterator, c_simulation_view **out);

// On a client: disconnects when the view of the host is missing or failed, and creates a new one. The mask 10
// stands for the view types 1 and 3. False if the world has given up (connection state 1).
// @retail 0x84560
bool simulation_watcher_update_authority_view(s_simulation_world_owner *watcher)
{
 c_simulation_view *view = 0;
 s_view_iterator iterator = { 10, 0 };
 world_next_view(watcher->world, &iterator, &view);
 if (!view || view->failure_reason)
  simulation_world_disconnect(watcher->world);
 if (watcher->world->connection_state != 1)
 {
 view = 0;
 iterator.mask = 10;
 iterator.index = 0;
 world_next_view(watcher->world, &iterator, &view);
 if (!view)
 {
  c_network_game_session *session = watcher->session;
  long member = session->member_index;
  long channel = NONE;
  if (member >= 0 && member < session->member_count)
  {
   byte *entry = (byte *)session + 0x72dc + member * 20;
   if (entry[1])
    channel = *(long *)(entry + 4);
  }
  simulation_watcher_create_view(channel, watcher, member, (const XNADDR *)&session->members[member]);
 }
 return true;
 }
 return false;
}

void simulation_player_collection_swap(s_simulation_player_collection *collection, long player_index, s_simulation_player_update *update, long other_index);

/* Fills a player update of the given type: 0 and 2 carry the key of a player of the watcher, 3 and 4 the key
   and configuration of a player of the session, and 3 the machine and controller as well. */
static __forceinline void player_update_set(s_simulation_player_update *update, long type, long player_index,
	const s_simulation_owner_player *player, const s_simulation_session_player *source, const s_machine_address *machine)
{
	switch (type)
	{
	case 0:
	case 2:
		update->type = type;
		update->player_index = player_index;
		memcpy(update->key, player->key, sizeof(update->key));
		break;
	case 3:
	{
		long unknown14 = source->owner_gamepad_index;
		long controller_index = source->controller_index;
		update->player_index = player_index;
		update->type = type;
		memcpy(update->key, source->key, sizeof(update->key));
		update->machine = *machine;
		update->has_left_game = false;
		update->controller_index = controller_index;
		update->gamepad_index = unknown14;
		memcpy(update->configuration, source->configuration, sizeof(update->configuration));
		break;
	}
	case 4:
		update->player_index = player_index;
		update->type = type;
		memcpy(update->key, source->key, sizeof(update->key));
		memcpy(update->configuration, source->configuration, sizeof(update->configuration));
		break;
	}
}

/* Empties a player's slot and notes the removal (type 2) in the update. */
static __forceinline void collection_remove_player(s_simulation_player_collection *collection, long player_index, s_simulation_player_update *update)
{
	player_update_set(update, 2, player_index, &collection->players[player_index], NULL, NULL);
	simulation_player_collection_apply_update(collection, update);
}

/* Puts a player of the session in the watcher's collection: moves or removes whatever is in the slot, then
   adds the player. Each step is noted as an update of its own, up to three. */
static __forceinline void watcher_player_add(s_simulation_world_owner *watcher, long player_index, const s_simulation_session_player *source,
	const s_machine_address *machine, long *count, s_simulation_player_update *updates)
{
	s_simulation_player_update *update;
	long slot;
	bool occupied;
	simulation_player_collection_find_slot(&watcher->players, player_index, &source->key, &slot, &occupied);
	if (slot != NONE && slot != player_index)
		simulation_player_collection_swap(&watcher->players, player_index, &updates[++*count - 1], slot);
	if (occupied)
		collection_remove_player(&watcher->players, player_index, &updates[++*count - 1]);
	update = &updates[++*count - 1];
	player_update_set(update, 3, player_index, NULL, source, machine);
	simulation_player_collection_apply_update(&watcher->players, update);
}

// Lists the players that left, joined or changed in the session since the last look, and carries the updates
// out on the watcher's own players. A player whose controller is taken by another one waits. Those without a
// gamepad are left out.
// @retail 0x83610
void __stdcall simulation_watcher_collect_player_updates(s_simulation_world_owner *watcher, long *count, s_simulation_player_update *updates)
{
 long initial_count = *count;
 c_network_game_session *session = watcher->session;
 if (session && SESSION_STATE_IS_LIVE(session->state) && session->type == 4 && watcher->player_update_number != session->membership_change_count)
 {
  s_machine_address machines[16];
  for (long i = 0; i < session->member_count; i++)
   machines[i] = *(s_machine_address *)((byte *)&session->members[i] + 10);
  for (long i = 0; i < 16; i++)
  {
   s_simulation_owner_player *player = &watcher->players.players[i];
   if ((watcher->players.player_mask & (1 << i)) && !player->has_left_game &&
    simulation_player_changed(machines, session->player_mask, (const s_simulation_session_player *)session->players, i, player))
   {
    s_simulation_player_update *update = &updates[++*count - 1];
    player_update_set(update, 0, i, player, NULL, NULL);
    simulation_player_collection_apply_update(&watcher->players, update);
    simulation_watcher_mark_player(watcher, i);
   }
  }
  for (long i = 0; i < 16; i++)
  {
   if (!(session->player_mask & (1 << i)))
    continue;
   const s_simulation_session_player *source = (const s_simulation_session_player *)&session->players[i];
   s_simulation_owner_player *player = &watcher->players.players[i];
   s_simulation_player_update *update;
   if ((watcher->players.player_mask & (1 << i)) && !player->has_left_game)
   {
    if (!memcmp(source->configuration, player->configuration, sizeof(player->configuration)))
     continue;
    update = &updates[++*count - 1];
    player_update_set(update, 4, i, NULL, source, NULL);
    simulation_player_collection_apply_update(&watcher->players, update);
   }
   else
   {
    const s_machine_address *machine = &machines[source->machine_index];
    if (source->owner_gamepad_index == NONE)
     continue;
    bool conflict = false;
    for (long j = 0; j < 16; j++)
    {
     const s_simulation_owner_player *other = &watcher->players.players[j];
     if ((watcher->players.player_mask & (1 << j)) && !other->has_left_game &&
      !memcmp(&other->machine, machine, sizeof(*machine)) &&
      (other->controller_index == source->controller_index || other->gamepad_index == source->owner_gamepad_index))
     {
      conflict = true;
      break;
     }
    }
    if (conflict)
     continue;
    watcher_player_add(watcher, i, source, machine, count, updates);
   }
  }
  watcher->player_update_number = watcher->session->membership_change_count;
  watcher->needs_player_acknowledgment = *count > initial_count;
 }
}

void players_set_machines(dword valid_mask, const s_machine_address *addresses);
void players_set_local_machine(const s_machine_address *address);

// After a game state is loaded, finds the local machine among those of the state and rebuilds the players.
// With bit 2 of the flags set the local machine becomes the only one in the game.
// @retail 0x83370
void __stdcall simulation_watcher_after_game_state_load(void *watcher_, dword flags)
{
 s_simulation_world_owner *watcher = (s_simulation_world_owner *)watcher_;
 if (!(flags & 4))
 {
  s_watcher_machines *source = (s_watcher_machines *)g_local_player_assignments;
  dword mask = source->count;
  const dword *machines = source->machines;
  c_simulation_world_state *world = watcher->world;
  s_machine_address addresses[16];
  s_machine_address local = world->local_address;
  long index = NONE;
  memcpy(addresses, machines, sizeof(addresses));
  for (long i = 0; i < 16; i++)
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
  byte *source = (byte *)g_local_player_assignments;
  bool valid = *(bool *)(source + 0x90);
  s_machine_address local;
  if (valid)
   local = *(s_machine_address *)(source + 0x91);
  watcher->machine_mask = 1;
  watcher->local_member_index = 0;
  memset(watcher->machine_addresses, 0, sizeof(watcher->machine_addresses));
  if (valid)
   ((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index] = local;
  simulation_world_set_local_address(watcher->world, &((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index]);
  *(long *)(watcher->world->local_member_index + 1) = watcher->local_member_index;
  players_set_machines(watcher->machine_mask, (s_machine_address *)watcher->machine_addresses);
  players_set_local_machine(&((s_machine_address *)watcher->machine_addresses)[watcher->local_member_index]);
  watcher->has_machine_changes = false;
  simulation_watcher_rebuild_players(watcher);
 }
}

/* Defined here so that the release of a view destroys these parts of it in place, as in the original. */
inline c_control_replicator::~c_control_replicator() {}
inline c_replication_event_channel::~c_replication_event_channel() {}
inline c_replication_entity_channel::~c_replication_entity_channel() {}
inline c_replication_packet_client::~c_replication_packet_client() {}
struct s_flagged;
extern s_flagged *g_simulation_views;
extern s_flagged *g_simulation_distributed_views;
void simulation_view_close_channel(c_simulation_view *view);

// On the host: releases failed views and creates one for each other member that has none. The parameter
// current_member is not read; its place is used for the current view to match the original's code. False if
// the world has given up (connection state 1).
// @retail 0x843f0
bool __stdcall simulation_watcher_update_client_views(s_simulation_world_owner *watcher, long current_member)
{
 c_simulation_view **view_address = (c_simulation_view **)&current_member;
 dword present = 0;
 s_view_iterator iterator;
 iterator.mask = NONE;
 iterator.index = 0;
 while (world_next_view(watcher->world, &iterator, view_address))
 {
  c_simulation_view *view = *view_address;
  if (view->failure_reason)
  {
   if (view->type)
   {
    if (view->channel_index != NONE) simulation_view_close_channel(view);
    if (view->world) view->detach();
    view->type = 0;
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
  else present |= 1 << view->machine_index;
 }
 if (watcher->world->connection_state != 1)
 {
 c_network_game_session *session = watcher->session;
 long local = session->current_member;
 for (long i = 0; i < session->member_count; i++)
 {
  if (i != local && !(present & (1 << i)))
  {
   long channel = NONE;
   c_network_game_session *current = watcher->session;
   if (i >= 0 && i < current->member_count)
   {
    byte *entry = (byte *)current + 0x72dc + i * 20;
    if (entry[1]) channel = *(long *)(entry + 4);
   }
   simulation_watcher_create_view(channel, watcher, i, (const XNADDR *)&session->members[i]);
  }
 }
 return true;
 }
 return false;
}

static __forceinline long watcher_find_current_machine(dword mask, const s_machine_address *machines, s_machine_address address)
{
 for (long i = 0; i < 16; i++)
  if ((mask & (1 << i)) && !memcmp(&machines[i], &address, sizeof(address))) return i;
 return NONE;
}
void texture_cache_take_back_block(long address);

// Takes a new list of session members: releases the views of machines that left, marks their players as
// changed on a host, and stores the machines. False if the local machine is not in the list. update is the
// change count of the membership and host its version. The offset 0x14 of the world is the local member
// index.
// @retail 0x83f00
bool __stdcall simulation_watcher_apply_membership(s_simulation_world_owner *watcher, long update, long count, long host, const s_session_member *members)
{

 bool result = true;
 if (!(watcher->machine_update_number == update))
 {

  dword mask = (1 << count) - 1;
  s_machine_address machines[16];
  memset(machines, 0, sizeof(machines));
  for (long i = 0; i < count; i++) machines[i] = *(const s_machine_address *)((const byte *)&members[i] + 10);
  c_simulation_world_state *world = watcher->world;
  long local = watcher_find_current_machine(mask, machines, world->local_address);
  if (local == NONE) { result = false; goto done; }
  if (local != *(long *)((byte *)world + 0x14)) *(long *)((byte *)world + 0x14) = local;
  c_simulation_view *view;
  s_view_iterator iterator;
  iterator.mask = NONE;
  iterator.index = 0;
  while (world_next_view(watcher->world, &iterator, &view))
  {
   long member = watcher_find_current_machine(mask, machines, view->address);
   if (member == NONE)
   {
    if (view->type)
    {
     if (view->channel_index != NONE) simulation_view_close_channel(view);
     if (view->world)
     {
      if (view->type == 2 && view->buffer)
      {
       view->ring_capacity = 0;
       view->ring_storage = 0;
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
     view->type = 0;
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
   else if (member != view->machine_index) view->machine_index = member;
  }
  world = watcher->world;
  if (world->state != 3 && world->state != 5)
  {
   for (long i = 0; i < 16; i++)
   {
    world = watcher->world;
    s_simulation_world_player *player = &world->players[i & 0xffff];
    if (player->player_index != NONE && player->is_confirmed &&
     watcher_find_current_machine(mask, machines, *(const s_machine_address *)world->players[i].machine) == NONE)
    {
     if (world->players[i].is_confirmed) world->players[i].is_confirmed = false;
     world->players[i].is_invalidated = true;
    }
   }
  }
  watcher->machine_update_number = update;
  watcher->unknown14 = host;
  watcher->machine_mask = mask;
  watcher->local_member_index = *(long *)((byte *)watcher->world + 0x14);
  memcpy(watcher->machine_addresses, machines, sizeof(machines));
  watcher->has_machine_changes = true;
  watcher->needs_player_acknowledgment = true;


 }
done:
 return result;
}

struct s_network_session_membership;
s_network_session_membership *network_session_get_membership_block(c_network_game_session *session, long *current_member, long *member_index);
bool network_session_is_established(c_network_game_session *session);
bool network_session_has_begun_leaving(c_network_game_session *session);
bool simulation_world_become_client(c_simulation_world_state *world);
bool simulation_world_become_authority(c_simulation_world_state *world);
void simulation_world_suspend_authority(c_simulation_world_state *world);
void simulation_world_suspend_client(c_simulation_world_state *world);

// Brings the role of the world, its machines and its views in line with the session, and disconnects the
// world while the session is not running. False when that fails or there is no session to follow.
// @retail 0x83220
bool simulation_watcher_update(s_simulation_world_owner *watcher)
{
 bool result = true;
 c_simulation_world_state *world = watcher->world;
 if (!world) goto failed;
 if (world->state == 1) goto done;
 if (!g_session_lifecycle_state.initialized || (g_session_lifecycle_state.state != 3 && g_session_lifecycle_state.state != 8)) goto failed;
 {
  c_network_game_session *session = watcher->session;
  if (!session || !session->state) goto failed;
  bool live;
  if (session->is_session_host()) live = session->state == 5;
  else live = network_session_is_established(session);
  if (live)
  {
   result = session->is_session_host();
   bool authority = simulation_world_has_authority(world);
   if (!result && authority)
   {
    if (!simulation_world_become_client(world)) goto failed;
   }
   else if (result && !authority)
   {
    if (!simulation_world_become_authority(world)) goto failed;
   }
   if (network_session_has_begun_leaving(watcher->session))
   {
    if (result) simulation_world_suspend_authority(watcher->world);
    else simulation_world_suspend_client(watcher->world);
   }
   long member_index, current_member;
   s_watcher_membership *members = (s_watcher_membership *)network_session_get_membership_block(watcher->session, &current_member, &member_index);
   long update = watcher->session->membership_change_count;
   if (!simulation_watcher_apply_membership(watcher, update, members->count, members->host, members->members)) goto failed;
   if (simulation_world_has_authority(watcher->world)) result = simulation_watcher_update_client_views(watcher, current_member);
   else result = simulation_watcher_update_authority_view(watcher);
  }
  else simulation_world_disconnect(world);
 }
 return result;
failed:
 result = false;
done:
 return result;
}
