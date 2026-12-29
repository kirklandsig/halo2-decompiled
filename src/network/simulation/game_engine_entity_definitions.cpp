// @flags /O2 /arch:SSE /Gr
/* These definitions keep a multiplayer match in step across machines. They pack changes into
   small updates, unpack received updates and pass them to the match. An entity is a record that
   the machines share. Its definition is the class with the functions for that kind of record.
   A presence bit in an update tells the receiver whether a field follows.
   The simplest example is c_slayer_globals_entity_definition. Its write_update and read_update
   handle just the shared state. Oddball uses the same format. Capture the Flag and Assault
   share a definition. King of the Hill, Territories and Juggernaut each add their own fields.
   The statistics section covers the player and team score table (statborg). The methods of the
   base class c_game_engine_entity_definition, at the end, connect the simulation to the active
   game mode. */

#include "simulation_types.h"
#include "base_definitions.h"
#include "globals.h"
#include "game_engine_shared_rules.h"
#include "simulation_entity_identifier.h"
#include "simulation_object_state.h"
#include "layout_checks.h"
#include "unit_player_and_surface_entities.h"
#include "bitstream.h"
#include "flags_writer.h"
#include "game_engine_globals_update.h"
#include "ctf_assault_engine.h"
#include "entity_relevance.h"
#include <string.h>
#include "game_engine_entity_definitions.h"
#include "game_engine_state_sync.h"
#include "simulation_update_minimum_size.h"
#include "multiplayer_score_tracking.h"
#include "simulation_relevance.h"
#include "string_format.h"
#include "port_differences.h"

// MIN in value_limits.h compares the other way round, which can compile to other code.
#define MIN(a, b) ((a) < (b) ? (a) : (b))

// Modes with extra fields follow the five shared fields with their own presence bits.
// The shared fields are the teams and their bases (the team mapping), the round state, the game finish
// flag, the round number and the round timer.
// Capture the Flag (CTF) and Assault creation allow only the shared fields and the defending team.
// In s_ctf_globals_update the arming timers are charge_ticks. The weapon flags are slot_flags, the state
// of each flag or bomb (s_slot_flags). The bomb planters are the players who planted the bombs.
// ctf_assault_engine.h has the bits, which the flag and bomb rules share.
enum
{
	k_ctf_extra_fields = k_ctf_field_count - k_match_update_field_count,
	k_ctf_extra_mask = ((1 << k_ctf_field_count) - 1) & ~k_match_update_mask,
	k_ctf_creation_mask = k_match_update_mask | k_ctf_update_defending_team_mask
};

// The fields that King of the Hill and Territories add to the shared ones. A name in _bit is the number of a field and
// of its presence bit. In Territories each player has one field, for the current territory and the progress.
enum
{
	_hill_index_bit = k_match_update_field_count,
	_hill_occupants_bit,
	k_hill_field_count,
	k_hill_extra_fields = k_hill_field_count - k_match_update_field_count,
	k_hill_index_update_flag = 1 << _hill_index_bit,
	k_hill_occupants_update_flag = 1 << _hill_occupants_bit,
	k_hill_extra_mask = k_hill_index_update_flag | k_hill_occupants_update_flag,

	_territory_holders_bit = k_match_update_field_count,
	_first_territory_player_bit,
	k_territory_holders_update_flag = 1 << _territory_holders_bit,
	k_territory_extra_fields = 1 + k_variant_player_limit,
	k_territory_field_count = k_match_update_field_count + k_territory_extra_fields,
	k_territory_update_mask = (1 << k_territory_field_count) - 1,
	k_territory_extra_mask = k_territory_update_mask & ~k_match_update_mask
};

// The names that end in _bits give the widths of the fields in an update. Those of player, team, hill and territory
// indices leave room for NONE.
enum
{
	k_defending_team_bits = 4,
	k_swap_timer_bits = 16,
	k_reset_timer_bits = 8,
	k_arming_timer_bits = 9,
	k_weapon_flags_bits = 4,
	k_bomb_planter_bits = 5,
	k_hill_index_bits = 4,
	k_player_mask_bits = k_variant_player_limit,
	k_maximum_territories = 8,
	k_territory_owner_bits = 5,
	k_territory_index_bits = 4,
	k_capture_progress_bits = 6,
	k_statistic_bits = 16,
	k_statborg_row_count = k_variant_player_limit + k_variant_team_limit,
	k_update_description_capacity = 1024
};

// The base class of every entity definition in this file. Game modes share its creation and host transfer.
// These functions stand at the end of the file and work with the active game mode. The score table has its
// own lifetime and overrides them.
// The simulation calls the methods through c_simulation_entity_definition in simulation_entity_table.h.
// The 26 virtual methods of that class occupy the same slots here. describe_update follows them and has
// no slot there.
// The interface passes some addresses as longs. Each mode reads state as its own update record
// and output_stream as the stream of bits that carries it.
// A pending update carries the field mask, the last send time and the observers, the players on the receiving machine.
// The shared size estimate takes a writable pointer to the mask but only reads it.
// Writers need a cleared buffer because they skip the presence bits of omitted fields.
// Creation requires every field selected by the creation mask and the request. Later updates
// can send a subset. Readers leave absent groups unchanged. The connection checks for stream overflow
// after the packet client can already apply the updates.
class c_game_engine_entity_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_slayer_globals;
	}
	virtual const char *get_name()
	{
		return 0;
	}
	virtual long get_state_size()
	{
		return 0;
	}
	virtual long get_creation_data_size()
	{
		return 0;
	}
	virtual long get_update_field_count()
	{
		return 0;
	}
	virtual long get_creation_update_mask()
	{
		return 0;
	}
	virtual bool required_for_join(long entity)
	{
		return true;
	}
	virtual bool has_live_object(long entity)
	{
		return false;
	}
	virtual bool can_create_for_view(long entity, long observers)
	{
		return true;
	}
	virtual void estimate_creation_bits(long entity, long observers, long *bits)
	{
		*bits = 0;
	}
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);
	virtual void estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits)
	{
	}
	virtual void write_creation_data(long creation_size, void const *creation, long observers, s_bitstream *stream)
	{
	}
	virtual bool read_creation_data(long creation_size, void *creation, s_bitstream *stream)
	{
		return true;
	}
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits)
	{
		return false;
	}
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream)
	{
		return false;
	}
	virtual bool compare_states(long first_state, long second_state, long unused)
	{
		return true;
	}
	virtual bool always_succeeds(long unused_first, long unused_second, long unused_third)
	{
		return true;
	}
	virtual void capture_creation_data(s_entity_slot *entity, long creation_size, void *creation)
	{
	}
	virtual bool initialize_state(long creation_size, long creation, long state_size, void *state);
	virtual bool collect_state_changes(s_entity_slot *entity, long flags_address, long state_size, void *state);
	virtual void on_identifier_changed(s_entity_slot *entity);
	virtual bool create_in_game(s_entity_slot *entity, long creation_size, long creation,
		long flags, long state_size, long state);
	virtual bool apply_update(s_entity_slot *entity, long flags, long state_size, void *state);
	virtual bool remove_from_game(s_entity_slot *entity);
	virtual bool accept_on_host_change(s_entity_slot *entity);
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer)
	{
	}
};

/* Slayer and Oddball store s_match_state_update. They send only the fields in
   s_game_engine_globals_update, leaving out the last two bytes of the stored record. */
class c_slayer_globals_entity_definition : public c_game_engine_entity_definition
{
public:
	virtual const char *get_name();
	virtual long get_state_size()
	{
		return (long)sizeof(s_match_state_update);
	}
	virtual long get_update_field_count()
	{
		return k_match_update_field_count;
	}
	virtual long get_creation_update_mask();
	virtual void estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer);
};

/* Capture the Flag and Assault share one entity definition. */
class c_ctf_globals_entity_definition : public c_game_engine_entity_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_ctf_globals;
	}
	virtual const char *get_name();
	virtual long get_update_field_count()
	{
		return k_ctf_field_count;
	}
	virtual long get_creation_update_mask()
	{
		return k_ctf_creation_mask;
	}
	virtual long get_state_size();
	virtual void estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer);
};

/* Oddball sends the same fields as Slayer. */
class c_oddball_globals_entity_definition : public c_slayer_globals_entity_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_oddball_globals;
	}
	virtual const char *get_name();
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer);
};

/* King of the Hill adds the hill in play and the players inside it. */
class c_king_globals_entity_definition : public c_game_engine_entity_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_king_globals;
	}
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_update_field_count()
	{
		return k_hill_field_count;
	}
	virtual long get_creation_update_mask();
	virtual void estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer);
};

/* Territories adds the holder of each territory and the current territory and progress of each player. */
class c_territories_globals_entity_definition : public c_game_engine_entity_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_territories_globals;
	}
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_update_field_count()
	{
		return k_territory_field_count;
	}
	virtual long get_creation_update_mask();
	virtual void estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer);
};

/* Juggernaut adds a mask of the players who are juggernauts. */
class c_juggernaut_globals_entity_definition : public c_game_engine_entity_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_juggernaut_globals;
	}
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_update_field_count()
	{
		return k_juggernaut_field_count;
	}
	virtual long get_creation_update_mask()
	{
		return k_match_update_mask | k_juggernaut_players_flag;
	}
	virtual void estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer);
};

/* The score table starts with zeroes. It inherits a creation mask of zero, so all scores arrive in updates. */
class c_game_engine_statborg_entity_definition : public c_game_engine_entity_definition
{
public:
	virtual long get_entity_type()
	{
		return _simulation_entity_statborg;
	}
	virtual const char *get_name();
	virtual long get_state_size();
	virtual long get_update_field_count()
	{
		return k_statborg_row_count;
	}
	virtual void describe_creation(s_entity_relevance_request *request, long observers, long size, char *buffer);
	virtual void estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual bool initialize_state(long creation_size, long creation, long state_size, void *state);
	virtual bool collect_state_changes(s_entity_slot *entity, long flags_address, long state_size, void *state);
	virtual void on_identifier_changed(s_entity_slot *entity);
	virtual bool create_in_game(s_entity_slot *entity, long creation_size, long creation,
		long flags, long state_size, long state);
	virtual bool apply_update(s_entity_slot *entity, long flags, long state_size, void *state);
	virtual bool remove_from_game(s_entity_slot *entity);
	// Always returns true so the new host keeps the score table. It registers no identifier here.
	virtual bool accept_on_host_change(s_entity_slot *entity)
	{
		return true;
	}
	virtual void describe_update(s_entity_relevance_request const *request, s_pending_update const *pending_update,
		long size, char *buffer);
};

// The simulation registers one definition for each kind of match entity.
c_slayer_globals_entity_definition g_simulation_entity_slayer_globals;
c_ctf_globals_entity_definition g_simulation_entity_ctf_globals;
c_oddball_globals_entity_definition g_simulation_entity_oddball_globals;
c_king_globals_entity_definition g_simulation_entity_king_globals;
c_territories_globals_entity_definition g_simulation_entity_territories_globals;
c_juggernaut_globals_entity_definition g_simulation_entity_juggernaut_globals;
c_game_engine_statborg_entity_definition g_simulation_entity_statborg;

/* The King of the Hill update: the shared state, the index of the hill and one bit per player slot.
   A set bit marks a player inside the hill. The functions here read the occupant mask as unsigned.
   The hill rules use a signed short
   in s_hill_state_update. */
struct s_king_globals_update
{
	s_game_engine_globals_update globals;
	word shared_state_tail;
	short hill_index;
	word occupant_mask;
};

/* The Territories update: the shared state, the holder of each territory, and the current territory
   and progress of each player.
   A territory's holder is a player slot even in team games. Each player's HUD progress
   toward neutralization or capture (0 to 63) can persist after leaving the territory.
   The writer adds one to holder and territory indices so NONE becomes zero.
   This record reads the unsigned territory bytes in s_territories_state_update as signed
   so 0xff means NONE. */
struct s_territories_globals_update
{
	s_game_engine_globals_update globals;
	word shared_state_tail;
	long holder_slots[k_maximum_territories];
	char current_territory[k_variant_player_limit];
	byte hud_progress[k_variant_player_limit];
};

CHECK_SIZE(s_king_globals_update, 0x28);
CHECK_SIZE(s_territories_globals_update, 0x64);

// Slayer sends just the shared state.

// Returns the mask of the shared state's fields that may accompany creation of the match entity.
// The caller selects the requested fields from this mask.
// @retail 0x9a140
long c_slayer_globals_entity_definition::get_creation_update_mask()
{
	return k_match_update_mask;
}

// Sets *bits to an estimate of the smallest requested shared field with the five presence bits, or to zero if none is
// requested.
// @retail 0x9a150
void c_slayer_globals_entity_definition::estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits)
{
	*bits = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags);
}

// Writes requested settings and returns true if the five presence bits fit alongside reserved_bits.
// Settings must leave one extra bit free. *written_flags gains the settings sent, possibly none.
// Clear the buffer first. The writer skips omitted fields' presence bits.
// @retail 0x9a200
bool c_slayer_globals_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	return game_engine_globals_write_update(this, reserved_bits, requested_flags, written_flags,
		(s_game_engine_globals_update const *)state, (s_bitstream *)output_stream);
}

// Reads a Slayer or Oddball update. Returns true if at least one field is present and the team mapping is valid or
// absent. *flags receives the mask even on failure. After an invalid mapping the reader can stand at the wrong bit,
// so later fields can come out wrong.
// The caller must check for stream overflow.
// @retail 0x9a230
bool c_slayer_globals_entity_definition::read_update(long is_creation, dword *flags,
	long state_size, void *state, s_bitstream *stream)
{
	dword read = 0;
	bool result;
	if (game_engine_globals_read_update(this, (s_game_engine_globals_update *)state, stream, &read) && read)
		result = true;
	else
		result = false;
	*flags = read;
	return result;
}

// Returns the simulation name for Slayer.
// @retail 0x99820
const char *c_slayer_globals_entity_definition::get_name()
{
	return "slayer-engine-globals";
}

// Writes a line of text about a pending update into buffer. It gives the names of the shared fields (the shared
// labels), the relevance score used to set transmission priority and the target interval in milliseconds.
// Relevance measures how much the entity matters to the receiver's observers. A positive fixed priority leaves both
// values at -1. Shared labels use bit numbers as masks, so they can be wrong and always omit the team mapping.
// @retail 0x99830
void c_slayer_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_pending_update const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_priority(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "slayer update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Capture the Flag and Assault

// Returns the simulation name for Capture the Flag and Assault.
// @retail 0x998c0
const char *c_ctf_globals_entity_definition::get_name()
{
	return "ctf-engine-globals";
}

// Returns the bytes needed for the shared state plus the defending team, timers, item flags and planters.
// @retail 0x998d0
long c_ctf_globals_entity_definition::get_state_size()
{
	return sizeof(s_ctf_globals_update);
}

// Sets *bits to an estimate of the smallest requested CTF or Assault field including 11 presence bits.
// Without a requested shared field the estimate stays at six bits.
// Reset timers, arming timers and weapon flags count all nine slots (one per team and
// one neutral) but omit their per-slot presence bits.
// @retail 0x998e0
void c_ctf_globals_entity_definition::estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits)
{
	dword update_flags = pending_update->flags;
	long result = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags) + k_ctf_extra_fields;
	if (update_flags & k_ctf_update_defending_team_mask)
		result = MIN(result, k_ctf_field_count + k_defending_team_bits);
	if (update_flags & k_ctf_update_swap_timer_mask)
		result = MIN(result, k_ctf_field_count + k_swap_timer_bits);
	if (update_flags & k_ctf_update_reset_timers_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_reset_timer_bits);
	if (update_flags & k_ctf_update_arming_timers_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_arming_timer_bits);
	if (update_flags & k_ctf_update_weapon_flags_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_weapon_flags_bits);
	if (update_flags & k_ctf_update_bomb_planters_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_bomb_planter_bits);
	*bits = result;
}

// Writes a line of text about a pending CTF or Assault update into buffer, with the same contents as for Slayer.
// It leaves out the fields of the flags and bombs.
// @retail 0x99960
void c_ctf_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_pending_update const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_priority(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "ctf update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Writes requested fields and returns true if the 11 presence bits of the fields fit alongside reserved_bits.
// Clear the buffer first. Each field or whole block must leave one extra bit free.
// *written_flags gains the fields sent, possibly none. Zero encodes NONE for defenders and planters.
// @retail 0x999f0
bool c_ctf_globals_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_ctf_globals_update const *update = (s_ctf_globals_update const *)state;
	s_bitstream *stream = (s_bitstream *)output_stream;
	bool result = false;
	if (game_engine_globals_write_update(this, reserved_bits + k_ctf_extra_fields, requested_flags & k_match_update_mask,
		written_flags, &update->globals, stream))
	{
		s_flags_writer writer;
		flags_writer_initialize(&writer, stream, _ctf_defending_team_bit, k_ctf_extra_fields,
			requested_flags & k_ctf_extra_mask, reserved_bits);
		if (writer.space)
		{
			long slot;

			if (flags_writer_begin(&writer, _ctf_defending_team_bit, "defensive-team-exists"))
				stream_write_checked(stream, update->defending_team + 1, k_defending_team_bits);
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, _ctf_swap_timer_bit, "flag-swap-timer"))
				stream_write_checked(stream, update->flag_swap_timer, k_swap_timer_bits);
			flags_writer_end(&writer);

			// Reset timers, arming timers and weapon flags each use one presence bit per slot.
			if (flags_writer_begin(&writer, _ctf_reset_timers_bit, "flag-reset-timers"))
			{
				for (slot = 0; slot < k_objective_slot_count; slot++)
				{
					stream_write_bit(stream, update->seconds_left[slot] != NONE);
					if (update->seconds_left[slot] != NONE)
						stream_write_checked(stream, update->seconds_left[slot], k_reset_timer_bits);
				}
			}
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, _ctf_arming_timers_bit, "flag-arming-timers"))
			{
				for (slot = 0; slot < k_objective_slot_count; slot++)
				{
					stream_write_bit(stream, update->charge_ticks[slot] != NONE);
					if (update->charge_ticks[slot] != NONE)
						stream_write_checked(stream, update->charge_ticks[slot], k_arming_timer_bits);
				}
			}
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, _ctf_weapon_flags_bit, "flag-weapon-flags"))
			{
				for (slot = 0; slot < k_objective_slot_count; slot++)
				{
					stream_write_bit(stream, update->slot_flags[slot] != 0);
					if (update->slot_flags[slot])
						stream_write_checked(stream, update->slot_flags[slot], k_weapon_flags_bits);
				}
			}
			flags_writer_end(&writer);

			// Planters use a single block with zero for every empty slot.
			if (flags_writer_begin(&writer, _ctf_bomb_planters_bit, "player-that-placed-bombs"))
			{
				for (slot = 0; slot < k_objective_slot_count; slot++)
					stream_write_checked(stream, update->bomb_planters[slot] + 1, k_bomb_planter_bits);
			}
			flags_writer_end(&writer);
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}

// Reads a CTF or Assault update. Returns true if any field is present and the team checks pass.
// The defending team must be NONE or 0 through 7. The unsigned swap timer always passes.
// The slot timers count seconds to return or detonation and ticks of bomb arming progress.
// The caller must check for stream overflow.
// @retail 0x99e10
bool c_ctf_globals_entity_definition::read_update(long is_creation, dword *flags,
	long state_size, void *state, s_bitstream *stream)
{
	s_ctf_globals_update *update = (s_ctf_globals_update *)state;
	dword read = 0;
	bool valid = game_engine_globals_read_update(this, &update->globals, stream, &read) != 0;
	long slot;

	// Validate the team and read the swap timer before visiting individual slots.
	if (bitstream_read_flag(stream))
	{
		update->defending_team = bitstream_read_number(stream, k_defending_team_bits) - 1;
		if (update->defending_team != NONE)
		{
			if (valid && update->defending_team >= 0 && update->defending_team < k_variant_team_limit)
				valid = true;
			else
				valid = false;
		}
		read |= k_ctf_update_defending_team_mask;
	}
	if (bitstream_read_flag(stream))
	{
		update->flag_swap_timer = bitstream_read_number(stream, k_swap_timer_bits);
		if (valid && (long)update->flag_swap_timer >= 0)
			valid = true;
		else
			valid = false;
		read |= k_ctf_update_swap_timer_mask;
	}

	// Within a received block, an absent timer means NONE. Absent weapon flags are all clear.
	if (bitstream_read_flag(stream))
	{
		for (slot = 0; slot < k_objective_slot_count; slot++)
		{
			if (stream_read_bit(stream))
				update->seconds_left[slot] = (short)bitstream_read_number(stream, k_reset_timer_bits);
			else
				update->seconds_left[slot] = NONE;
		}
		read |= k_ctf_update_reset_timers_mask;
	}
	if (stream_read_bit(stream))
	{
		for (slot = 0; slot < k_objective_slot_count; slot++)
		{
			if (stream_read_bit(stream))
				update->charge_ticks[slot] = (short)bitstream_read_number(stream, k_arming_timer_bits);
			else
				update->charge_ticks[slot] = NONE;
		}
		read |= k_ctf_update_arming_timers_mask;
	}
	if (stream_read_bit(stream))
	{
		for (slot = 0; slot < k_objective_slot_count; slot++)
		{
			if (stream_read_bit(stream))
				update->slot_flags[slot] = (byte)bitstream_read_number(stream, k_weapon_flags_bits);
			else
				update->slot_flags[slot] = 0;
		}
		read |= k_ctf_update_weapon_flags_mask;
	}

	// Undo the one-based encoding of the players who planted bombs.
	if (stream_read_bit(stream))
	{
		for (slot = 0; slot < k_objective_slot_count; slot++)
			update->bomb_planters[slot] = bitstream_read_number(stream, k_bomb_planter_bits) - 1;
		read |= k_ctf_update_bomb_planters_mask;
	}

	// Report which fields arrived even when the update fails validation.
	bool result;
	if (valid && read)
		result = true;
	else
		result = false;
	*flags = read;
	return result;
}

// Oddball uses the Slayer update format.

// Returns the simulation name for Oddball.
// @retail 0x9a130
const char *c_oddball_globals_entity_definition::get_name()
{
	return "oddball-engine-globals";
}

// Writes a line of text about a pending Oddball update into buffer, with the same contents as for Slayer.
// @retail 0x9a170
void c_oddball_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_pending_update const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_priority(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "oddball update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// King of the Hill

// Returns the simulation name for King of the Hill.
// @retail 0x9a290
const char *c_king_globals_entity_definition::get_name()
{
	return "king-engine-globals";
}

// Returns the bytes needed for the shared state plus the hill and its occupants.
// @retail 0x9a2a0
long c_king_globals_entity_definition::get_state_size()
{
	return sizeof(s_king_globals_update);
}

// Returns the mask of fields allowed at creation. These are the shared state,
// the hill index and the players in the hill.
// @retail 0x9a2b0
long c_king_globals_entity_definition::get_creation_update_mask()
{
	return k_match_update_mask | k_hill_extra_mask;
}

// Sets *bits to an estimate of the smallest requested field including 7 presence bits. With no shared field requested,
// the estimate stays at 2 bits.
// @retail 0x9a2c0
void c_king_globals_entity_definition::estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits)
{
	dword update_flags = pending_update->flags;
	long result = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags) + k_hill_extra_fields;
	if (update_flags & k_hill_index_update_flag)
		result = MIN(result, k_hill_field_count + k_hill_index_bits);
	if (update_flags & k_hill_occupants_update_flag)
		result = MIN(result, k_hill_field_count + k_player_mask_bits);
	*bits = result;
}

// Writes the shared and hill fields and returns true if all presence bits fit alongside reserved_bits.
// Sends only requested fields that fit. A zero hill index on the stream means no hill.
// @retail 0x9a3a0
bool c_king_globals_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_king_globals_update const *update = (s_king_globals_update const *)state;
	s_bitstream *stream = (s_bitstream *)output_stream;
	bool result = false;
	if (game_engine_globals_write_update(this, reserved_bits + k_hill_extra_fields, requested_flags & k_match_update_mask,
		written_flags, &update->globals, stream))
	{
		s_flags_writer writer;
		flags_writer_initialize(&writer, stream, _hill_index_bit, k_hill_extra_fields,
			requested_flags & k_hill_extra_mask, reserved_bits);
		if (writer.space)
		{
			if (flags_writer_begin(&writer, _hill_index_bit, "hill-id-exists"))
				stream_write_checked(stream, update->hill_index + 1, k_hill_index_bits);
			flags_writer_end(&writer);
			if (flags_writer_begin(&writer, _hill_occupants_bit, "players-in-hill-exists"))
				stream_write_checked(stream, update->occupant_mask, k_player_mask_bits);
			flags_writer_end(&writer);
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}

// Reads a King of the Hill update. Returns true if at least one field is present and the team mapping is valid or
// absent. The hill number and player mask are independent. The caller must check for stream overflow.
// @retail 0x9a530
bool c_king_globals_entity_definition::read_update(long is_creation, dword *flags,
	long state_size, void *state, s_bitstream *stream)
{
	s_king_globals_update *update = (s_king_globals_update *)state;
	dword read = 0;
	bool valid = game_engine_globals_read_update(this, &update->globals, stream, &read) ? true : false;
	if (bitstream_read_flag(stream))
	{
		update->hill_index = (short)(bitstream_read_number(stream, k_hill_index_bits) - 1);
		read |= k_hill_index_update_flag;
	}
	if (bitstream_read_flag(stream))
	{
		update->occupant_mask = (word)bitstream_read_number(stream, k_player_mask_bits);
		read |= k_hill_occupants_update_flag;
	}
	bool result;
	if (valid && read)
		result = true;
	else
		result = false;
	*flags = read;
	return result;
}

// Writes a line of text about a pending King of the Hill update into buffer, with the same contents as for Slayer.
// @retail 0x9a310
void c_king_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_pending_update const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_priority(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "king update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Territories

// Returns the simulation name for Territories.
// @retail 0x9a5c0
const char *c_territories_globals_entity_definition::get_name()
{
	return "territories-engine-globals";
}

// Returns the bytes needed for the shared state, holders and each player's territory and progress.
// @retail 0x9a5d0
long c_territories_globals_entity_definition::get_state_size()
{
	return sizeof(s_territories_globals_update);
}

// Returns the creation mask for the shared state, holders and each player's territory and progress.
// @retail 0x9a5f0
long c_territories_globals_entity_definition::get_creation_update_mask()
{
	return k_territory_update_mask;
}

// Sets *bits to an estimate of the smallest requested field including 22 presence bits. With no shared field requested,
// the estimate stays at 17 bits.
// @retail 0x9a600
void c_territories_globals_entity_definition::estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits)
{
	dword update_flags = pending_update->flags;
	long result = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags) + k_territory_extra_fields;
	if (update_flags & k_territory_holders_update_flag)
		result = MIN(result, k_territory_field_count + k_maximum_territories * k_territory_owner_bits);
	for (long player = 0; player < k_variant_player_limit; player++)
	{
		if (update_flags & (1 << (player + (long)_first_territory_player_bit)))
			result = MIN(result, k_territory_field_count + k_territory_index_bits + k_capture_progress_bits);
	}
	*bits = result;
}

// Writes the shared and territory fields and returns true if all presence bits fit alongside reserved_bits.
// The eight holders travel together. Each player's presence bit covers both current territory and capture progress.
// Zero on the stream means no holder or no territory.
// @retail 0x9a6e0
bool c_territories_globals_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_territories_globals_update const *update = (s_territories_globals_update const *)state;
	s_bitstream *stream = (s_bitstream *)output_stream;
	bool result = false;
	if (game_engine_globals_write_update(this, reserved_bits + k_territory_extra_fields, requested_flags & k_match_update_mask,
		written_flags, &update->globals, stream))
	{
		s_flags_writer writer;
		flags_writer_initialize(&writer, stream, _territory_holders_bit, k_territory_extra_fields,
			requested_flags & k_territory_extra_mask, reserved_bits);
		if (writer.space)
		{
			if (flags_writer_begin(&writer, _territory_holders_bit, "territory-controller-indices-exist"))
			{
				for (long territory = 0; territory < k_maximum_territories; territory++)
					stream_write_checked(stream, update->holder_slots[territory] + 1, k_territory_owner_bits);
			}
			flags_writer_end(&writer);
			for (long player = 0; player < k_variant_player_limit; player++)
			{
				if (flags_writer_begin(&writer, player + (long)_first_territory_player_bit, "territory-player-exist"))
				{
					stream_write_checked(stream, update->current_territory[player] + 1, k_territory_index_bits);
					stream_write_checked(stream, update->hud_progress[player], k_capture_progress_bits);
				}
				flags_writer_end(&writer);
			}
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}

// Reads a Territories update. Returns true if at least one field is present and validation succeeds.
// Invalid team mappings fail. The PC version also rejects territory indices of 8 or more.
// The caller must check for stream overflow.
// @retail 0x9a8d0
bool c_territories_globals_entity_definition::read_update(long is_creation, dword *flags,
	long state_size, void *state, s_bitstream *stream)
{
	s_territories_globals_update *update = (s_territories_globals_update *)state;
	dword read = 0;
	bool valid = game_engine_globals_read_update(this, &update->globals, stream, &read) != 0;
	if (bitstream_read_flag(stream))
	{
		long territory = 0;
		do
		{
			update->holder_slots[territory] = bitstream_read_number(stream, k_territory_owner_bits) - 1;
			territory++;
		}
		while (territory < k_maximum_territories);
		read |= k_territory_holders_update_flag;
	}
	for (long player = 0; player < k_variant_player_limit; player++)
	{
		if (stream_read_bit(stream))
		{
			update->current_territory[player] = (char)(bitstream_read_number(stream, k_territory_index_bits) - 1);
			// Four bits reach index 14, but a new host has only eight holder slots to look up.
			PORT_SET_IF(update->current_territory[player] >= k_maximum_territories, valid, false);
			update->hud_progress[player] = (byte)bitstream_read_number(stream, k_capture_progress_bits);
			read |= 1 << (player + (long)_first_territory_player_bit);
		}
	}
	bool result;
	if (valid && read)
		result = true;
	else
		result = false;
	*flags = read;
	return result;
}

// Writes a line of text about a pending Territories update into buffer, with the same contents as for Slayer.
// @retail 0x9a650
void c_territories_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_pending_update const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_priority(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "territories update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Juggernaut

// Returns the simulation name for Juggernaut.
// @retail 0x9a9d0
const char *c_juggernaut_globals_entity_definition::get_name()
{
	return "juggernaut-engine-globals";
}

// Returns the bytes needed for the shared state plus the players marked as juggernauts.
// @retail 0x9a9e0
long c_juggernaut_globals_entity_definition::get_state_size()
{
	return sizeof(s_juggernaut_globals_update);
}

// Sets *bits to an estimate of the smallest requested field including 6 presence bits. With no shared field requested,
// the estimate stays at 1 bit.
// @retail 0x9aa00
void c_juggernaut_globals_entity_definition::estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits)
{
	long result = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags) + k_juggernaut_extra_fields;
	if (pending_update->flags & k_juggernaut_players_flag)
		result = MIN(result, k_juggernaut_field_count + k_player_mask_bits);
	*bits = result;
}

// Writes the shared state and juggernauts and returns true if all presence bits fit alongside reserved_bits.
// Only requested fields that fit are sent. One bit after the shared fields tells whether the 16 player bits follow.
// @retail 0x9aad0
bool c_juggernaut_globals_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_juggernaut_globals_update const *update = (s_juggernaut_globals_update const *)state;
	s_bitstream *stream = (s_bitstream *)output_stream;
	bool result = false;
	if (game_engine_globals_write_update(this, reserved_bits + k_juggernaut_extra_fields, requested_flags & k_match_update_mask,
		written_flags, &update->globals, stream))
	{
		s_flags_writer writer;
		flags_writer_initialize(&writer, stream, _juggernaut_players_bit, k_juggernaut_extra_fields,
			requested_flags & k_juggernaut_players_flag, reserved_bits);
		if (writer.space)
		{
			if (flags_writer_begin(&writer, _juggernaut_players_bit, "juggernaut-bitvector-exists"))
				stream_write_checked(stream, update->juggernaut_bitvector, k_player_mask_bits);
			flags_writer_end(&writer);
			*written_flags |= writer.written;
			result = true;
		}
	}
	return result;
}

// Reads a Juggernaut update. Returns true if at least one field is present and the team mapping is valid or absent.
// The caller must check for stream overflow.
// @retail 0x9ac00
bool c_juggernaut_globals_entity_definition::read_update(long is_creation, dword *flags,
	long state_size, void *state, s_bitstream *stream)
{
	s_juggernaut_globals_update *update = (s_juggernaut_globals_update *)state;
	dword read = 0;
	bool valid = game_engine_globals_read_update(this, &update->globals, stream, &read) != 0;
	if (bitstream_read_flag(stream))
	{
		update->juggernaut_bitvector = (word)bitstream_read_number(stream, k_player_mask_bits);
		read |= k_juggernaut_players_flag;
	}
	bool result;
	if (valid && read)
		result = true;
	else
		result = false;
	*flags = read;
	return result;
}

// Writes a line of text about a pending Juggernaut update into buffer, with the same contents as for Slayer.
// @retail 0x9aa40
void c_juggernaut_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_pending_update const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_priority(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "juggernaut update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Statistics: the score table (statborg)

// One row of the score table in an update, the first nine counters of a player or team in s_statborg. They run from
// the round score to the betrayal assists.
struct s_statborg_statistics
{
	short values[k_replicated_score_columns];
};

// The update of the score table. The player rows come first, followed by the team rows, and each row has a presence
// bit. s_replicated_scores in multiplayer_score_tracking.cpp is the same record as plain arrays. The writer here
// needs a record for each row to match the original's code.
struct s_statborg_data
{
	s_statborg_statistics players[k_variant_player_limit];
	s_statborg_statistics teams[k_variant_team_limit];
};

CHECK_SIZE(s_statborg_statistics, 0x12);
CHECK_SIZE(s_statborg_data, 0x1b0);

// Returns the simulation name for the score table.
// @retail 0x9b920
const char *c_game_engine_statborg_entity_definition::get_name()
{
	return "game-engine-statborg";
}

// Returns the bytes needed for all player and team score rows.
// @retail 0x9b930
long c_game_engine_statborg_entity_definition::get_state_size()
{
	return sizeof(s_statborg_data);
}

// Writes a description of the score entity's creation and its relevance.
// A positive fixed creation priority leaves relevance at -1.
// @retail 0x9b960
void c_game_engine_statborg_entity_definition::describe_creation(s_entity_relevance_request *request, long observers,
	long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_settings *entry = &g_network_configuration.creation_settings[request->entity_type];
	if (!(entry->fixed_creation_priority > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->creation_maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "statborg creation: relevance=%5.3f", relevance);
}

// Writes a line of text about a pending score update into buffer: its relevance and its interval in milliseconds.
// A positive fixed priority leaves both values at -1.
// @retail 0x9ba30
void c_game_engine_statborg_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_pending_update const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	simulation_entity_get_update_priority(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "statborg update: relevance=%5.3f:period=%d", relevance, period_ms);
}

// Sets *bits to an estimate of a score update, 24 bits with no rows requested and 18 bits otherwise.
// It compares the number of presence bits with the size of a row in bytes, so the estimate is too low. A single row
// takes 24 presence bits and 144 bits of scores.
// @retail 0x9b9d0
void c_game_engine_statborg_entity_definition::estimate_update_bits(long entity, s_pending_update const *pending_update, long *bits)
{
	dword update_flags = pending_update->flags;
	long result = k_statborg_row_count;
	long row;
	for (row = 0; row < k_variant_player_limit; row++)
	{
		if (update_flags & (1 << row))
			result = MIN(result, (long)sizeof(s_statborg_statistics));
	}
	for (row = 0; row < k_variant_team_limit; row++)
	{
		if (update_flags & (1 << (row + (long)k_variant_player_limit)))
			result = MIN(result, (long)sizeof(s_statborg_statistics));
	}
	*bits = result;
}

// Clears all player and team scores and returns true.
// @retail 0x9bb50
bool c_game_engine_statborg_entity_definition::initialize_state(long creation_size, long creation,
	long state_size, void *state)
{
	memset(state, 0, sizeof(s_statborg_data));
	return true;
}

// Copies the requested player and team score rows into the update and always returns true.
// Only changed rows remain in the mask, which can be empty.
// @retail 0x9bb70
bool c_game_engine_statborg_entity_definition::collect_state_changes(s_entity_slot *entity, long flags_address,
	long state_size, void *state)
{
	game_engine_build_statistics_update(game_engine_statborg_inline(), flags_address, state);
	return true;
}

// Replaces the registered ID of the score entity by the entity's new one if an engine is active,
// the registered ID is not NONE and both IDs have the same slot (low ten bits).
// @retail 0x9bb10
void c_game_engine_statborg_entity_definition::on_identifier_changed(s_entity_slot *entity)
{
	if (g_game_engine_table[g_multiplayer_match_state->engine_index] && g_multiplayer_match_state->statborg_entity_index != NONE)
	{
		if (((entity->id ^ g_multiplayer_match_state->statborg_entity_index) & k_entity_index_mask) == 0)
			g_multiplayer_match_state->statborg_entity_index = entity->id;
	}
}

// Registers the new score entity's identifier in place of the previous one and always returns true.
// @retail 0x9ba90
bool c_game_engine_statborg_entity_definition::create_in_game(s_entity_slot *entity, long creation_size, long creation,
	long flags, long state_size, long state)
{
	s_multiplayer_match_state *match = g_multiplayer_match_state;
	long registered_id = NONE;
	if (g_game_engine_table[match->engine_index])
		registered_id = match->statborg_entity_index;
	if (registered_id != NONE)
		match->statborg_entity_index = NONE;
	match->statborg_entity_index = entity->id;
	return true;
}

// Applies the selected score rows and always returns true.
// Reports each new local betrayal or betrayal assist.
// @retail 0x9bbb0
bool c_game_engine_statborg_entity_definition::apply_update(s_entity_slot *entity, long flags,
	long state_size, void *state)
{
	bool result = false;
	if (game_engine_apply_statistics_update(game_engine_statborg_inline(), flags, state))
		result = true;
	return result;
}

// Clears the score registration and returns true on a full ID match.
// Without an active engine the registered ID is NONE.
// @retail 0x9bad0
bool c_game_engine_statborg_entity_definition::remove_from_game(s_entity_slot *entity)
{
	long registered_id = NONE;
	if (g_game_engine_table[g_multiplayer_match_state->engine_index])
		registered_id = g_multiplayer_match_state->statborg_entity_index;
	long entity_id = entity->id;
	bool result = false;
	if (entity_id == registered_id)
	{
		g_multiplayer_match_state->statborg_entity_index = NONE;
		result = true;
	}
	return result;
}

/* Writes a signed value in the given number of bits. */
static inline void stream_write_signed(s_bitstream *stream, long value, long bit_count)
{
	bitstream_write_number(stream, value & ((1 << bit_count) - 1), bit_count);
}

// Writes requested score rows and returns true if all presence bits fit alongside reserved_bits.
// Each row of nine 16-bit values must leave one extra bit free. Success can mean no rows fit.
// @retail 0x9bbf0
bool c_game_engine_statborg_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	s_statborg_data const *statistics = (s_statborg_data const *)state;
	s_bitstream *stream = (s_bitstream *)output_stream;
	bool result = false;
	s_flags_writer writer;
	flags_writer_initialize(&writer, stream, 0, k_statborg_row_count, requested_flags, reserved_bits);
	if (writer.space)
	{
		long row;
		for (row = 0; row < k_variant_player_limit; row++)
		{
			if (flags_writer_begin(&writer, row, "player-update-exists"))
			{
				for (long column = 0; column < (long)k_replicated_score_columns; column++)
					stream_write_signed(stream, statistics->players[row].values[column], k_statistic_bits);
			}
			flags_writer_end(&writer);
		}
		for (row = 0; row < k_variant_team_limit; row++)
		{
			if (flags_writer_begin(&writer, row + (long)k_variant_player_limit, "team-update-exists"))
			{
				for (long column = 0; column < (long)k_replicated_score_columns; column++)
					stream_write_signed(stream, statistics->teams[row].values[column], k_statistic_bits);
			}
			flags_writer_end(&writer);
		}
		*written_flags |= writer.written;
		result = true;
	}
	return result;
}

/* Reads a signed value of the given number of bits. */
static inline long stream_read_signed(s_bitstream *stream, long bit_count)
{
	long value = bitstream_read_number(stream, bit_count);
	if (value & (1 << (bit_count - 1)))
		value |= ~((1 << bit_count) - 1);
	return value;
}

// Reads player and team scores and returns true if any row is marked present.
// *flags receives the row mask. The caller must check for stream overflow.
// @retail 0x9bd40
bool c_game_engine_statborg_entity_definition::read_update(long is_creation, dword *flags,
	long state_size, void *state, s_bitstream *stream)
{
	s_statborg_data *statistics = (s_statborg_data *)state;
	bool result;
	dword mask = 0;
	long row;
	for (row = 0; row < k_variant_player_limit; row++)
	{
		if (stream_read_bit(stream))
		{
			for (long column = 0; column < (long)k_replicated_score_columns; column++)
				statistics->players[row].values[column] = (short)stream_read_signed(stream, k_statistic_bits);
			mask |= 1 << row;
		}
	}
	for (row = 0; row < k_variant_team_limit; row++)
	{
		if (stream_read_bit(stream))
		{
			for (long column = 0; column < (long)k_replicated_score_columns; column++)
				statistics->teams[row].values[column] = (short)stream_read_signed(stream, k_statistic_bits);
			mask |= 1 << (row + (long)k_variant_player_limit);
		}
	}
	if (mask)
		result = true;
	else
		result = false;
	*flags = mask;
	return result;
}

/* The base class, for the match entity of every game mode. The active engine is the object with the rules of the
   current mode. Most of these methods do nothing unless the engine's entity type is that of the definition. */

// Fills in the initial match state and returns true if this definition belongs to the active game mode.
// A different mode leaves the buffer untouched and returns false.
// @retail 0xa45e0
bool c_game_engine_entity_definition::initialize_state(long creation_size, long creation,
	long state_size, void *state)
{
	bool peer_dispatch_done = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long engine_entity_type = NONE;
	if (engine)
		engine_entity_type = engine->get_simulation_entity_type();
	if (get_entity_type() == engine_entity_type)
	{
		g_game_engine_table[g_multiplayer_match_state->engine_index]->initialize_mode_state(state_size, (s_match_state_update *)state);
		peer_dispatch_done = true;
	}
	return peer_dispatch_done;
}

// Collects requested match changes and returns true if the active engine uses this entity type.
// On success the engine replaces the request mask with the bits for changed fields, possibly none.
// @retail 0xa4650
bool c_game_engine_entity_definition::collect_state_changes(s_entity_slot *entity, long flags_address,
	long state_size, void *state)
{
	bool result = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long engine_entity_type = NONE;
	if (engine)
		engine_entity_type = engine->get_simulation_entity_type();
	if (get_entity_type() == engine_entity_type)
	{
		g_game_engine_table[g_multiplayer_match_state->engine_index]->build_mode_update((dword *)flags_address, state_size, (long)state);
		result = true;
	}
	return result;
}

// Replaces the registered ID of the match entity by the entity's new one if the active engine uses this entity type
// and both IDs have the same slot (low ten bits).
// @retail 0xa46c0
void c_game_engine_entity_definition::on_identifier_changed(s_entity_slot *entity)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long engine_entity_type = NONE;
	if (engine)
		engine_entity_type = engine->get_simulation_entity_type();
	if (get_entity_type() == engine_entity_type)
	{
		if (g_game_engine_table[g_multiplayer_match_state->engine_index] &&
			g_multiplayer_match_state->globals_entity_index != NONE)
		{
			if (((entity->id ^ g_multiplayer_match_state->globals_entity_index) & k_entity_index_mask) == 0)
				g_multiplayer_match_state->globals_entity_index = entity->id;
		}
	}
}

// Applies received fields and returns true if the active engine matches the entity type and accepts them.
// Capture the Flag and Assault ignore the flag swap timer.
// @retail 0xa4730
bool c_game_engine_entity_definition::apply_update(s_entity_slot *entity, long flags,
	long state_size, void *state)
{
	bool result = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long engine_entity_type = NONE;
	if (engine)
		engine_entity_type = engine->get_simulation_entity_type();
	if (get_entity_type() == engine_entity_type)
		result = g_game_engine_table[g_multiplayer_match_state->engine_index]->apply_mode_update(flags, state_size, (long)state);
	return result;
}

// Registers the entity on the new host and returns true if the active engine uses this entity type.
// Capture the Flag and Assault share a type.
// @retail 0xa47a0
bool c_game_engine_entity_definition::accept_on_host_change(s_entity_slot *entity)
{
	bool result = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long engine_entity_type = NONE;
	if (engine)
		engine_entity_type = engine->get_simulation_entity_type();
	if (get_entity_type() == engine_entity_type)
	{
		g_multiplayer_match_state->globals_entity_index = entity->id;
		result = true;
	}
	return result;
}

// Writes a description of the creation of the match entity, including its relevance.
// A positive fixed creation priority leaves relevance at -1.
// @retail 0xa4800
void c_game_engine_entity_definition::describe_creation(s_entity_relevance_request *request, long observers,
	long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_settings *entry = &g_network_configuration.creation_settings[request->entity_type];
	if (!(entry->fixed_creation_priority > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->creation_maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "game engine global creation: relevance=%5.3f", relevance);
}

// Registers the received match entity and returns true if its type matches the active game mode.
// After registration it applies any initial fields. The result of that step does not affect the return value.
// @retail 0xa4880
bool c_game_engine_entity_definition::create_in_game(s_entity_slot *entity, long creation_size, long creation,
	long flags, long state_size, long state)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long registered_id = NONE;
	if (engine)
		registered_id = g_multiplayer_match_state->globals_entity_index;
	long engine_entity_type = NONE;
	if (engine)
		engine_entity_type = engine->get_simulation_entity_type();
	bool result = false;
	if (entity->entity_type == engine_entity_type)
	{
		if (registered_id != NONE)
			g_multiplayer_match_state->globals_entity_index = NONE;
		g_multiplayer_match_state->globals_entity_index = entity->id;
		if (flags)
			g_game_engine_table[g_multiplayer_match_state->engine_index]->apply_mode_update(flags, state_size, state);
		result = true;
	}
	return result;
}

// Clears the match entity registration and returns true on a full ID match.
// Without an active engine the registered ID is NONE.
// @retail 0xa4910
bool c_game_engine_entity_definition::remove_from_game(s_entity_slot *entity)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long registered_id = NONE;
	if (engine)
		registered_id = g_multiplayer_match_state->globals_entity_index;
	bool result = false;
	if (entity->id == registered_id)
	{
		g_multiplayer_match_state->globals_entity_index = NONE;
		result = true;
	}
	return result;
}
