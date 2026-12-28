// @flags /O2 /arch:SSE /Gr
/* These definitions keep a multiplayer match in step across machines. They pack changes into
   small updates, unpack received updates and pass them to the match. Each entity is a record
   shared between machines. A presence bit tells the receiver whether a field follows.
   The simplest example is c_slayer_globals_entity_definition. Its write_update and read_update
   handle just the shared settings. Oddball uses the same format. Capture the Flag and Assault
   share a definition. King of the Hill, Territories and Juggernaut each add their own fields.
   The statistics section covers the player and team score table (statborg). The callbacks in
   c_game_engine_entity_definition at the end connect the simulation to the active game mode. */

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
#include "game_engine_markers.h"
#include "entity_relevance.h"
#include <string.h>
#include "game_engine_entity_definitions.h"
#include "game_engine_state_sync.h"
#include "simulation_update_minimum_size.h"
#include "multiplayer_score_tracking.h"
#include "simulation_relevance.h"
#include "string_format.h"
#include "port_differences.h"

#define MIN(a, b) ((a) < (b) ? (a) : (b))

// Modes with extra fields follow the five shared fields with their own presence bits.
// Capture the Flag (CTF) and Assault creation allow only the shared fields and the defending team.
// game_engine_markers.h shares the reset timer bit and mask with the flag and bomb rules.
enum
{
	_ctf_defending_team_bit = k_match_update_field_count,
	_ctf_swap_timer_bit,
	_ctf_arming_timers_bit = _ctf_reset_timers_bit + 1,
	_ctf_weapon_flags_bit,
	_ctf_bomb_placers_bit,
	k_ctf_field_count,
	k_ctf_extra_fields = k_ctf_field_count - k_match_update_field_count,
	k_ctf_update_defending_team_mask = 1 << _ctf_defending_team_bit,
	k_ctf_swap_timer_flag = 1 << _ctf_swap_timer_bit,
	k_ctf_update_charge_mask = 1 << _ctf_arming_timers_bit,
	k_ctf_update_slot_flags_mask = 1 << _ctf_weapon_flags_bit,
	k_ctf_update_planters_mask = 1 << _ctf_bomb_placers_bit,
	k_ctf_extra_mask = ((1 << k_ctf_field_count) - 1) & ~k_match_update_mask,
	k_ctf_creation_mask = k_match_update_mask | k_ctf_update_defending_team_mask
};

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

// _bits gives the field width on the wire. Player, team, hill and territory indices allow NONE.
enum
{
	k_defensive_team_bits = 4,
	k_swap_timer_bits = 16,
	k_reset_timer_bits = 8,
	k_arming_timer_bits = 9,
	k_weapon_flags_bits = 4,
	k_bomb_placer_bits = 5,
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

// The simulation calls the methods below through c_simulation_entity_definition in
// simulation_entity_table.h. Each virtual method occupies the same slot in both classes.
// Game modes share creation and host transfer. The score table has its own lifetime.
// The interface passes some addresses as longs. Each mode reads state as its own update record
// and output_stream as the stream of bits that carries it.
// A pending update carries the field mask, last send time and observers on the receiving machine.
// The shared size estimate takes a writable pointer to the mask but only reads it.
// Writers need a cleared buffer because they skip the presence bits of omitted fields.
// Creation requires every field selected by the creation mask and the request. Later updates
// can send a subset. Readers leave absent groups unchanged. Callers check for stream overflow.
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
	virtual void estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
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
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
		long size, char *buffer)
	{
	}
};

/* Slayer and Oddball store s_engine_settings. They send only the fields in
   s_game_engine_globals_update, leaving out the last two bytes of the stored record. */
class c_slayer_globals_entity_definition : public c_game_engine_entity_definition
{
public:
	virtual const char *get_name();
	virtual long get_state_size()
	{
		return (long)sizeof(s_engine_settings);
	}
	virtual long get_update_field_count()
	{
		return k_match_update_field_count;
	}
	virtual long get_creation_update_mask();
	virtual void estimate_update_bits(long entity, s_update_state const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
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
	virtual void estimate_update_bits(long entity, s_update_state const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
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
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
		long size, char *buffer);
};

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
	virtual void estimate_update_bits(long entity, s_update_state const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
		long size, char *buffer);
};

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
	virtual void estimate_update_bits(long entity, s_update_state const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
		long size, char *buffer);
};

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
	virtual void estimate_update_bits(long entity, s_update_state const *pending_update, long *bits);
	virtual bool write_update(long is_creation, long requested_flags, dword *written_flags, long state_size, long state,
		long observers, long output_stream, long reserved_bits);
	virtual bool read_update(long is_creation, dword *flags, long state_size, void *state, s_bitstream *stream);
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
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
	virtual void estimate_update_bits(long entity, s_update_state const *pending_update, long *bits);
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
	virtual void describe_update(s_entity_relevance_request const *request, s_update_state const *pending_update,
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

/* The codec reads the occupant mask as unsigned. The hill rules use a signed short
   in s_hill_state_update. */
struct s_king_globals_update
{
	s_game_engine_globals_update globals;
	word shared_settings_tail;
	short hill_index;
	word occupant_mask;
};

/* A territory's holder is a player slot even in team games. Each player's HUD progress
   toward neutralization or capture (0 to 63) can persist after leaving the territory.
   The writer adds one to holder and territory indices so NONE becomes zero.
   This record reads the unsigned territory bytes in s_territories_state_update as signed
   so 0xff means NONE. */
struct s_territories_globals_update
{
	s_game_engine_globals_update globals;
	word shared_settings_tail;
	long holder_slots[k_maximum_territories];
	char current_territory[k_variant_player_limit];
	byte hud_progress[k_variant_player_limit];
};

CHECK_SIZE(s_king_globals_update, 0x28);
CHECK_SIZE(s_territories_globals_update, 0x64);

// Slayer sends just the shared settings.

// Returns the mask of shared settings that may accompany creation of the match entity.
// The caller selects the requested fields from this mask.
// @retail 0x9a140
long c_slayer_globals_entity_definition::get_creation_update_mask()
{
	return k_match_update_mask;
}

// Estimates the smallest requested shared update in bits, or zero if none is requested.
// @retail 0x9a150
void c_slayer_globals_entity_definition::estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
{
	*bits = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags);
}

// Writes requested settings and returns true if the five presence bits and reserved space fit.
// Settings must leave one extra bit free. *written_flags gains the settings sent, possibly none.
// Clear the buffer first. The writer skips omitted fields' presence bits.
// @retail 0x9a200
bool c_slayer_globals_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	return game_engine_globals_write_update(this, reserved_bits, requested_flags, written_flags,
		(s_game_engine_globals_update const *)state, (s_bitstream *)output_stream);
}

// Reads a Slayer or Oddball update. Returns true if any presence bit is set and any team mapping is valid.
// *flags receives the mask even on failure. Invalid mappings can shift later fields.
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

// Reports the relevance score used to set transmission priority and the target interval in milliseconds.
// Relevance measures how much the entity matters to the receiver's observers. A positive fixed priority leaves both
// values at -1. Shared labels use bit numbers as masks, so they can be wrong and always omit the team mapping.
// @retail 0x99830
void c_slayer_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "slayer update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Capture the Flag and Assault

// Returns the simulation name for Capture the Flag and Assault.
// @retail 0x998c0
const char *c_ctf_globals_entity_definition::get_name()
{
	return "ctf-engine-globals";
}

// Returns the bytes needed for shared settings plus the defending team, timers, item flags and planters.
// @retail 0x998d0
long c_ctf_globals_entity_definition::get_state_size()
{
	return sizeof(s_ctf_globals_update);
}

// Estimates the smallest requested CTF or Assault field including 11 presence bits.
// Without a requested shared field the estimate stays at six bits.
// Reset timers, arming timers and weapon flags count all nine slots (one per team and
// one neutral) but omit their per-slot presence bits.
// @retail 0x998e0
void c_ctf_globals_entity_definition::estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
{
	dword update_flags = pending_update->flags;
	long result = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags) + k_ctf_extra_fields;
	if (update_flags & k_ctf_update_defending_team_mask)
		result = MIN(result, k_ctf_field_count + k_defensive_team_bits);
	if (update_flags & k_ctf_swap_timer_flag)
		result = MIN(result, k_ctf_field_count + k_swap_timer_bits);
	if (update_flags & k_ctf_update_reset_timers_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_reset_timer_bits);
	if (update_flags & k_ctf_update_charge_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_arming_timer_bits);
	if (update_flags & k_ctf_update_slot_flags_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_weapon_flags_bits);
	if (update_flags & k_ctf_update_planters_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_bomb_placer_bits);
	*bits = result;
}

// Describes shared fields, relevance and the target update interval for CTF and Assault.
// Omits objective fields. Shared labels and fixed priorities behave as in Slayer.
// @retail 0x99960
void c_ctf_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "ctf update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Writes requested fields and returns true if the 11 outer presence bits fit alongside reserved_bits.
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
				stream_write_checked(stream, update->defensive_team + 1, k_defensive_team_bits);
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
			if (flags_writer_begin(&writer, _ctf_bomb_placers_bit, "player-that-placed-bombs"))
			{
				for (slot = 0; slot < k_objective_slot_count; slot++)
					stream_write_checked(stream, update->bomb_placers[slot] + 1, k_bomb_placer_bits);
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
		update->defensive_team = bitstream_read_number(stream, k_defensive_team_bits) - 1;
		if (update->defensive_team != NONE)
		{
			if (valid && update->defensive_team >= 0 && update->defensive_team < k_variant_team_limit)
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
		read |= k_ctf_swap_timer_flag;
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
		read |= k_ctf_update_charge_mask;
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
		read |= k_ctf_update_slot_flags_mask;
	}

	// Undo the one-based encoding of the players who planted bombs.
	if (stream_read_bit(stream))
	{
		for (slot = 0; slot < k_objective_slot_count; slot++)
			update->bomb_placers[slot] = bitstream_read_number(stream, k_bomb_placer_bits) - 1;
		read |= k_ctf_update_planters_mask;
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

// Describes Oddball's shared fields, relevance and target update interval as in Slayer.
// @retail 0x9a170
void c_oddball_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "oddball update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// King of the Hill

// Returns the simulation name for King of the Hill.
// @retail 0x9a290
const char *c_king_globals_entity_definition::get_name()
{
	return "king-engine-globals";
}

// Returns the bytes needed for shared settings plus the hill and its occupants.
// @retail 0x9a2a0
long c_king_globals_entity_definition::get_state_size()
{
	return sizeof(s_king_globals_update);
}

// Returns the mask of fields allowed at creation. These are the shared settings,
// the hill index and the players in the hill.
// @retail 0x9a2b0
long c_king_globals_entity_definition::get_creation_update_mask()
{
	return k_match_update_mask | k_hill_extra_mask;
}

// Estimates the smallest requested part including 7 flag bits. With no shared part requested,
// the estimate stays at 2 bits.
// @retail 0x9a2c0
void c_king_globals_entity_definition::estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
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

// Reads a King of the Hill update. Returns true if any presence bit is set and any team mapping is valid.
// The hill number and player mask are independent. The caller must check for stream overflow.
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

// Describes King of the Hill's shared fields, relevance and update interval as in Slayer.
// @retail 0x9a310
void c_king_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "king update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Territories

// Returns the simulation name for Territories.
// @retail 0x9a5c0
const char *c_territories_globals_entity_definition::get_name()
{
	return "territories-engine-globals";
}

// Returns the bytes needed for shared settings, holders and each player's territory and progress.
// @retail 0x9a5d0
long c_territories_globals_entity_definition::get_state_size()
{
	return sizeof(s_territories_globals_update);
}

// Returns the creation mask for shared settings, holders and each player's territory and progress.
// @retail 0x9a5f0
long c_territories_globals_entity_definition::get_creation_update_mask()
{
	return k_territory_update_mask;
}

// Estimates the smallest requested part including 22 flag bits. With no shared part requested,
// the estimate stays at 17 bits.
// @retail 0x9a600
void c_territories_globals_entity_definition::estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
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

// Reads a Territories update. Returns true if any presence bit is set and validation succeeds.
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

// Describes the shared fields, relevance and update interval for Territories as in Slayer.
// @retail 0x9a650
void c_territories_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "territories update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Juggernaut

// Returns the simulation name for Juggernaut.
// @retail 0x9a9d0
const char *c_juggernaut_globals_entity_definition::get_name()
{
	return "juggernaut-engine-globals";
}

// Returns the bytes needed for shared settings plus the players marked as juggernauts.
// @retail 0x9a9e0
long c_juggernaut_globals_entity_definition::get_state_size()
{
	return sizeof(s_juggernaut_globals_update);
}

// Estimates the smallest requested part including 6 flag bits. With no shared part requested,
// the estimate stays at 1 bit.
// @retail 0x9aa00
void c_juggernaut_globals_entity_definition::estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
{
	long result = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags) + k_juggernaut_extra_fields;
	if (pending_update->flags & k_juggernaut_players_flag)
		result = MIN(result, k_juggernaut_field_count + k_player_mask_bits);
	*bits = result;
}

// Writes the shared settings and juggernauts and returns true if all presence bits fit alongside reserved_bits.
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

// Reads a Juggernaut update. Returns true if any presence bit is set and any team mapping is valid.
// Shared fields alone suffice. The caller must check for stream overflow.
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

// Describes Juggernaut's shared fields, relevance and update interval as in Slayer.
// @retail 0x9aa40
void c_juggernaut_globals_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "juggernaut update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Statistics updates put the player rows first, followed by the team rows.

// The bitstream handles each row as a record of nine scores ending with betrayal assists, which the
// writer needs to match the original's code.
// s_score_update_packet in multiplayer_score_tracking.cpp indexes the same columns directly.
struct s_statborg_statistics
{
	short values[k_replicated_score_columns];
};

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
// A positive creation weight leaves relevance at -1.
// @retail 0x9b960
void c_game_engine_statborg_entity_definition::describe_creation(s_entity_relevance_request *request, long observers,
	long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
			(s_relevance_observers const *)observers, 0);
	string_format_bounded(buffer, size, "statborg creation: relevance=%5.3f", relevance);
}

// Describes the relevance of a score update and its interval in milliseconds.
// A positive fixed priority leaves both values at -1.
// @retail 0x9ba30
void c_game_engine_statborg_entity_definition::describe_update(
	s_entity_relevance_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "statborg update: relevance=%5.3f:period=%d", relevance, period_ms);
}

// Estimates a score update at 24 bits with no rows requested and 18 bits otherwise.
// It compares the number of flag bits with the size of a row in bytes.
// @retail 0x9b9d0
void c_game_engine_statborg_entity_definition::estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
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

// Updates the active engine's registered score entity ID if the slot (low ten bits) still matches.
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
	s_multiplayer_match_state *globals = g_multiplayer_match_state;
	long registered_id = NONE;
	if (g_game_engine_table[globals->engine_index])
		registered_id = globals->statborg_entity_index;
	if (registered_id != NONE)
		globals->statborg_entity_index = NONE;
	globals->statborg_entity_index = entity->id;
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

/* writes a signed value in the given number of bits */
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

/* reads a signed value of the given number of bits */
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

/* Most callbacks run only when the active engine's simulation entity type matches this definition. */

// Fills in the initial match state and returns true if this definition belongs to the active game mode.
// A different mode leaves the buffer untouched and returns false.
// @retail 0xa45e0
bool c_game_engine_entity_definition::initialize_state(long creation_size, long creation,
	long state_size, void *state)
{
	bool peer_dispatch_done = false;
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long active_type = NONE;
	if (engine)
		active_type = engine->get_simulation_entity_type();
	if (get_entity_type() == active_type)
	{
		g_game_engine_table[g_multiplayer_match_state->engine_index]->initialize_mode_state(state_size, (s_game_type_state_prefix *)state);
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
	long active_type = NONE;
	if (engine)
		active_type = engine->get_simulation_entity_type();
	if (get_entity_type() == active_type)
	{
		g_game_engine_table[g_multiplayer_match_state->engine_index]->build_mode_update((dword *)flags_address, state_size, (long)state);
		result = true;
	}
	return result;
}

// Updates the registered match entity ID if the active engine's entity type
// and the registered slot (low ten bits) both match.
// @retail 0xa46c0
void c_game_engine_entity_definition::on_identifier_changed(s_entity_slot *entity)
{
	c_game_engine_interface *engine = g_game_engine_table[g_multiplayer_match_state->engine_index];
	long active_type = NONE;
	if (engine)
		active_type = engine->get_simulation_entity_type();
	if (get_entity_type() == active_type)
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
	long active_type = NONE;
	if (engine)
		active_type = engine->get_simulation_entity_type();
	if (get_entity_type() == active_type)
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
	long active_type = NONE;
	if (engine)
		active_type = engine->get_simulation_entity_type();
	if (get_entity_type() == active_type)
	{
		g_multiplayer_match_state->globals_entity_index = entity->id;
		result = true;
	}
	return result;
}

// Writes a description of the creation of the match entity, including its relevance.
// A positive creation weight leaves relevance at -1.
// @retail 0xa4800
void c_game_engine_entity_definition::describe_creation(s_entity_relevance_request *request, long observers,
	long size, char *buffer)
{
	real relevance = -1.0f;
	s_creation_weight *entry = &g_network_configuration.creation_weights[request->entity_type];
	if (!(entry->weight > g_math_real_zero))
		relevance = simulation_entities_get_relevance(1, &request->entity_index, entry->maximum_distance,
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
	long previous_id = NONE;
	if (engine)
		previous_id = g_multiplayer_match_state->globals_entity_index;
	long active_type = NONE;
	if (engine)
		active_type = engine->get_simulation_entity_type();
	bool result = false;
	if (entity->handler_index == active_type)
	{
		if (previous_id != NONE)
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
	long previous_id = NONE;
	if (engine)
		previous_id = g_multiplayer_match_state->globals_entity_index;
	bool result = false;
	if (entity->id == previous_id)
	{
		g_multiplayer_match_state->globals_entity_index = NONE;
		result = true;
	}
	return result;
}
