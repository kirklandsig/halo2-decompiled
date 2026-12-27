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
// Creation can include the defending team in CTF and Assault, but omits the timers, flags and planters.
enum
{
	_ctf_defending_team_bit = k_match_update_field_count,
	_ctf_swap_timer_bit,
	_ctf_reset_timers_bit,
	_ctf_arming_timers_bit,
	_ctf_weapon_flags_bit,
	_ctf_bomb_placers_bit,
	k_ctf_field_count,
	k_ctf_extra_fields = k_ctf_field_count - k_match_update_field_count,
	k_ctf_update_defending_team_mask = 1 << _ctf_defending_team_bit,
	k_ctf_swap_timer_flag = 1 << _ctf_swap_timer_bit,
	k_ctf_update_timers_mask = 1 << _ctf_reset_timers_bit,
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

// Widths on the wire. A player, team, hill or territory index includes a code for NONE.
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

// These slots follow the simulation entity interface in unit_player_and_surface_entities.h.
// Game modes share creation and authority takeover. The score table has its own lifetime.
// The interface passes some addresses as longs. Each mode reads state as its own update record
// and output_stream as the stream of bits that carries it.
// A pending update carries the field mask, last send time and observers on the receiving machine.
// The shared size estimate takes a writable pointer to the mask but only reads it.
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
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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
	virtual void describe_creation(s_creation_request *request, long observers, long size, char *buffer);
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
	virtual void describe_update(s_creation_request const *request, s_update_state const *pending_update,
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

/* A territory's holder is a player slot even in a team game. Each player also has a current territory
   and a heads-up display (HUD) progress value from 0 to 63 for neutralizing or capturing it. The codec adds
   one to the signed index so NONE becomes zero. s_territories_state_update stores bytes. */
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

// Writes the shared settings that fit and returns true if the presence bits and reserved space fit.
// The result can be true even when no settings fit.
// @retail 0x9a200
bool c_slayer_globals_entity_definition::write_update(long is_creation, long requested_flags,
	dword *written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
	return game_engine_globals_write_update(this, reserved_bits, requested_flags, written_flags,
		(s_game_engine_globals_update const *)state, (s_bitstream *)output_stream);
}

// Reads a Slayer match update and returns true if at least one field arrives and any team mapping is valid.
// flags receives the fields read even on failure.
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

// Reports the relevance score and the interval between updates.
// The score measures how much the entity matters to the receiving machine's observers.
// The sender uses it to calculate transmission priority. A fixed priority leaves both reported values at -1.
// The shared description tests bit numbers as masks, so its labels can name the wrong fields
// and never mention the team mapping.
// @retail 0x99830
void c_slayer_globals_entity_definition::describe_update(
	s_creation_request const *request, s_update_state const *pending_update, long size, char *buffer)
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

// Estimates the smallest requested part including 11 flag bits. Flags and bombs have one slot
// per team and one neutral slot. The estimates for timers and item flags count all nine slots
// and omit their individual presence bits. With no shared part requested, the initial estimate
// of six extra flag bits is already smaller than every candidate.
// @retail 0x998e0
void c_ctf_globals_entity_definition::estimate_update_bits(long entity, s_update_state const *pending_update, long *bits)
{
	dword update_flags = pending_update->flags;
	long result = game_engine_globals_minimum_update_bits(this, (dword *)&pending_update->flags) + k_ctf_extra_fields;
	if (update_flags & k_ctf_update_defending_team_mask)
		result = MIN(result, k_ctf_field_count + k_defensive_team_bits);
	if (update_flags & k_ctf_swap_timer_flag)
		result = MIN(result, k_ctf_field_count + k_swap_timer_bits);
	if (update_flags & k_ctf_update_timers_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_reset_timer_bits);
	if (update_flags & k_ctf_update_charge_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_arming_timer_bits);
	if (update_flags & k_ctf_update_slot_flags_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_weapon_flags_bits);
	if (update_flags & k_ctf_update_planters_mask)
		result = MIN(result, k_ctf_field_count + k_objective_slot_count * k_bomb_placer_bits);
	*bits = result;
}

// Describes the shared fields, relevance and update interval for Capture the Flag and Assault.
// @retail 0x99960
void c_ctf_globals_entity_definition::describe_update(
	s_creation_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	char flags_string[k_update_description_capacity];
	game_engine_globals_describe_update(this, &pending_update->flags, sizeof(flags_string), flags_string);
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "ctf update: %s relevance=%5.3f: period=%d", flags_string, relevance, period_ms);
}

// Writes the shared and objective fields and returns true if all presence bits fit alongside reserved_bits.
// The shared writer reserves six more bits for the objective fields. written_flags gains the fields that fit,
// which can be none. Adding one to the defending team and planter slots encodes -1 as zero.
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

			// Each slot has a presence bit for each timer and one for its weapon flags.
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

// Reads a Capture the Flag or Assault update and returns true if it contains at least one field
// and passes validation. Invalid shared team data or a defending team above 7 fails validation.
// The swap timer test always passes.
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
		read |= k_ctf_update_timers_mask;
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

// Describes the shared fields, relevance and update interval for Oddball.
// @retail 0x9a170
void c_oddball_globals_entity_definition::describe_update(
	s_creation_request const *request, s_update_state const *pending_update, long size, char *buffer)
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
// Only requested fields that fit are sent. Zero on the stream means there is no hill.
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

// Reads a King of the Hill update and returns true if at least one field arrives and the shared team data is valid.
// The hill number and player mask can arrive independently of each other and of the shared settings.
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

// Describes the shared fields, relevance and update interval for King of the Hill.
// @retail 0x9a310
void c_king_globals_entity_definition::describe_update(
	s_creation_request const *request, s_update_state const *pending_update, long size, char *buffer)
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

// Returns the bytes needed for shared settings plus holders and capture progress.
// @retail 0x9a5d0
long c_territories_globals_entity_definition::get_state_size()
{
	return sizeof(s_territories_globals_update);
}

// Returns the mask of fields allowed at creation. These are the shared settings,
// the territory holders and each player's current territory and capture progress.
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
// The eight holders travel together. Each player has a separate presence bit.
// That bit covers both the player's current territory and capture progress.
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

// Reads a Territories update and returns true if at least one field arrives and the update passes validation.
// The fields are the holders and each player's territory and progress. Invalid shared team data fails
// validation. The PC version also rejects out-of-range territory indices.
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
			// The four bits reach territory 14, which a client that becomes the host would look up.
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

// Describes the shared fields, relevance and update interval for Territories.
// @retail 0x9a650
void c_territories_globals_entity_definition::describe_update(
	s_creation_request const *request, s_update_state const *pending_update, long size, char *buffer)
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

// Reads a Juggernaut update and returns true if at least one field arrives and the shared team data is valid.
// The set of juggernauts is optional. A valid update may contain only shared fields.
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

// Describes the shared fields, relevance and update interval for Juggernaut.
// @retail 0x9aa40
void c_juggernaut_globals_entity_definition::describe_update(
	s_creation_request const *request, s_update_state const *pending_update, long size, char *buffer)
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

// Writes a description of the score entity's creation and its relevance. A fixed creation weight leaves
// relevance at -1.
// @retail 0x9b960
void c_game_engine_statborg_entity_definition::describe_creation(s_creation_request *request, long observers,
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
// @retail 0x9ba30
void c_game_engine_statborg_entity_definition::describe_update(
	s_creation_request const *request, s_update_state const *pending_update, long size, char *buffer)
{
	real relevance = 0.0f;
	long period_ms = 0;
	simulation_entity_get_update_relevance(&relevance, request, pending_update, &period_ms);
	string_format_bounded(buffer, size, "statborg update: relevance=%5.3f:period=%d", relevance, period_ms);
}

// Estimates the minimum size of a score update. It compares the number of flag bits with the size of
// a row in bytes, so requesting any row lowers the estimate.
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

// Takes over the entity's new identifier if its index, the low ten bits, is still that of the statistics.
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

// Forgets the score entity and returns true if it is still the one registered for the match.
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

// Writes the requested score rows that fit and returns true if all row presence bits fit alongside reserved_bits.
// Each row has nine 16-bit values. The function can succeed without writing any row.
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

// Reads the player and team scores and returns true if at least one row arrives.
// flags receives the mask of rows that arrived.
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

// Collects the requested match changes and returns true if this definition belongs to the active game mode.
// The engine replaces the request mask with the flags of the fields that changed. The mask can be empty.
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

// Takes over the entity's new identifier if its index, the low ten bits, is still that of the match's entity.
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

// Applies the received fields and returns true if this game mode is active and accepts the update.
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

// Registers the entity on the new host and returns true if the match still uses this game mode.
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
// A fixed creation weight leaves relevance at -1.
// @retail 0xa4800
void c_game_engine_entity_definition::describe_creation(s_creation_request *request, long observers,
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

// Forgets the match entity and returns true if it is still the one registered for the match.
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
