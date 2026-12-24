// @flags /O2 /arch:SSE /Gr
/* BIPED_INTERACTIONS.CPP: the push a biped gives the vehicle it enters, leaves
   or boards (the unit actions call it), and whether a player's unit and a
   friendly AI unit can swap weapons (an outside function, player_interaction_consider_biped, calls
   it) */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include "physics_globals.h"
#include "unit_weapon_views.h"
#include "real_math_types.h"

/* an object header of g_object_headers (12 bytes) */
struct s_biped_interaction_header
{
	short salt;
	byte flags;
	byte type;
	byte unknown04[4];
	byte *object;
};

/* the object fields read here */
struct s_biped_interaction_object
{
	long definition_index;
	byte unknown004[0x14 - 0x4];
	long parent_index;
	char parent_node;
	byte unknown019[0xb4 - 0x19];
	long havok_component_index;
	byte unknown0b8[0x12c - 0xb8];
	long actor_index;
};

#define E5300_OBJECT_HEADER_GET(index) (&((s_biped_interaction_header *)g_object_headers->data)[(index) & 0xffff])
#define E5300_OBJECT_GET(index) ((s_biped_interaction_object *)E5300_OBJECT_HEADER_GET(index)->object)

extern vector3f *g_real_math_down3d;

point3f *object_get_world_position(long object_index, point3f *result);
long havok_component_last_mapped_body(s_havok_component *component, long node_index);
real havok_component_rigid_body_mass_get(long rigid_body_index, s_havok_component *component);
void havok_component_rigid_body_point_impulse_apply(long rigid_body_index, s_havok_component *component,
	point3f const *point, vector3f const *velocity);

/* pushes the vehicle a biped is in downwards, at the biped's position: by the
   biped definition's +0x274 over the mass of the vehicle body at the biped's
   parent node, times the tick length, gravity and the vehicle definition's
   factor for entering (+0x274, entering 1: entering or boarding) or for
   leaving (+0x278, entering 0). Only a vehicle that is itself attached to
   another object is pushed */
// @retail 0xe5300
void biped_apply_vehicle_seat_impulse(long arg_159e6d_4, long entering)
{
	s_biped_interaction_object *biped = E5300_OBJECT_GET(arg_159e6d_4);

	if (biped->parent_index != NONE)
	{
		s_biped_interaction_header *vehicle_header = E5300_OBJECT_HEADER_GET(biped->parent_index);

		if ((1 << vehicle_header->type) & 2)
		{
			byte *rider_tag = g_tag_instances[biped->definition_index & 0xffff].bytes;
			s_biped_interaction_object *vehicle = (s_biped_interaction_object *)vehicle_header->object;

			if (vehicle->parent_index != NONE)
			{
				byte *local_a2a045_2 = g_tag_instances[vehicle->definition_index & 0xffff].bytes;
				point3f position;
				real factor;

				object_get_world_position(arg_159e6d_4, &position);
				switch (entering)
				{
				case 0:
					factor = *(real *)(local_a2a045_2 + 0x278);
					break;
				case 1:
					factor = *(real *)(local_a2a045_2 + 0x274);
					break;
				default:
					__assume(0);
				}
				if (factor > 0.0f && vehicle->havok_component_index != NONE)
				{
					s_havok_component *component = havok_component_get(vehicle->havok_component_index);
					long rigid_body_index = havok_component_last_mapped_body(component, biped->parent_node);

					if (rigid_body_index != NONE)
					{
						real mass = havok_component_rigid_body_mass_get(rigid_body_index, component);
						real weight = *(real *)(rider_tag + 0x274) / mass;
						real scale = weight * g_game_time_globals->rate * g_physics_globals->gravity * factor;
						vector3f velocity;

						velocity.i = g_real_math_down3d->i * scale;
						velocity.j = g_real_math_down3d->j * scale;
						velocity.k = g_real_math_down3d->k * scale;
						havok_component_rigid_body_point_impulse_apply(rigid_body_index, component, &position,
							&velocity);
					}
				}
			}
		}
	}
}

/* a player (0x21c bytes; the fields read here) */
struct s_weapon_trade_player
{
	byte unknown000[0x2c];
	long unit_index;
	byte unknown030[0x21c - 0x30];
};

void unit_locate_head(long unit_index, point3f *position);
void unit_get_aim_direction(long unit_index, vector3f *vector);
void object_get_facing_vector(long object_index, vector3f *forward);
real vector3f_normalize_get_length(vector3f *vector);
bool __stdcall unit_get_weapon_pickup_options(long unit_index, long weapon_index, bool *modes);

/* an object, with its header's address formed as well although nothing
   reads it: that keeps a later lookup of the same object from reusing this
   one, as in retail (see player_can_trade_weapons) */
PRIVATE inline s_biped_interaction_object *e5470_object_get(long object_index)
{
	s_biped_interaction_object *object = E5300_OBJECT_GET(object_index);
	s_biped_interaction_header *local_header = E5300_OBJECT_HEADER_GET(object_index);

	return object;
}

/* the weapon a unit holds (unit_get_current_weapon), with the same object
   and header lookup as e5470_object_get; the unit index expression is
   evaluated in each lookup (a byte match; the header local is unused, as in
   e5470_object_get, and without it the function scores 99) */
#define E5470_UNIT_CURRENT_WEAPON(unit_index_expr, out_weapon) \
	do \
	{ \
		s_unit_weapon_view *local_unit = (s_unit_weapon_view *)E5300_OBJECT_GET(unit_index_expr); \
		s_biped_interaction_header *local_header = E5300_OBJECT_HEADER_GET(unit_index_expr); \
		(out_weapon) = unit_weapon_in_slot(local_unit, local_unit->current_weapon_index); \
	} while (0)

/* whether a player's unit and an AI unit next to it could swap the weapons
   they hold: both hold one, they stand less than 1.0 apart, the player's
   unit aims at the other and the other faces it, and each accepts the
   other's weapon (inferred). */
// @retail 0xe5470
bool __stdcall player_can_trade_weapons(long player_index, long unit_index)
{
	bool result = false;

	if (e5470_object_get(unit_index)->actor_index != NONE)
	{
		s_weapon_trade_player *player = (s_weapon_trade_player *)g_player_records->data + (player_index & 0xffff);
		long unit_weapon_index;
		long player_weapon_index;

		E5470_UNIT_CURRENT_WEAPON(unit_index, unit_weapon_index);
		E5470_UNIT_CURRENT_WEAPON(player->unit_index, player_weapon_index);

		if (unit_weapon_index != NONE && player_weapon_index != NONE)
		{
			point3f player_position;
			point3f unit_position;
			vector3f direction;
			real distance;

			unit_locate_head(player->unit_index, &player_position);
			unit_locate_head(unit_index, &unit_position);
			vector3d_from_points3d(&player_position, &unit_position, &direction);
			distance = vector3f_normalize_get_length(&direction);
			if (distance > 0.0f && distance < 1.0f)
			{
				vector3f aim;

				unit_get_aim_direction(player->unit_index, &aim);
				if (dot3f(&direction, &aim) > 0.8f)
				{
					vector3f forward;

					object_get_facing_vector(unit_index, &forward);
					if (dot3f(&forward, &direction) < 0.0f)
					{
						bool modes[4];

						if (unit_get_weapon_pickup_options(unit_index, player_weapon_index, modes) && modes[2] &&
							unit_get_weapon_pickup_options(player->unit_index, unit_weapon_index, modes) && modes[2])
						{
							result = true;
						}
					}
				}
			}
		}
	}
	return result;
}
