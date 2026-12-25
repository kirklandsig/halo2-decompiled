// @flags /O2 /arch:SSE /Gr
/* The scoreboard of a multiplayer match: it lays out the title, the rows of the teams and the rows of the
   players, and draws them. The file also has smaller parts of the multiplayer rules, such as the activity
   that a player's marker shows, the prompt after a betrayal, who talks on the voice chat, and the round
   clock. */

#include "saved_game_variant_types.h"
#include "base_definitions.h"
#include "player_datum.h"
#include "camera_storage.h"
#include "globals.h"
#include "slot_handler.h"
#include "game_engine_interface.h"
#include "network_voice_state.h"
#include <string.h>

#include "game_engine_scoreboard.h"
#include "render_device.h"
#include "ctf_assault.h"
#include "localized_string_tables.h"
#include "unicode_string_format.h"
#include "simulation_entity_create.h"
#include "record_pool.h"
#include "player_queries.h"
#include "vector_angle_and_perpendicular.h"
#include "player_control_view.h"
#include "network_session_host_and_peers.h"
#include "items.h"
#include "user_interface_text_parser.h"
#include "unicode_characters.h"
#include "game_engine_state_queries.h"
#include "simulation_world_and_updates.h"
#include "language.h"
#include "string_id_numbers.h"
#include "unicode_strings.h"
#include "game_engine_respawn_rules.h"
#include "game_engine_standings.h"
#include "frustum_projection.h"
#include "text_layout.h"
#include "shader_external_vector.h"

#define PIN(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
#define FLOOR(n, floor) ((n) < (floor) ? (floor) : (n))

/* the multiplayer globals, with the mask of the local users whose view is held black */
struct s_mp_globals_view
{
	byte unknown000[0xf4];
	byte blackout_mask;
	byte unknown0f5[0x304 - 0xf5];
	byte unknown304[4];
};

/* a record of g_player_records; local_user_index is NONE for a player of another machine */
struct s_game_engine_player
{
	byte unknown000[0x28];
	short local_user_index;
	byte unknown02a[0xc0 - 0x2a];
	char team;
	byte unknown0c1[0x21c - 0xc1];
};

/* an object, as the test for a bomb reads it */
struct s_game_engine_object
{
	long definition_index;
};

struct s_game_engine_object_header
{
	byte unknown00[8];
	s_game_engine_object *object;
};

struct s_game_engine_object_definition
{
	byte unknown000[0x290];
	short objective_type;
};

static inline c_game_engine_interface *game_engine_get(void)
{
	return g_game_engine_table[g_multiplayer_match_state->engine_index];
}

__forceinline s_game_engine_player *score_player_get(long player_index)
{
	s_game_engine_player *result = NULL;
	if (player_index != NONE)
	{
		result = &((s_game_engine_player *)g_player_records->data)[player_index & 0xffff];
	}
	return result;
}

// Tells whether the HUD of a player may be drawn: until the scoreboard, which opens in a quarter of a second,
// is fully open.
// @retail 0x161b60
bool game_engine_can_draw_hud(long player_index)
{
	c_game_engine_interface *engine = game_engine_get();
	bool result = true;

	if (engine && player_index != NONE)
	{
		s_game_engine_player *player = score_player_get(player_index);
		short local_user_index = player->local_user_index;

		if (local_user_index != NONE)
		{
			real fraction = (real)g_game_engine_local_state.timers[local_user_index] * g_game_time_globals->seconds_per_tick * 4.0f;

			if (PIN(fraction, 0.0f, 1.0f) >= 1.0f)
			{
				result = false;
			}
		}
	}
	return result;
}

/* the settings of a game, down to the game type */
struct s_game_variant_type_view
{
	byte unknown00[0x44];
	long type;
};

// The lobby and matchmaking use session kind 2 for game types 1 through 4 and 7 through 9.
// All other types use kind 1.
// @retail 0x161c90
long game_variant_get_session_kind(s_game_variant_type_view const *p)
{
	long result = 1;

	switch (p->type)
	{
	case 1:
	case 2:
	case 3:
	case 4:
	case 7:
	case 8:
	case 9:
		result = 2;
		break;
	case 5:
	case 6:
		break;
	}
	return result;
}

/* the multiplayer globals tag and the part of it that has the string list */
struct s_score_header_strings
{
	byte unknown00[0x1c];
	long string_list_index;
};

struct s_score_header_tag
{
	long count;
	s_score_header_strings *elements;
};

PRIVATE __forceinline s_score_header_tag *scoreboard_tag_lookup(long tag_index)
{
	return (s_score_header_tag *)g_tag_instances[tag_index & 0xffff].bytes;
}

PRIVATE __forceinline s_score_header_strings *score_header_strings_get(s_score_header_tag *tag, long index)
{
	return &tag->elements[index];
}

// Copies a string of the multiplayer globals; the buffer stays as it is if they have no string list.
// @retail 0x161ef0
void game_engine_get_localized_text(long string_handle, word *buffer)
{
	s_tag_header_globals *globals = g_globals_tag;

	if (globals && globals->index != NONE)
	{
		s_score_header_tag *tag = scoreboard_tag_lookup(globals->index);
		s_score_header_strings *entry = score_header_strings_get(tag, 0);

		if (entry->string_list_index != NONE)
		{
			localized_text_copy(entry->string_list_index, string_handle, buffer);
		}
	}
}

// Forgets the simulation entities of the match, its statistics and its sixteen players. This happens when
// loading a saved copy turns a network game into a local one.
// @retail 0x162420
void game_engine_clear_simulation_entities(void)
{
	long i;

	g_multiplayer_match_state->globals_entity_index = NONE;
	g_multiplayer_match_state->statborg_entity_index = NONE;
	for (i = 0; i < 16; i++)
	{
		g_multiplayer_match_state->slots[i] = NONE;
	}
}

// Tells whether an object is the bomb of an Assault game (game type 9).
// @retail 0x162b10
bool game_engine_is_assault_bomb(long object_index)
{
	bool result = false;

	if (g_current_game->engine_index == _match_engine_assault && object_index != NONE)
	{
		s_game_engine_object *object = ((s_game_engine_object_header *)g_object_headers->data)[object_index & 0xffff].object;
		s_game_engine_object_definition *definition = (s_game_engine_object_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;

		if (definition->objective_type == 1)
		{
			result = true;
		}
	}
	return result;
}

// Returns the part of the arming time that a bomb was charged, 0 to 1, and 0 outside Assault.
// @retail 0x162b70
real assault_bomb_get_arming_progress(long object_index)
{
	if (g_current_game->engine_index == _match_engine_assault)
	{
		return assault_bomb_charge_fraction(object_index);
	}
	return 0.0f;
}

// Checks whether a local user's view is held black while level geometry loads. The hold times out
// after about three seconds. Each draw during the hold adds a tick to each HUD message timestamp.
// @retail 0x163040
bool game_engine_is_blackout_held(long index)
{
	bool result = false;

	if (game_engine_get())
	{
		result = (((s_mp_globals_view *)g_multiplayer_match_state)->blackout_mask & (1 << index)) != 0;
	}
	return result;
}

// @retail 0x1630b0
void array_fill_sixteen_longs(long *values, long value)
{
	long i;

	for (i = 0; i < 16; i++)
	{
		values[i] = value;
	}
}

// Writes a time as minutes and seconds, with a space in place of 0 minutes.
// @retail 0x161be0
void game_engine_format_time(long seconds, word *text)
{
	word minutes_text[0x100];
	word seconds_text[0x100];
	long minutes = seconds / 60;
	long remainder = seconds - minutes * 60;

	minutes_text[0] = 0;
	seconds_text[0] = 0;
	if (minutes == 0)
	{
		unicode_string_format(minutes_text, (const word *)L" ");
	}
	else
	{
		unicode_string_format(minutes_text, (const word *)L"%d", minutes);
	}
	if (remainder <= 9)
	{
		unicode_string_format(seconds_text, (const word *)L"0%d", remainder);
	}
	else
	{
		unicode_string_format(seconds_text, (const word *)L"%d", remainder);
	}
	unicode_string_format(text, (const word *)L"%s:%s", minutes_text, seconds_text);
}

struct s_game_engine_respawn_player
{
	byte unknown000[2];
	word flags;
	byte unknown004[0x28 - 0x4];
	short local_user_index;
	byte unknown02a[2];
	long unit_index;
	byte unknown030[0x190 - 0x30];
	long betrayal_prompt_start_time;
	byte unknown194[0x1b0 - 0x194];
	long betrayer_player_index;
	byte unknown1b4[0xc4 + 0x100 - 0x1b4];
};

/* the same player as a possible betrayer; bit 1 of flags means that the player has left */
struct s_game_engine_player_view
{
	byte unknown000[2];
	word flags;
	byte unknown004[0x28 - 0x4];
	short local_user_index;
	byte unknown02a[0xc4 - 0x2a];
	bool active;
};

static inline s_game_engine_respawn_player *game_engine_player_get(long player_index)
{
	return (s_game_engine_respawn_player *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
}

/* The death marker stays at the death position until its timer expires. Activity on the
   player's marker is 0 for none, 1 for shots, 3 for hits, 4 for button mask 0x100 and 5 for 0x80.
   The queued activity in next_state waits for state_ticks to reach zero. */
struct s_game_engine_player_info
{
	bool has_death_marker;
	byte unknown01[3];
	point3f death_position;
	short death_marker_duration_ticks;
	short death_marker_remaining_ticks;
	char waypoint_action;
	byte state_ticks;
	char next_state;
	byte unknown17;
};

// All machines count down the death marker. Only the host or local game advances marker activity.
// When the current activity expires, the next one lasts half a second. Changes go to clients (mode 4).
// @retail 0x162a30
void player_marker_update(long player_index)
{
	long index = player_index & 0xffff;
	s_game_engine_player_info *info = (s_game_engine_player_info *)&g_multiplayer_match_state->players[index];

	if (g_current_game->simulation_mode != 4)
	{
		long previous = info->waypoint_action;

		if (info->state_ticks != 0 && --info->state_ticks == 0)
		{
			if (info->next_state != 0)
			{
				info->waypoint_action = info->next_state;
				info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * 0.5f);
				info->next_state = 0;
			}
			else
			{
				info->waypoint_action = 0;
				info->state_ticks = 0;
			}
		}
		if (previous != info->waypoint_action && game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, 4);
			}
		}
	}
	if (info->death_marker_duration_ticks != 0)
	{
		long time = info->death_marker_remaining_ticks - 1;

		time = time > 0 ? time : 0;
		info->death_marker_remaining_ticks = (short)time;
		if ((short)time == 0)
		{
			info->has_death_marker = false;
			info->death_marker_duration_ticks = 0;
			info->death_marker_remaining_ticks = 0;
		}
	}
}

// Keeps the teammate who betrayed a player, for the prompt, and tells the clients. Only the first one counts
// until the player lives again.
// @retail 0x162bf0
void game_engine_record_betrayer(long player_index, long betrayer_player_index)
{
	s_game_engine_respawn_player *player = game_engine_player_get(player_index);

	if (player->betrayer_player_index == NONE)
	{
		player->betrayer_player_index = betrayer_player_index;
		if (game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)player_index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, 0x40);
			}
		}
	}
}

// Returns the betrayer's index through betrayer_player_index for ten seconds while the victim is dead
// and the betrayer is active, still in the game and on another machine. Flag 0x1000 records that the
// timer started. It stays set after timeout until one of those conditions fails.
// @retail 0x162c50
bool game_engine_has_betrayal_prompt(long player_index, long *betrayer_player_index)
{
	bool result = false;
	s_game_engine_respawn_player *player = game_engine_player_get(player_index);

	if (player->unit_index == NONE)
	{
		long other_index = player->betrayer_player_index;

		if (other_index != NONE)
		{
			s_game_engine_player_view *other = (s_game_engine_player_view *)record_pool_lookup(g_player_records, other_index);

			if (other && other->active && other->local_user_index == NONE && !(other->flags & 2))
			{
				long ticks = g_game_time_globals->ticks_per_second * 10;

				if (!(player->flags & 0x1000))
				{
					player->flags |= 0x1000;
					player->betrayal_prompt_start_time = g_game_time_globals->game_time;
				}
				if (g_game_time_globals->game_time - player->betrayal_prompt_start_time < ticks)
				{
					*betrayer_player_index = other_index;
					result = true;
				}
				goto done;
			}
		}
	}
	player->flags &= ~0x1000;
	player->betrayal_prompt_start_time = 0;
	done:
	return result;
}

/* the iterator of player_iterator_next, which skips the players who left */
struct s_game_engine_player_iterator
{
	byte *datum;
	s_record_pool *data;
	long datum_index;
	long index;
};

// Returns the player with the shortest uninterrupted run of audible speech for this local user.
// Only runs of 4 through 32766 ticks qualify. Returns NONE if no player qualifies.
// @retail 0x162fd0
long voice_get_recent_talker(long index)
{
	s_game_engine_player_iterator iterator;
	long result = NONE;
	short best = 0x7fff;

	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next((long *)&iterator))
	{
		long value = g_game_engine_local_state.talking_frames[index][iterator.datum_index & 0xffff];

		if (value >= 4 && value < best)
		{
			best = (short)value;
			result = iterator.datum_index;
		}
	}
	return result;
}

/* the object of the voice chat (network_voice.h), whose initialized flag is at +4 */
class c_voice_xhv;
extern c_voice_xhv g_voice_xhv;
bool voice_player_is_speaking(long player_index);

/* the next local user after user_index (NONE for the first) who has a player, or NONE */
static inline long voice_next_local_user(long user_index)
{
	long result = NONE;
	long start = user_index == NONE ? 0 : user_index + 1;

	for (long i = start; i < 4; i++)
	{
		if (g_local_player_assignments->entries[i] != NONE)
		{
			result = i;
			break;
		}
	}
	return result;
}

static inline bool voice_listener_has_talker_route(long listener_index, long talker_index)
{
	dword speaker_mask = 0;

	if (g_voice_routing.settings.initialized)
		speaker_mask = g_voice_routing.settings.speaker_talker_masks[listener_index];

	dword heard = 0;

	if (g_voice_routing.settings.initialized)
		heard = g_voice_routing.settings.headset_talker_masks[listener_index];
	return ((speaker_mask | heard) & (1 << talker_index)) != 0;
}

static inline bool voice_is_talker_audible(long listener_index, long talker_index)
{
	if (!g_voice_globals.initialized || !(*(bool *)((byte *)&g_voice_xhv + 4)))
		return false;
	if (!voice_player_is_speaking(talker_index))
		return false;
	return voice_listener_has_talker_route(listener_index, talker_index);
}

/* Counts for each local user the ticks in a row that each player of another machine has been heard talking.
   The counts of silent players and of users without a player go back to 0. */
// @retail 0x162de0
void voice_update_talking_frames(void)
{
	struct { dword talking; dword users; s_game_engine_player_iterator iterator; } state;
	long user_index;

	state.users = 0;

	for (user_index = voice_next_local_user(NONE); user_index != NONE; user_index = voice_next_local_user(user_index))
	{
		if (user_index != NONE)
		{
			long player_index = g_local_player_assignments->entries[user_index];

			if (player_index != NONE)
			{
				long other_index;

				state.iterator.index = NONE;
				state.iterator.datum_index = NONE;
				state.talking = 0;
				state.iterator.data = g_player_records;
				while (player_iterator_next((long *)&state.iterator))
				{
					long talker = state.iterator.datum_index;

					if (talker != player_index && *(short *)(state.iterator.datum + 0x28) == NONE)
					{
						if (voice_is_talker_audible(player_index & 0xffff, talker & 0xffff))
						{
							g_game_engine_local_state.talking_frames[user_index][talker & 0xffff]++;
							state.talking |= 1 << (talker & 0xffff);
						}
					}
				}
				for (other_index = 0; other_index < 16; other_index++)
				{
					if (!((word)state.talking & (1 << other_index)))
					{
						g_game_engine_local_state.talking_frames[user_index][other_index] = 0;
					}
				}
				state.users |= 1 << user_index;
			}
		}
	}
	short (*row)[16];

	for (user_index = 0, row = g_game_engine_local_state.talking_frames; user_index < 4; user_index++, row++)
	{
		if (!((word)state.users & (1 << user_index)))
		{
			memset(row, 0, sizeof(*row));
		}
	}
}

/* the game options, with the time limit of a round in seconds */
struct s_game_options_time_view
{
	byte unknown000[0x190];
	long time_limit;
};

/* the multiplayer globals, with the game time at which the round began */
struct s_mp_globals_time_view
{
	byte unknown000[0x70];
	long start_time;
};

bool g_game_engine_clock_change_announced;

#include "game_engine_events.h"
#include "data_array.h"

// Returns the ticks left after the game type adjusts the round clock for extra time. With flag set,
// the first adjustment triggers event 0x25 outside client mode (4). An unadjusted result with flag
// set allows the next adjustment to trigger another announcement.
// @retail 0x162470
long game_engine_round_ticks_remaining(bool flag)
{
	long time_limit = ((s_game_options_time_view *)g_current_game)->time_limit;
	long elapsed = FLOOR(g_game_time_globals->game_time - ((s_mp_globals_time_view *)g_multiplayer_match_state)->start_time, 0);
	long time_left = FLOOR(g_game_time_globals->ticks_per_second * time_limit - elapsed, 0);
	long previous_time_left = time_left;

	time_left = g_game_engine_table[g_multiplayer_match_state->engine_index]->get_round_ticks_remaining(time_left, flag, true);
	if (flag)
	{
		if (time_left != previous_time_left)
		{
			if (!g_game_engine_clock_change_announced)
			{
				s_event event;

				game_engine_event_initialize_inline(&event, 0, 0x25);
				if (g_current_game->simulation_mode != 4)
				{
					simulation_event_send_game_engine(&event);
					game_engine_event_dispatch(&event);
				}
				g_game_engine_clock_change_announced = true;
			}
		}
		else
		{
			g_game_engine_clock_change_announced = false;
		}
	}
	return time_left;
}

/* a unit, down to its velocity */
struct s_game_engine_unit_view
{
	byte unknown000[0x88];
	vector3f velocity;
};

// Checks for a player less than 10 units away moving faster than 1.5 units per second at less than 15 degrees
// from the direction to the object. Height is ignored. This can delay removal of abandoned items,
// but an ordinary weapon without ammunition gets no such protection.
// @retail 0x161cd0
bool object_has_approaching_player(long object_index)
{
	s_game_engine_player_iterator iterator;
	point3f position;
	bool result = false;

	object_get_world_position(object_index, &position);
	iterator.data = g_player_records;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (player_iterator_next_with_unit((long *)&iterator))
	{
		long unit_index = ((s_game_engine_respawn_player *)iterator.datum)->unit_index;
		s_game_engine_unit_view *unit = (s_game_engine_unit_view *)((s_game_engine_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
		vector3f direction;
		vector3f velocity = unit->velocity;
		point3f unit_position;

		object_get_world_position(unit_index, &unit_position);
		direction.i = position.x - unit_position.x;
		direction.j = position.y - unit_position.y;
		direction.k = 0.0f;
		velocity.k = 0.0f;
		if (direction.i * direction.i + direction.j * direction.j < 100.0f &&
			velocity.i * velocity.i + velocity.j * velocity.j > 2.25f &&
			vector3f_angle_between(&velocity, &direction) < 0.2617994f)
		{
			result = true;
			break;
		}
	}
	return result;
}

/* a player, with the player whose name shows under the reticle and the opacity of the name, 0 to 0x100 */
struct s_game_engine_player_time_view
{
	byte unknown000[0x28];
	short local_user_index;
	byte unknown02a[0x1a0 - 0x2a];
	long target_index;
	byte unknown1a4[0x1aa - 0x1a4];
	short target_time;
};

// Fades the name of the player whom a local player aims at. It appears in a quarter of a second. It goes in a
// second if the player aims at nobody, or in a quarter of a second for the name of another player, which
// follows once the old name is gone.
// @retail 0x161f30
void player_name_update_target_fade(long player_index)
{
	s_game_engine_player_time_view *player = (s_game_engine_player_time_view *)(g_player_records->data + (player_index & 0xffff) * 0x21c);
	long target_index = NONE;
	long fast_ticks = real_to_long(256.0f / (g_game_time_globals->ticks_per_second * 0.25f));
	long slow_ticks = real_to_long(256.0f / g_game_time_globals->ticks_per_second);
	if (player->local_user_index != NONE)
	{
		target_index = player_control_find_aimed_player(player->local_user_index);
	}
	if (player->target_index != target_index)
	{
		if (player->target_time > 0 && target_index == NONE)
		{
			player->target_time = player->target_time - slow_ticks > 0 ? player->target_time - slow_ticks : 0;
		}
		else if (player->target_time > 0 && target_index != NONE)
		{
			player->target_time = player->target_time - fast_ticks > 0 ? player->target_time - fast_ticks : 0;
		}
		if (player->target_time == 0)
		{
			player->target_index = target_index;
		}
	}
	else
	{
		long time = player->target_time;

		if (time + fast_ticks > 0x100)
		{
			time = 0x100;
		}
		else
		{
			time += fast_ticks;
		}
		player->target_time = (short)time;
	}
}

// Outside client mode, show one activity for half a second and queue one more. A third distinct
// activity replaces the queued one, which starts immediately unless a hit (3) is showing. Repeating
// the current activity refreshes it unless a hit waits. Zero clears both. Clients receive changes.
// @retail 0x1628f0
void player_marker_set_activity(long player_index, char state)
{
	long index = player_index & 0xffff;
	s_game_engine_player_info *info = (s_game_engine_player_info *)&g_multiplayer_match_state->players[index];

	if (g_current_game->simulation_mode != 4)
	{
		long previous = info->waypoint_action;

		if (state == 0)
		{
			info->waypoint_action = 0;
			info->state_ticks = 0;
			info->next_state = 0;
		}
		else if (info->waypoint_action == 0)
		{
			info->waypoint_action = state;
			info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * 0.5f);
		}
		else if (state != info->waypoint_action)
		{
			if (state != info->next_state)
			{
				if (info->next_state == 0)
				{
					info->next_state = state;
				}
				else
				{
					if (info->waypoint_action != 3)
					{
						info->waypoint_action = info->next_state;
						info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * 0.5f);
					}
					info->next_state = state;
				}
			}
		}
		else if (state == 3 || info->next_state != 3)
		{
			info->state_ticks = (byte)real_to_long(g_game_time_globals->ticks_per_second * 0.5f);
		}
		if (previous != info->waypoint_action && game_engine_get())
		{
			long slot = g_multiplayer_match_state->slots[(short)index];

			if (slot != NONE)
			{
				simulation_entity_mark_changed(slot, 4);
			}
		}
	}
}

class c_network_game_session;

/* g_simulation_session_tracker, down to the session */
struct s_simulation_watcher_session_view
{
	byte unknown00[0xc];
	c_network_game_session *session;
};

// A betrayal victim can request a boot. Announce it with event 0x26 before looking up the player's
// machine. Only the session host can carry out the boot.
// @retail 0x162d00
void game_engine_boot_player(long player_index)
{
	byte *player = datum_get_inlined(g_player_records, player_index);

	if (player)
	{
		s_event event;
		c_network_game_session *session;
		long member_index;

		game_engine_event_initialize_inline(&event, 0, 0x26);
		game_engine_event_set_effect_player_inline(&event, player_index);
		game_engine_event_send_inline(&event);
		session = ((s_simulation_watcher_session_view *)g_simulation_session_tracker)->session;
		member_index = network_session_find_member_by_machine(session, (s_session_machine_address const *)(player + 0x14));
		if (member_index != NONE)
		{
			network_session_host_boot_member(session, member_index);
		}
	}
}

/* a kill plane of the scenario: what falls below its height is lost */
struct s_scenario_kill_plane_height
{
	byte unknown00[8];
	real height;
};

struct s_scenario_kill_planes_view
{
	byte unknown000[0x318];
	long kill_plane_count;
	s_scenario_kill_plane_height *kill_planes;
};

/* Tests the item's carried position against the first kill plane. A zero height disables the test.
   The item index check rejects zero, not NONE. */
// @retail 0x162b90
bool item_is_below_kill_plane(long item_index)
{
	bool result = false;
	s_scenario_kill_planes_view *scenario = (s_scenario_kill_planes_view *)g_scenario;

	if (scenario->kill_plane_count > 0)
	{
		s_scenario_kill_plane_height *kill_plane = scenario->kill_planes;

		if (kill_plane->height != 0.0f && item_index)
		{
			point3f position;

			item_get_carried_position(item_index, &position);
			if (kill_plane->height > position.z)
			{
				result = true;
			}
		}
	}
	return result;
}

#include "text_drawing_buffer.h"

/* The score column shows points or time, depending on the game. */
struct s_game_engine_score_row
{
	s_text_widget_a place;
	s_text_widget_b name;
	s_text_widget_a rounds_won;
	s_text_widget_a score_value;
};

/* which of the two columns are shown; the start of s_game_engine_scoreboard */
struct s_score_row_columns
{
	bool score_value;
	bool rounds_won;
};

/* the game options, down to the number of the game type */
struct s_scoreboard_game_options
{
	byte unknown000[0x180];
	long mode;
};

/* A team row is 0x105 wide by 0x14 high at (x, y). Place takes 0x19, rounds won take 0x32,
   points or time take 0x36 and the name fills the rest. The team color gives the background
   at quarter opacity and a lighter text color. dim darkens the text for teams with no players left. */
// @retail 0x1600f0
void game_engine_score_row_build(short const *position, s_score_row_columns const *columns, color3f const *color, real alpha,
	word const *name, long place, long rounds_won, long score_value, bool dim, s_game_engine_score_row *row)
{
	long rounds_won_width;
	long score_width;
	long name_width;
	color4f row_background;
	color4f field_24;
	short_rectangle2d bounds;
	s_text_buffer buffer;
	word score_text[0x100];

	buffer.text[0] = 0;
	score_text[0] = 0;
	rounds_won_width = columns->rounds_won ? 0x32 : 0;
	score_width = columns->score_value ? 0x36 : 0;
	name_width = 0xec - score_width - rounds_won_width;
	row_background.alpha = alpha * 0.25f;
	row_background.red = color->red;
	row_background.green = color->green;
	row_background.blue = color->blue;
	field_24.alpha = alpha;
	field_24.red = color->red * 0.3f + 0.7f;
	field_24.green = color->green * 0.3f + 0.7f;
	field_24.blue = color->blue * 0.3f + 0.7f;
	if (dim)
	{
		field_24.red *= 0.4f;
		field_24.green *= 0.4f;
		field_24.blue *= 0.4f;
	}

	text_buffer_format(&buffer, (const word *)L"%d", place);
	bounds.left = position[0];
	bounds.top = position[1];
	bounds.right = bounds.left + 0x19;
	bounds.bottom = bounds.top + 0x14;
	row->place.initialize(&bounds, &row_background, &field_24, buffer.text, 6, true);

	bounds.left = position[0] + 0x19;
	bounds.top = position[1];
	bounds.right = bounds.left + (short)name_width;
	bounds.bottom = bounds.top + 0x14;
	row->name.initialize(&bounds, &row_background, &field_24, name, 0x14, false);

	if (rounds_won_width)
	{
		text_buffer_format(&buffer, (const word *)L"%d", rounds_won);
		bounds.left = position[0] + (short)name_width + 0x19;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)rounds_won_width;
		bounds.bottom = bounds.top + 0x14;
		row->rounds_won.initialize(&bounds, &row_background, &field_24, buffer.text, 6, true);
	}
	else
	{
		row->rounds_won.valid = false;
	}

	if (score_width)
	{
		long mode = ((s_scoreboard_game_options *)g_current_game)->mode;

		if (mode >= 3 && (mode <= 4 || mode == 8))
		{
			game_engine_format_time(score_value, score_text);
		}
		else
		{
			unicode_string_format(score_text, (const word *)L"%d", score_value);
		}
		bounds.left = position[0] + (short)rounds_won_width + (short)name_width + 0x19;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)score_width;
		bounds.bottom = bounds.top + 0x14;
		row->score_value.initialize(&bounds, &row_background, &field_24, score_text, 6, true);
	}
	else
	{
		row->score_value.valid = false;
	}
}

/* a player's row of the scoreboard, with the player's icon and the quality of the connection */
struct s_game_engine_player_row
{
	s_text_widget_a place;
	s_text_widget_a icon;
	s_text_widget_b name;
	s_text_widget_a rounds_won;
	s_text_widget_a score_value;
	s_text_widget_c connection;
};

/* The third switch controls rounds won in individual player rows. */
struct s_player_row_columns
{
	bool score_value;
	byte unknown01;
	bool player_rounds_won;
};

#include <wchar.h>

void game_engine_score_to_text(long score_value, word *buffer);

struct s_player_connection_statistics
{
	byte unknown00[0x10];
};

/* the multiplayer globals, with the connection statistics of each player */
struct s_multiplayer_match_state_connections_view
{
	byte unknown000[0x6dc];
	s_player_connection_statistics connections[16];
};

/* A player row adds a 0x14-wide icon after the place and an optional 7-wide connection indicator.
   The first text character stores the connection quality or icon choice (0 for player, 1 for dead
   during a round, 2 for none). hide_place leaves the name and any available connection indicator. */
// @retail 0x1603f0
void game_engine_player_row_build(short const *position, real alpha, long player_index, word const *name, long place,
	long rounds_won, long score_value, bool hide_connection, bool show_icon, bool hide_place, color3f const *color, bool dim,
	s_game_engine_player_row *row, s_player_row_columns const *columns)
{
	long rounds_won_width;
	long score_width;
	long name_width;
	long quality;
	color4f row_background;
	color4f field_24;
	short_rectangle2d bounds;
	s_text_buffer buffer;
	word name_text[0x100];
	word parsed_name[0x100];
	word score_text[0x100];

	buffer.text[0] = 0;
	score_text[0] = 0;
	rounds_won_width = columns->player_rounds_won ? 0x32 : 0;
	score_width = columns->score_value ? 0x36 : 0;
	name_width = 0xd8 - score_width - rounds_won_width;
	row_background.alpha = alpha * 0.25f;
	row_background.red = color->red;
	row_background.green = color->green;
	row_background.blue = color->blue;
	field_24.alpha = alpha;
	field_24.red = color->red * 0.3f + 0.7f;
	field_24.green = color->green * 0.3f + 0.7f;
	field_24.blue = color->blue * 0.3f + 0.7f;
	if (dim)
	{
		field_24.red *= 0.4f;
		field_24.green *= 0.4f;
		field_24.blue *= 0.4f;
	}

	if (!hide_place)
	{
		text_buffer_format(&buffer, (const word *)L"%d", place);
		bounds.left = position[0];
		bounds.top = position[1];
		bounds.right = bounds.left + 0x19;
		bounds.bottom = bounds.top + 0x14;
		row->place.initialize(&bounds, &row_background, &field_24, buffer.text, 6, true);
	}
	else
	{
		row->place.valid = false;
	}
	if (!hide_place)
	{
		bounds.left = position[0] + 0x19;
		bounds.top = position[1];
		bounds.right = bounds.left + 0x14;
		bounds.bottom = bounds.top + 0x14;
		row->icon.initialize(&bounds, &row_background, &field_24, (const word *)L"", 1, false);
		if (show_icon && game_engine_is_round_active())
			row->icon.text[0] = 1;
		else
			row->icon.text[0] = dim ? 2 : 0;
		*(long *)row->icon.icon_player_index = player_index;
		row->icon.color_b.alpha = alpha;
	}
	else
	{
		row->icon.valid = false;
	}

	name_text[0] = 0;
	unicode_string_copy(name_text, name, 0x100);
	unicode_string_copy(parsed_name, name_text, 0x100);
	parse_text_substitutions(parsed_name, 0x100);
	unicode_string_copy(name_text, parsed_name, 0x100);
	/* The name width has no cast in the next two cells, to match the original's code. */
	bounds.left = position[0] + 0x2d;
	bounds.top = position[1];
	bounds.right = bounds.left + name_width;
	bounds.bottom = bounds.top + 0x14;
	row->name.initialize(&bounds, &row_background, &field_24, name_text, 0x14, false);

	if (rounds_won_width && !hide_place)
	{
		text_buffer_format(&buffer, (const word *)L"%d", rounds_won);
		bounds.left = position[0] + name_width + 0x2d;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)rounds_won_width;
		bounds.bottom = bounds.top + 0x14;
		row->rounds_won.initialize(&bounds, &row_background, &field_24, buffer.text, 6, true);
	}
	else
	{
		row->rounds_won.valid = false;
	}

	if (score_width && !hide_place)
	{
		game_engine_score_to_text(score_value, score_text);
		bounds.left = position[0] + (short)name_width + (short)rounds_won_width + 0x2d;
		bounds.top = position[1];
		bounds.right = bounds.left + (short)score_width;
		bounds.bottom = bounds.top + 0x14;
		row->score_value.initialize(&bounds, &row_background, &field_24, score_text, 6, true);
	}
	else
	{
		row->score_value.valid = false;
	}

	row->connection.valid = false;
	if (!hide_connection)
	{
		quality = 1;
		if (simulation_connection_get_quality(&((s_multiplayer_match_state_connections_view *)g_multiplayer_match_state)->connections[player_index & 0xffff],
			&quality))
		{
			bounds.left = position[0] + (short)score_width + (short)name_width + (short)rounds_won_width + 0x2d;
			bounds.top = position[1];
			bounds.right = bounds.left + 7;
			bounds.bottom = bounds.top + 0x14;
			row->connection.initialize(&bounds, &row_background, &field_24, (const word *)L"", 2, true);
			row->connection.text[0] = (word)quality;
			row->connection.color_b.alpha = alpha;
		}
	}
}

#include "render_view_records.h"
#include "player_team_colors.h"
#include <xtl.h>

struct s_event_name_buffer
{
	word text[0x100];
	void game_engine_event_player_name(long player_index);
	void game_engine_event_team_name(long team);
};
bool game_engine_get_status_text(long player_index, word *buffer, long size, long suppress_score);

/* The players and teams in the order of their ranks. A rank is twice the number of those who are better, plus
   one for a tie. */
struct s_score_display
{
	long players[16];
	short teams[8];
	char player_ranks[16];
	char team_ranks[8];
	short player_count;
	short team_count;
};

struct s_string_reference
{
	long string_handle;
	long offset;
};
struct s_string_table
{
	s_string_reference *references;
	char *data;
	long count;
	long data_size;
	long references_offset;
	long data_offset;
	bool loaded;
	byte field_19[3];
};

/* a player's row; selected marks the player whose view the scoreboard is drawn in */
struct s_scoreboard_player_entry
{
	s_game_engine_player_row row;
	bool selected;
	byte field_1c5[3];
};
/* Team and player rows have separate switches for the rounds won column. */
struct s_game_engine_scoreboard
{
	bool score_value;
	bool rounds_won;
	bool player_rounds_won;
	byte field_3;
	s_text_widget_d title;
	s_text_widget_b place;
	s_text_widget_b name;
	s_text_widget_b rounds_won_label;
	s_text_widget_b score_value_label;
	s_text_widget_b unused_header_cell;
	s_game_engine_score_row teams[8];
	long team_count;
	s_scoreboard_player_entry players[16];
	long player_count;
};

struct s_short_point2d
{
	short x;
	short y;
};

/* Shows the rounds won if the options have more than one round, for the players only without teams. */
PRIVATE __forceinline void score_panel_set_score_columns(s_game_engine_scoreboard *panel)
{
	if (g_current_game->round_limit)
	{
		panel->rounds_won = true;
		panel->player_rounds_won = !game_engine_is_team_game();
	}
	else
	{
		panel->rounds_won = false;
		panel->player_rounds_won = false;
	}
}

/* Centers the scoreboard horizontally and limits scrolling to the rows beyond the view. As alpha
   rises from 0 to 1, rows fade in from top to bottom. The finish countdown switches the display from
   this round's scores to totals across rounds. */
// @retail 0x1608e0
void __stdcall game_engine_scoreboard_build(long player_index, s_game_engine_scoreboard *panel, real alpha)
{
	s_game_engine_player *local_player =
		&((s_game_engine_player *)g_player_records->data)[player_index & 0xffff];
	byte *scores = NULL;
	if (game_engine_get())
		scores = (byte *)g_multiplayer_match_state + 0x304;
	s_score_display display;
	game_engine_build_standings(&display, g_current_game->finish_countdown_started != false, true);
	long total_rows = display.team_count + display.player_count + 2;
	long height = (display.team_count ? 0x15 : 0) +
		(display.team_count + display.player_count) * 0x14 + 0x2c;
	if (g_current_game->finish_countdown_started)
	{
		panel->score_value = true;
		score_panel_set_score_columns(panel);
	}
	else
	{
		panel->score_value = g_current_game->score_to_win != 1;
		score_panel_set_score_columns(panel);
	}
	short width = (short)(g_render_view_storage.camera.outer.right - g_render_view_storage.camera.outer.left);
	long screen_height = (short)(g_render_view_storage.camera.outer.bottom - g_render_view_storage.camera.outer.top);
	s_short_point2d origin;
	origin.x = (short)(width / 2 - g_render_view_storage.camera.left + g_render_view_storage.camera.outer.left - 0x86);
	if (height < screen_height)
		(real &)g_game_engine_local_state.scoreboard_state[4 + local_player->local_user_index * 4] = 0.0f;
	else
		(real &)g_game_engine_local_state.scoreboard_state[4 + local_player->local_user_index * 4] =
			PIN((real &)g_game_engine_local_state.scoreboard_state[4 + local_player->local_user_index * 4], 0.0f, (real)(height - screen_height));
	origin.y = (short)(g_render_view_storage.camera.outer.top -
		(long)(real &)g_game_engine_local_state.scoreboard_state[4 + local_player->local_user_index * 4] - g_render_view_storage.camera.top);
	s_short_point2d row_position = origin;
	long row_number = 0;
	word title[0x50];
	{
		color4f title_bg = { 0.0f, 0.0f, 0.0f, 0.0f };
		color4f title_fg;
		real title_frac = (real)row_number / (real)total_rows;
		title_fg.alpha = PIN((alpha - title_frac * 0.5f) * 2.0f, 0.0f, 1.0f);
		title_fg.red = 1.0f;
		title_fg.green = 1.0f;
		title_fg.blue = 1.0f;
		game_engine_get_status_text(player_index, title, 0x50, 0);
		short_rectangle2d title_bounds;
		title_bounds.left = origin.x;
		title_bounds.right = origin.x + 0x10c;
		title_bounds.top = origin.y;
		title_bounds.bottom = origin.y + 0x14;
		panel->title.initialize(&title_bounds, &title_bg, &title_fg, title, 0x50, false);
	}
	++row_number;
	row_position.y = origin.y + 0x18;
	word text[0x100];
	{
		real header_frac = (real)row_number / (real)total_rows;
		real header_alpha = PIN((alpha - header_frac * 0.5f) * 2.0f, 0.0f, 1.0f);
		++row_number;
		color4f header_bg;
		header_bg.alpha = header_alpha;
		header_bg.red = 0.125f;
		header_bg.green = 0.125f;
		header_bg.blue = 0.125f;
		color4f header_fg;
		header_fg.alpha = header_alpha;
		header_fg.red = 1.0f;
		header_fg.green = 1.0f;
		header_fg.blue = 1.0f;
		long name_width = 0xec - (panel->rounds_won || panel->player_rounds_won ? 0x32 : 0) - (panel->score_value ? 0x36 : 0);
		long score_width = panel->score_value ? 0x36 : 0;
		long rounds_won_width = panel->rounds_won || panel->player_rounds_won ? 0x32 : 0;
		text[0] = 0;
		short_rectangle2d bounds;
		bounds.left = row_position.x;
		bounds.top = row_position.y;
		bounds.right = bounds.left + 0x19;
		bounds.bottom = bounds.top + 0x14;
		panel->place.initialize(&bounds, &header_bg, &header_fg, (word const *)L"", 0x14, false);
		bounds.left = row_position.x + 0x19;
		bounds.top = row_position.y;
		bounds.right = bounds.left + (short)name_width;
		bounds.bottom = bounds.top + 0x14;
		game_engine_get_localized_text(0x7000105, text);
		panel->name.initialize(&bounds, &header_bg, &header_fg, text, 0x14, false);
		if (rounds_won_width)
		{
			bounds.left = row_position.x + (short)name_width + 0x19;
			bounds.top = row_position.y;
			bounds.right = bounds.left + (short)rounds_won_width;
			bounds.bottom = bounds.top + 0x14;
			game_engine_get_localized_text(0x70000fd, text);
			panel->rounds_won_label.initialize(&bounds, &header_bg, &header_fg, text, 0x14, true);
		}
		else
			panel->rounds_won_label.valid = false;
		if (score_width)
		{
			bounds.left = row_position.x + (short)rounds_won_width + (short)name_width + 0x19;
			bounds.top = row_position.y;
			bounds.right = bounds.left + (short)score_width;
			bounds.bottom = bounds.top + 0x14;
			game_engine_get_localized_text(0x8000102, text);
			panel->score_value_label.initialize(&bounds, &header_bg, &header_fg, text, 0x14, true);
		}
		else
			panel->score_value_label.valid = false;
	}
	panel->unused_header_cell.valid = false;
	for (long team_row = 0; team_row < display.team_count; ++team_row)
	{
		long team = display.teams[team_row];
		real row_frac = (real)row_number / (real)total_rows;
		real row_alpha = PIN((alpha - row_frac * 0.5f) * 2.0f, 0.0f, 1.0f);
		s_event_name_buffer name;
		name.text[0] = 0;
		++row_number;
		name.game_engine_event_team_name(team);
		row_position.y += 0x14;
		color3f color;
		color = team_get_color((short)team);
		short score_value;
		if (g_current_game->finish_countdown_started)
			score_value = *(short *)(scores + team * 0x12 + 0x1c6);
		else
			score_value = *(short *)(scores + team * 0x12 + 0x1c4);
		bool active = false;
		if (game_engine_is_team_game() && team >= 0 && team < 8)
			active = (g_multiplayer_match_state->playing_teams & (1 << team)) != 0;
		game_engine_score_row_build(&row_position.x, (s_score_row_columns const *)panel, &color, row_alpha, name.text,
			display.team_ranks[team_row] / 2 + 1, *(short *)(scores + team * 0x12 + 0x1d2), score_value,
			!active, &panel->teams[team_row]);
	}
	panel->team_count = display.team_count;
	if (panel->team_count) row_position.y += 0x15;
	for (long player_row = 0; player_row < display.player_count; ++player_row)
	{
		long row_player = display.players[player_row];
		byte *player = g_player_records->data + (row_player & 0xffff) * 0x21c;
		real row_frac = (real)row_number / (real)total_rows;
		real row_alpha = PIN((alpha - row_frac * 0.5f) * 2.0f, 0.0f, 1.0f);
		++row_number;
		long place = display.player_ranks[player_row] / 2 + 1;
		bool dim = false;
		char const &team = *(char *)(player + 0xc0);
		if (game_engine_is_team_game() && team != NONE)
		{
			for (long team_row = 0; team_row < display.team_count; ++team_row)
				if (team == display.teams[team_row])
				{
					place = display.team_ranks[team_row] / 2 + 1;
					break;
				}
		}
		color3f colors[4];
		player_get_appearance_colors(game_engine_is_team_game() ? team : NONE, team == NONE, (s_player_appearance *)(player + 0x84), colors);
		color3f color = colors[0];
		word flags = *(word *)(player + 2);
		/* Dim players who left, lack bit 0, are out of lives or have no team. */
		if ((flags & 2) || !(flags & 1) || player_is_out_of_lives(row_player) || team == NONE)
			dim = true;
		row_position.y += 0x14;
		s_player_row_columns *columns = (s_player_row_columns *)panel;
		game_engine_player_row_build(&row_position.x, row_alpha, row_player, (word *)(player + 0x44), place,
			*(short *)(scores + (row_player & 0xffff) * 0x1c + 0x12),
			g_current_game->finish_countdown_started ? *(short *)(scores + (row_player & 0xffff) * 0x1c + 6) : *(short *)(scores + (row_player & 0xffff) * 0x1c + 4),
			(bool)((flags >> 1) & 1),
			team != NONE && *(long *)(player + 0x2c) == NONE && !(flags & 2),
			team == NONE,
			&color, dim, &panel->players[player_row].row, columns);
		panel->players[player_row].selected = row_player == player_index;
	}
	panel->player_count = display.player_count;
}

#include "font_loading.h"
class c_text_string
{
public:
    void text_draw_string_keep_states(short_rectangle2d const *, real) const;
};
struct s_engine_border_state;
void score_panel_draw_row_border(s_engine_border_state const *state);

/* Draw the background and the text of a cell, a text widget of any size. valid is the offset of the byte that
   tells whether the cell is used. */
PRIVATE __forceinline void scoreboard_draw_cell_background(byte const *widget, long valid)
{
    if (widget[valid])
        solid_rectangle_draw((short_rectangle2d const *)widget, (color4f const *)(widget + 0x14));
}

PRIVATE __forceinline void scoreboard_draw_cell_text(byte const *widget, long valid)
{
    if (widget[valid])
    {
        g_text_draw_state.style = NONE;
        g_text_draw_state.flags = 0;
        g_text_draw_state.justification = widget[8] ? 2 : 0;
        text_set_color((color4f const *)(widget + 0x24));
        text_draw_string((short_rectangle2d const *)(widget + 0xa), (word const *)(widget + 0x38), NULL, NULL, 0, 1.0f, 0, NULL);
    }
}

// Draws icons first, then header and team backgrounds. Each player row gets its backgrounds and
// connection bars, with a border around the local player's row. Text comes last in font 6 with a
// black shadow if the shadow color is available.
// @retail 0x161420
void game_engine_scoreboard_draw(long player_index, real alpha)
{
    s_game_engine_scoreboard panel;
    game_engine_scoreboard_build(player_index, &panel, alpha);
    for (long i = 0; i < panel.player_count; ++i)
        score_row_draw_icon(&panel.players[i].row.icon);
    solid_rectangle_begin();
    byte const *data = (byte const *)&panel;
    scoreboard_draw_cell_background(data + 0xe0, 0x60);
scoreboard_draw_cell_background(data + 0x144, 0x60);
scoreboard_draw_cell_background(data + 0x1a8, 0x60);
scoreboard_draw_cell_background(data + 0x20c, 0x60);
scoreboard_draw_cell_background(data + 0x270, 0x60);
    for (long team = 0; team < panel.team_count; ++team)
    {
        scoreboard_draw_cell_background((byte const *)&panel.teams[team].place, 0x44);
        scoreboard_draw_cell_background((byte const *)&panel.teams[team].name, 0x60);
        scoreboard_draw_cell_background((byte const *)&panel.teams[team].rounds_won, 0x44);
        scoreboard_draw_cell_background((byte const *)&panel.teams[team].score_value, 0x44);
    }
    for (long player = 0; player < panel.player_count; ++player)
    {
        byte const *row = (byte const *)&panel.players[player];
        if (*(short *)(row + 0x80) == 2) scoreboard_draw_cell_background(row + 0x48, 0x44);
        scoreboard_draw_cell_background(row, 0x44);
        scoreboard_draw_cell_background(row + 0x90, 0x60);
        scoreboard_draw_cell_background(row + 0xf4, 0x44);
        scoreboard_draw_cell_background(row + 0x13c, 0x44);
        scoreboard_draw_cell_background(row + 0x184, 0x3c);
        connection_widget_draw((s_text_widget_c const *)(row + 0x184));
        if (row[0x1c4]) score_panel_draw_row_border((s_engine_border_state const *)row);
    }
    s_default_color_view const *backdrop_tint = g_color_argb_black;
    color4f const *label_tint = g_color_argb_white;
    font_get(g_font_index_table[6]);
    g_text_draw_state.font = 6;
    text_set_color(label_tint);
    if (backdrop_tint)
    {
        g_text_draw_state.shadow = true;
        g_text_draw_state.drop_shadow_tint = *(color4f const *)backdrop_tint;
    }
    else g_text_draw_state.shadow = false;
    g_text_draw_state.style = NONE;
    g_text_draw_state.justification = 0;
    g_text_draw_state.flags = 0;
    scoreboard_draw_cell_text(data + 4, 0xd8);
    scoreboard_draw_cell_text(data + 0xe0, 0x60);
scoreboard_draw_cell_text(data + 0x144, 0x60);
scoreboard_draw_cell_text(data + 0x1a8, 0x60);
scoreboard_draw_cell_text(data + 0x20c, 0x60);
    for (long team = 0; team < panel.team_count; ++team)
    {
        scoreboard_draw_cell_text((byte const *)&panel.teams[team].place, 0x44);
        scoreboard_draw_cell_text((byte const *)&panel.teams[team].name, 0x60);
        scoreboard_draw_cell_text((byte const *)&panel.teams[team].rounds_won, 0x44);
        scoreboard_draw_cell_text((byte const *)&panel.teams[team].score_value, 0x44);
    }
    for (long player = 0; player < panel.player_count; ++player)
    {
        scoreboard_draw_cell_text((byte const *)&panel.players[player].row.place, 0x44);
        scoreboard_draw_cell_text((byte const *)&panel.players[player].row.name, 0x60);
        scoreboard_draw_cell_text((byte const *)&panel.players[player].row.rounds_won, 0x44);
        scoreboard_draw_cell_text((byte const *)&panel.players[player].row.score_value, 0x44);
        scoreboard_draw_cell_text((byte const *)&panel.players[player].row.connection, 0x3c);
    }
}

