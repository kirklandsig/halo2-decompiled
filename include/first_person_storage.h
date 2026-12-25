/* Each local user has two weapon slots and two poses per slot. */

#ifndef FIRST_PERSON_STORAGE_H
#define FIRST_PERSON_STORAGE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "animation_state.h"
#include "layout_checks.h"

#define MAXIMUM_FIRST_PERSON_USERS 4
#define MAXIMUM_FIRST_PERSON_WEAPONS 2
#define MAXIMUM_FIRST_PERSON_NODES 64

enum
{
	k_first_person_pose_bytes = MAXIMUM_FIRST_PERSON_NODES * (long)sizeof(s_animation_node_orientation),
	k_first_person_orientation_bytes = 2 * k_first_person_pose_bytes,
	k_first_person_orientation_alignment_bits = 4
};

/* The flags of a first person weapon: the view shows it, it has the node map of the weapon model, and it has
   that of the arms. */
enum
{
	_first_person_weapon_active_bit = 0,
	_first_person_weapon_animated_bit,
	_first_person_weapon_arms_animated_bit
};

/* The flags of a first person user: the look angles of the last tick are known, a pose has been built, and
   adjustment is valid. */
enum
{
	_first_person_user_active_bit = 0,
	_first_person_user_animated_bit,
	_first_person_user_adjusted_bit
};

/* The ids of the aiming, sway and ammunition overlays, each a graph and an animation index, and the recoil:
   its amount from 0 to 1 and how fast it changes. */
struct s_first_person_indices
{
	short aiming_graph_index;
	short aiming_animation_index;
	short sway_graph_index;
	short sway_animation_index;
	short ammo_graph_index;
	short ammo_animation_index;
	real recoil_weight;
	real recoil_velocity;
};

// Each model maps its nodes into the weapon's animation graph. A mirrored weapon
// hangs from mirrored_attachment_node_index. sound_animation holds the low half
// of the name of the animation that started the last sound.
struct s_first_person_weapon
{
	dword flags;
	long weapon_index;
	s_animation_state animation;
	c_animation_channel movement_overlay;
	c_animation_channel charged_overlay;
	s_first_person_indices indices;
	short idle_ticks;
	short idle_delay_ticks;
	short resource_request_ticks;
	short fire_hold_ticks;
	long weapon_node_count;
	long arms_node_count;
	long weapon_node_map[MAXIMUM_FIRST_PERSON_NODES];
	long arms_node_map[MAXIMUM_FIRST_PERSON_NODES];
	short mirrored_root_node_index;
	short mirrored_attachment_node_index;
	long orientation_count;
	long node_count;
	transform4x3f nodes[MAXIMUM_FIRST_PERSON_NODES];
	long sound_index;
	short sound_animation;
	byte unknown100e[2];
};

// Movement follows the throttle. Turning follows the previous tick's change in view angles.
struct s_first_person_sway
{
	real forward;
	real left;
	real forward_velocity;
	real left_velocity;
	real yaw;
	real pitch;
	real yaw_velocity;
	real pitch_velocity;
	point2f last_angles;
	point2f angle_change;
};
CHECK_SIZE(s_first_person_sway, 0x30);
CHECK_OFFSET(s_first_person_sway, yaw, 0x10);
CHECK_OFFSET(s_first_person_sway, last_angles, 0x20);

// matrix takes a weapon node into the world. adjustment is the first weapon's
// adjustment node matrix with its first person offset removed.
struct s_first_person_user
{
	dword flags;
	long unit_index;
	long character_index;
	s_first_person_weapon weapons[MAXIMUM_FIRST_PERSON_WEAPONS];
	s_animation_blend_counter overlay_blend;
	s_first_person_sway sway;
	transform4x3f matrix;
	long adjustment_node_index;
	transform4x3f adjustment;
};

CHECK_SIZE(s_first_person_weapon, 0x1010);
CHECK_OFFSET(s_first_person_weapon, weapon_index, 4);
CHECK_OFFSET(s_first_person_weapon, animation, 8);
CHECK_OFFSET(s_first_person_weapon, nodes, 0x308);
CHECK_OFFSET(s_first_person_weapon, sound_index, 0x1008);
CHECK_SIZE(s_first_person_user, 0x20cc);
CHECK_OFFSET(s_first_person_user, unit_index, 4);
CHECK_OFFSET(s_first_person_user, character_index, 8);
CHECK_OFFSET(s_first_person_user, weapons, 0xc);
CHECK_OFFSET(s_first_person_user, overlay_blend, 0x202c);
CHECK_OFFSET(s_first_person_user, sway, 0x2030);
CHECK_OFFSET(s_first_person_user, matrix, 0x2060);
CHECK_LAYOUT(k_first_person_pose_bytes == 0x800);

extern void *g_first_person_users;
extern void *g_first_person_orientation_memory;

#define first_person_users ((s_first_person_user *)g_first_person_users)
#define first_person_orientations ((byte *)g_first_person_orientation_memory)

#endif
