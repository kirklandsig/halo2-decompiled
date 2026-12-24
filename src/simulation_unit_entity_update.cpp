// @flags /O2 /arch:SSE /Gr
/* How a biped is kept the same on all machines of a network game: the methods of c_unit_type that make,
   write, read, compare and apply its creation data and its state. The rest of the class is in
   simulation_unit_events.cpp. */

#include "base_definitions.h"
#include "globals.h"
#include "object_types_21_1.h"
#include "bitstream.h"
#include "flags_writer.h"
#include <math.h>
#include <string.h>

struct s_player_appearance;
void player_appearance_encode(s_bitstream *stream, s_player_appearance const *appearance);
bool player_appearance_decode(s_bitstream *stream, s_player_appearance *appearance);
struct s_effect_owner;
void object_placement_set_defaults(void *data, long tag_index, long object_index, s_effect_owner const *owner);
bool game_engine_get_player_colors(s_player_appearance const *appearance, short team_index, color3f *colors);
void __stdcall unit_strip_weapons(long unit_index);

/* The replicated state of a unit (0xf8 bytes). What comes before controlling_player_index is the state that
   all objects share. Each group of fields has a bit in the update flags:
   0 to 9    the shared state
   10        the player or the actor that controls the unit; at most one of them is set, -1 means none
   11        the vehicle, as an entity identifier, and the seat the unit has in it
   12        the direction the unit wants to aim in
   13        the weapons the unit wants to hold: the number of the choice and a slot for each hand
   14 to 17  what is in each of the four weapon slots: the definition and the objective number (0 to 8 or -1)
   18 to 21  the rounds and the heat of the weapon in each slot
   22        the grenades: a count for each of the two types
   23        the camouflage; the third byte of grenade_counts tells whether it is on */
struct s_unit_entity_update
{
    byte field_0[0xc];
    vector3f forward;
    byte field_18[0x90-0x18];
    short controlling_player_index;
    short actor_slot_index;
    long vehicle_entity_index;
    short seat_index;
    byte field_9a[2];
    vector3f desired_aim_direction;
    short weapon_set_identifier;
    char desired_primary_slot;
    char desired_secondary_slot;
    struct s_unit_entity_update_weapon
    {
        long definition_index;
        short objective_index;
        short loaded_round_count;
        short reserve_round_count;
        byte field_a[2];
        real heat;
    } weapons[4];
    byte grenade_counts[4];
    real camouflage_strength;
    real camouflage_fade_rate;
};

// After the shared object comparison, checks quantized aim and allows differences below one step
// for weapon heat (1/126 in 7 bits) and camouflage strength and fade rate (1/62 in 6 bits).
// Clears these fields in both states even on a mismatch. Other unit fields stay intact.
// @retail 0x9eac0
bool c_unit_type::v16(long first_state, long second_state, long unused)
{
    s_unit_entity_update *first_update = (s_unit_entity_update *)first_state;
    s_unit_entity_update *second_update = (s_unit_entity_update *)second_state;
    bool result = simulation_object_states_match(first_state, second_state, this) && first_update->desired_aim_direction.quantized_equal(&second_update->desired_aim_direction);
    second_update->desired_aim_direction = *g_real_math_zero_vector3d;
    first_update->desired_aim_direction = *g_real_math_zero_vector3d;
    long slot_index = 0;
    do
    {
        result = result && fabs(second_update->weapons[slot_index].heat - first_update->weapons[slot_index].heat) < 0.007936508394777775f;
        second_update->weapons[slot_index].heat = 0.0f;
        first_update->weapons[slot_index].heat = 0.0f;
        ++slot_index;
    } while (slot_index < 4);
    result = result && fabs(second_update->camouflage_strength - first_update->camouflage_strength) < 0.016129031777381897f;
    second_update->camouflage_strength = 0.0f;
    first_update->camouflage_strength = 0.0f;
    result = result && fabs(second_update->camouflage_fade_rate - first_update->camouflage_fade_rate) < 0.016129031777381897f;
    second_update->camouflage_fade_rate = 0.0f;
    first_update->camouflage_fade_rate = 0.0f;
    return result;
}

// Reads the creation data: the part that all objects share, the colors and emblem, and the team, or -1.
// Returns false if the stream ended early or a part is not valid.
// @retail 0x9de20
bool c_unit_type::v13(long data_size, s_entity_info *info, s_bitstream *stream)
{
    bool is_object_valid = simulation_object_read_creation(info, stream, this);
    bool is_appearance_valid = player_appearance_decode(stream, (s_player_appearance *)((byte *)info + 0x10));
    short *team_index = (short *)((byte *)info + 0x20);
    if (bitstream_read_flag(stream))
        *team_index = (short)bitstream_read_number(stream, 4);
    else
        *team_index = -1;
    if (stream->bit_position > stream->size_in_bytes * 8 || !is_object_valid || !is_appearance_valid)
        return false;
    return true;
}

// Writes the creation data that v13 reads. The team follows a bit that tells whether there is one.
// @retail 0x9dd70
void c_unit_type::v12(long data_size, s_entity_info *info, long observers, s_bitstream *stream)
{
    simulation_object_write_creation(info, stream, this);
    player_appearance_encode(stream, (s_player_appearance const *)((byte *)info + 0x10));
    if ((stream->size_in_bytes << 3) - stream->bit_position >= 1 && *(short *)((byte *)info + 0x20) != -1)
        stream->data[stream->bit_position / 8] |= (byte)(1 << (stream->bit_position % 8));
    stream->bit_position++;
    short team_index = *(short *)((byte *)info + 0x20);
    if (team_index != -1)
        stream_write_checked(stream, team_index, 4);
}

// Makes the first state of a unit: no player, actor, vehicle or weapons, aiming the way it faces, with the
// grenades that its definition gives it.
// @retail 0x9d360
bool c_unit_type::v19(long data_size, long info, long state_size, s_entity_data *state)
{
    bool result = false;
    s_unit_entity_update *update = (s_unit_entity_update *)state;
    memset(update, 0, sizeof(*update));
    if (simulation_object_build_initial_state((s_entity_info const *)info, (s_z_initial_state *)state, this))
    {
        update->controlling_player_index = -1;
        update->desired_aim_direction = update->forward;
        update->actor_slot_index = -1;
        update->vehicle_entity_index = -1;
        update->seat_index = -1;
        update->weapon_set_identifier = -1;
        update->desired_primary_slot = -1;
        update->desired_secondary_slot = -1;
        long slot_index = 0;
        do
        {
            update->weapons[slot_index].definition_index = -1;
            update->weapons[slot_index].objective_index = -1;
            ++slot_index;
        } while (slot_index < 4);
        long unit_definition_index = ((long *)info)[1];
        if (unit_definition_index != NONE)
        {
            byte *definition = g_tag_instances[unit_definition_index & 0xffff].bytes;
            short grenade_type = *(short *)(definition + 0x1b4);
            if (grenade_type >= 0 && grenade_type < 2 && *(short *)(definition + 0x1b6) >= 0)
                update->grenade_counts[grenade_type] = definition[0x1b6];
        }
        result = true;
    }
    return result;
}

// Creates the remote unit from its scenario placement if it has one. Otherwise the new placement
// uses the player's colors when available. Strips the weapons so updates can supply them.
// Returns the unit index or NONE.
// @retail 0x9d890
long c_unit_type::v29(long data_size, s_entity_info *info, long *flags, long state_size, long state)
{
    byte placement[0xc4];
    color3f colors[4];
    long unit_index;
    object_placement_set_defaults(placement, info->definition_index, NONE, 0);
    simulation_object_fill_placement(placement, info, flags, state, this);
    if (game_engine_get_player_colors((s_player_appearance const *)((byte *)info + 0x10), *(short *)((byte *)info + 0x20), colors))
    {
        *(dword *)(placement + 0x74) |= 0xf;
        memcpy(placement + 0x78, colors, sizeof(colors));
    }
    if (info->placement_index != NONE)
        unit_index = simulation_object_create_from_scenario(info);
    else
        unit_index = object_new_from_placement(placement);
    if (unit_index != NONE)
    {
        byte *unit = (byte *)((s_object_header *)g_object_headers->data)[unit_index & 0xffff].object;
        unit[0xaf] = info->map_item_index;
        unit_strip_weapons(unit_index);
    }
    return unit_index;
}

/* The scenario stores object definition tag indices in object_names. */
struct s_scenario_definition_names_view
{
    byte field_0[0x3d8];
    long object_name_count;
    long *object_names;
};

// Reads a weapon definition, which is sent as its place in the scenario's list plus one, in 9 bits. Returns
// NONE for 0 or a place outside the list.
static __forceinline long unit_update_read_weapon_definition(s_bitstream *stream)
{
    long result = NONE;
    long list_index = bitstream_read_number(stream, 9) - 1;
    if (list_index != NONE)
    {
        s_scenario_definition_names_view *scenario = (s_scenario_definition_names_view *)g_scenario;
        result = NONE;
        if (scenario && scenario->object_name_count > 0)
            if ((list_index < 0 ? 0 : (list_index > scenario->object_name_count - 1 ? scenario->object_name_count - 1 : list_index)) == list_index)
                result = scenario->object_names[list_index];
    }
    return result;
}

// Returns the real that a quantized value stands for, as event_dequantize_real does.
static __forceinline real unit_update_dequantize_real(long value, long maximum, real minimum_value, real maximum_value)
{
    if (value == 0)
        return minimum_value;
    if (value >= maximum)
        return maximum_value;
    return (minimum_value * (maximum - value) + maximum_value * value) / maximum;
}

inline bool vector3f_is_unit_length(vector3f const *vector);
real __fastcall direction_unpack_unit_vector(dword index, vector3f *direction);

// Reads the groups present and sets their flag bits. Rejects an invalid shared update, simultaneous
// player and actor control, an invalid seat or aim, or both hands selecting the same slot other than -1.
// Also rejects invalid objective indices, negative grenade counts and reads past the end.
// @retail 0x9e520
bool c_unit_type::v15(long is_creation, long read_flags, long state_size, long state, s_bitstream *stream)
{
    bool is_valid = simulation_object_read_update(read_flags, state, stream, this) != 0;
    dword *flags = (dword *)read_flags;
    s_unit_entity_update *update = (s_unit_entity_update *)state;
    if (bitstream_read_flag(stream))
    {
        if (bitstream_read_flag(stream))
        {
            update->controlling_player_index = (short)bitstream_read_number(stream, 4);
            is_valid = is_valid && update->controlling_player_index >= 0 && update->controlling_player_index <= 16;
        }
        else
            update->controlling_player_index = -1;
        if (bitstream_read_flag(stream))
        {
            update->actor_slot_index = (short)bitstream_read_number(stream, 4);
            is_valid = is_valid && update->actor_slot_index >= 0 && update->actor_slot_index <= 16;
        }
        else
            update->actor_slot_index = -1;
        is_valid = is_valid && (update->controlling_player_index == -1 || update->actor_slot_index == -1);
        *flags |= 0x400;
    }
    if (bitstream_read_flag(stream))
    {
        if (bitstream_read_flag(stream))
        {
            long entity_index = bitstream_read_number(stream, 10);
            update->vehicle_entity_index = ((byte)bitstream_read_number(stream, 4) << 28) | entity_index;
            update->seat_index = (short)bitstream_read_number(stream, 5);
        }
        else
        {
            update->vehicle_entity_index = NONE;
            update->seat_index = -1;
        }
        *flags |= 0x800;
        if (update->vehicle_entity_index == NONE)
            is_valid = is_valid && update->seat_index == -1;
        else
            is_valid = is_valid && update->seat_index >= 0 && update->seat_index < 32;
    }
    if (bitstream_read_flag(stream))
    {
        long packed_direction = bitstream_read_number(stream, 17);
        direction_unpack_unit_vector(packed_direction, &update->desired_aim_direction);
        *flags |= 0x1000;
        is_valid = is_valid && vector3f_is_unit_length(&update->desired_aim_direction);
    }
    if (bitstream_read_flag(stream))
    {
        update->weapon_set_identifier = (short)(bitstream_read_number(stream, 5) - 1);
        update->desired_primary_slot = (byte)(bitstream_read_number(stream, 3) - 1);
        update->desired_secondary_slot = (byte)(bitstream_read_number(stream, 3) - 1);
        *flags |= 0x2000;
        if (update->desired_primary_slot != -1 && update->desired_primary_slot == update->desired_secondary_slot)
            is_valid = false;
    }
    long slot_index = 0;
    do
    {
        if (stream_read_bit(stream))
        {
            update->weapons[slot_index].definition_index = unit_update_read_weapon_definition(stream);
            update->weapons[slot_index].objective_index = (short)(bitstream_read_number(stream, 4) - 1);
            *flags |= 1 << (slot_index + 14);
            is_valid = is_valid && (update->weapons[slot_index].objective_index == -1 ||
                (update->weapons[slot_index].objective_index >= 0 && update->weapons[slot_index].objective_index < 9));
        }
        if (stream_read_bit(stream))
        {
            update->weapons[slot_index].loaded_round_count = (short)bitstream_read_number(stream, 8);
            update->weapons[slot_index].reserve_round_count = (short)bitstream_read_number(stream, 11);
            update->weapons[slot_index].heat = unit_update_dequantize_real(bitstream_read_number(stream, 7), 126, 0.0f, 1.0f);
            *flags |= 1 << (slot_index + 18);
        }
        ++slot_index;
    } while (slot_index < 4);
    if (stream_read_bit(stream))
    {
        bitstream_read_buffer(stream, update->grenade_counts, 16);
        *flags |= 0x400000;
        long grenade_type = 0;
        do
        {
            is_valid = is_valid && (char)update->grenade_counts[grenade_type] >= 0;
            ++grenade_type;
        } while (grenade_type < 2);
    }
    // The next two bits are read in place to match the original's code.
    long capacity = stream->size_in_bytes;
    capacity <<= 3;
    long position = stream->bit_position;
    bool present = false;
    if (position <= capacity)
        present = (stream->data[position / 8] & (1 << (position % 8))) != 0;
    stream->bit_position = position + 1;
    if (present)
    {
        long next_position = stream->bit_position;
        bool bit = false;
        if (next_position <= capacity)
            bit = (stream->data[next_position / 8] & (1 << (next_position % 8))) != 0;
        stream->bit_position = next_position + 1;
        update->grenade_counts[2] = bit;
        update->camouflage_strength = unit_update_dequantize_real(bitstream_read_number(stream, 6), 62, 0.0f, 1.0f);
        update->camouflage_fade_rate = unit_update_dequantize_real(bitstream_read_number(stream, 6), 62, 0.0f, 1.0f);
        *flags |= 0x800000;
    }
    if (is_valid && stream->bit_position <= stream->size_in_bytes * 8)
        return true;
    return false;
}

// Writes a value times a scale, rounded to a whole number.
static __forceinline void stream_write_scaled_real(s_bitstream *stream, real value, real scale, long bits)
{
    real scaled_value = value * scale;
    long rounded_value;
    __asm
    {
        fld scaled_value
        fistp rounded_value
    }
    bitstream_write_number(stream, rounded_value, bits);
}

class c_replication_entity_channel;
__declspec(noinline) bool replication_entity_is_known_to_peer(c_replication_entity_channel *channel, long handle);
void scenario_object_name_encode(long object_name, s_bitstream *stream);
void bitstream_write_number_checked(s_bitstream *stream, dword value, long bits);
void bitstream_write_flag(s_bitstream *stream, bool value);
void bitstream_write_direction(s_bitstream *stream, vector3f const *direction);

// Separate copies of stream_write_checked and stream_write_bit match the original's code.
static __forceinline void unit_update_write_checked(s_bitstream *stream, dword value, long bits)
{
    if (bits < 32 && value >= (dword)(1 << bits))
    {
        char message[256];
        message[0] = 0;
        csprintf_256(message, "%u exceeds max value of %u", value, 1 << bits);
    }
    bitstream_write_number(stream, value, bits);
}

static __forceinline void stream_append_bit(s_bitstream *stream, bool value)
{
    if ((stream->size_in_bytes << 3) - stream->bit_position >= 1 && value)
        stream->data[stream->bit_position / 8] |= (byte)(1 << (stream->bit_position % 8));
    stream->bit_position++;
}

// The limit on inlining matches the original's code.
#pragma inline_depth(1)

// Writes the requested parts of an update, as far as they fit, and adds the bits of those written to the
// written flags. The part of all objects goes first and leaves room for the 14 presence bits of the unit's
// own parts. The vehicle is left out while the receiving machine does not know its entity.
// @retail 0x9dfc0
bool c_unit_type::v14(long is_creation, long requested_flags, long written_flags, long state_size, long state, long observers, long output_stream, long reserved_bits)
{
    bool result = false;
    long object_reserved_bits = reserved_bits + 14;
    if (simulation_object_write_update(is_creation, requested_flags & 0x3ff, written_flags, state, output_stream, v33(), object_reserved_bits))
    {
        s_flags_writer writer;
        s_bitstream *stream = (s_bitstream *)output_stream;
        s_unit_entity_update const *update = (s_unit_entity_update const *)state;
        flags_writer_initialize(&writer, stream, 10, 14, requested_flags & 0xfffc00, reserved_bits);
        long slot_index;
        if (writer.space)
        {
            if (flags_writer_begin(&writer, 10, "control-exists"))
            {
                bitstream_write_flag(stream, update->controlling_player_index != -1);
                if (update->controlling_player_index != -1)
                    unit_update_write_checked(stream, update->controlling_player_index, 4);
                bitstream_write_flag(stream, update->actor_slot_index != -1);
                if (update->actor_slot_index != -1)
                    unit_update_write_checked(stream, update->actor_slot_index, 4);
            }
            flags_writer_end(&writer);
            if (flags_writer_begin(&writer, 11, "parent-vehicle-exists"))
            {
                long vehicle_identifier = update->vehicle_entity_index;
                bool eligible = true;
                // The entity channel belongs to the view of the machine that gets the update.
                if (vehicle_identifier != NONE && observers)
                    eligible = replication_entity_is_known_to_peer((c_replication_entity_channel *)(*(byte **)(*(byte **)(*(byte **)observers + 4) + 8) + 0x30), vehicle_identifier);
                if (eligible)
                {
                    bitstream_write_flag(stream, vehicle_identifier != NONE);
                    if (update->vehicle_entity_index != NONE)
                    {
                        simulation_write_entity_identifier(update->vehicle_entity_index, stream);
                        bitstream_write_number_checked(stream, update->seat_index, 5);
                    }
                }
                else
                    writer.discarded = (1 << writer.index) | writer.discarded;
            }
            flags_writer_end(&writer);
            if (flags_writer_begin(&writer, 12, "desired-aiming-vector-exists"))
                bitstream_write_direction(stream, &update->desired_aim_direction);
            flags_writer_end(&writer);
            if (flags_writer_begin(&writer, 13, "desired-weapon-set-exists"))
            {
                unit_update_write_checked(stream, update->weapon_set_identifier + 1, 5);
                unit_update_write_checked(stream, update->desired_primary_slot + 1, 3);
                unit_update_write_checked(stream, update->desired_secondary_slot + 1, 3);
            }
            flags_writer_end(&writer);
            slot_index = 0;
            do
            {
                short const *round_counts = &update->weapons[slot_index].loaded_round_count;
                if (flags_writer_begin(&writer, slot_index + 14, "weapon-type-exists"))
                {
                    scenario_object_name_encode(update->weapons[slot_index].definition_index, stream);
                    unit_update_write_checked(stream, update->weapons[slot_index].objective_index + 1, 4);
                }
                flags_writer_end(&writer);
                if (flags_writer_begin(&writer, slot_index + 18, "weapon-state-exists"))
                {
                    unit_update_write_checked(stream, round_counts[0], 8);
                    unit_update_write_checked(stream, round_counts[1], 11);
                    stream_write_scaled_real(stream, update->weapons[slot_index].heat, 126.0f, 7);
                }
                flags_writer_end(&writer);
                ++slot_index;
            } while (slot_index < 4);
            if (flags_writer_begin(&writer, 22, "grenade-counts-exists"))
                bitstream_write_buffer(stream, update->grenade_counts, 16);
            flags_writer_end(&writer);
            if (flags_writer_begin(&writer, 23, "active-camo-exists"))
            {
                stream_append_bit(stream, update->grenade_counts[2] != 0);
                stream_write_scaled_real(stream, update->camouflage_strength, 62.0f, 6);
                stream_write_scaled_real(stream, update->camouflage_fade_rate, 62.0f, 6);
            }
            flags_writer_end(&writer);
            *(dword *)written_flags |= writer.written;
            result = true;
        }
    }
    return result;
}
#pragma inline_depth(255)

__declspec(noinline) void *cache_tag_get_in_group(long group, long tag_index);
void unit_follow_network_controller(long unit_index);
void unit_follow_network_seat(long unit_index);
void unit_set_aim_and_look(long unit_index, vector3f *direction);
void __stdcall unit_replace_slot_weapon(long unit_index, long slot_index, long definition_index, short objective_index, dword const *weapon_selection);
void unit_update_weapon_ammunition(long unit_index, long loaded_round_count, long reserve_round_count, real heat, long slot_index);
void unit_end_active_camouflage(long unit_index, real rate);
void simulation_entity_mark_changed(long entity_index, dword mask);

static __forceinline byte *unit_update_get_object(long object_index)
{
    return (byte *)((s_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

// Applies the parts of a received state that the flags name to the unit. The player, actor, vehicle and seat
// are only stored as the last ones received; the functions called next make a client follow them.
// @retail 0x9d950
void c_unit_type::v31(long object_index, long flags, long state_size, long state)
{
    dword update_flags = flags;
    s_unit_entity_update *update = (s_unit_entity_update *)state;
    if (update_flags & 0x3ff)
        simulation_object_state_take_over(this, update_flags & 0x3ff, object_index, state);
    if (update_flags & 0x400)
    {
        long player_index = NONE;
        if (datum_get_absolute_inlined(g_player_records, update->controlling_player_index))
            player_index = data_datum_index(g_player_records, update->controlling_player_index);
        long actor_index = update->actor_slot_index;
        byte *controlled_unit = unit_update_get_object(object_index);
        *(long *)(controlled_unit + 0x2a8) = player_index;
        *(long *)(controlled_unit + 0x2ac) = actor_index;
        unit_follow_network_controller(object_index);
    }
    if (update_flags & 0x800)
    {
        long vehicle_index = simulation_entity_get_object(update->vehicle_entity_index);
        short vehicle_seat_index = update->seat_index;
        if (vehicle_index != NONE)
        {
            byte *vehicle = unit_update_get_object(vehicle_index);
            // The seat must exist in the definition of a unit; otherwise the unit is taken to be on foot.
            if (!((1 << vehicle[0xaa]) & 3) || vehicle_seat_index < 0 ||
                vehicle_seat_index >= *(long *)(g_tag_instances[*(long *)vehicle & 0xffff].bytes + 0x1c8))
            {
                vehicle_index = NONE;
                vehicle_seat_index = -1;
            }
        }
        else if (vehicle_seat_index != -1)
            vehicle_seat_index = -1;
        byte *seated_unit = unit_update_get_object(object_index);
        *(long *)(seated_unit + 0x2a0) = vehicle_index;
        *(short *)(seated_unit + 0x2a4) = vehicle_seat_index;
        unit_follow_network_seat(object_index);
    }
    if (update_flags & 0x1000)
        unit_set_aim_and_look(object_index, &update->desired_aim_direction);
    if (update_flags & 0x2000)
    {
        byte *armed_unit = unit_update_get_object(object_index);
        long weapon_selection = *(long *)&update->weapon_set_identifier;
        *(long *)(armed_unit + 0x214) = weapon_selection;
        *(short *)(armed_unit + 0x210) = *(short *)(armed_unit + 0x214);
    }
    long slot_index = 0;
    dword definition_flag;
    do
    {
        s_unit_entity_update::s_unit_entity_update_weapon const *weapon = &update->weapons[slot_index];
        definition_flag = update_flags & (1 << (slot_index + 14));
        if (definition_flag)
        {
            long weapon_definition_index = weapon->definition_index;
            // 0x77656170 is the group code of weapon definitions.
            if (weapon_definition_index == NONE || cache_tag_get_in_group(0x77656170, weapon_definition_index))
                unit_replace_slot_weapon(object_index, slot_index, weapon->definition_index, weapon->objective_index, (dword const *)&update->weapon_set_identifier);
        }
        // A weapon type update also reapplies ammunition and heat even without a weapon state update.
        if ((update_flags & (1 << (slot_index + 14))) || (update_flags & (1 << (slot_index + 18))))
            unit_update_weapon_ammunition(object_index, weapon->loaded_round_count, weapon->reserve_round_count, weapon->heat, slot_index);
        ++slot_index;
    } while ((dword)slot_index < 4);
    if (update_flags & 0x400000)
    {
        byte *grenade_carrier = unit_update_get_object(object_index);
        long grenade_type = 0;
        do
        {
            grenade_carrier[grenade_type + 0x23e] = update->grenade_counts[grenade_type];
            ++grenade_type;
        } while (grenade_type < 2);
    }
    if (update_flags & 0x800000)
    {
        byte *unit = unit_update_get_object(object_index);
        *(real *)(unit + 0x2b0) = update->camouflage_strength;
        if (update->grenade_counts[2])
        {
            byte *camouflaged_unit = unit_update_get_object(object_index);
            *(dword *)(camouflaged_unit + 0x134) |= 8;
            *(real *)(camouflaged_unit + 0x2b8) = 0.25f;
            byte *replicated_unit = unit_update_get_object(object_index);
            if (*(long *)(replicated_unit + 0xd4) != NONE)
                simulation_entity_mark_changed(*(long *)(replicated_unit + 0xd4), 0x800000);
        }
        else
            unit_end_active_camouflage(object_index, 1.0f);
        // The received rate replaces the one that was set just above.
        *(real *)(unit + 0x2b8) = update->camouflage_fade_rate;
    }
}
