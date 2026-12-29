/* Stores each local user's two weapon slots and the sway and camera adjustment they share.
   The weapon slots hold the node matrices. A separate orientation buffer holds each slot's
   current pose followed by its saved pose for blending. */

#ifndef FIRST_PERSON_STORAGE_H
#define FIRST_PERSON_STORAGE_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "animation_state.h"
#include "layout_checks.h"

#define MAXIMUM_FIRST_PERSON_USERS 4
#define MAXIMUM_FIRST_PERSON_WEAPONS 2
#define MAXIMUM_FIRST_PERSON_NODES 64

/* The orientation buffer has two poses for each weapon slot of each user, aligned to 16 bytes. */
enum
{
	k_first_person_poses_per_weapon = 2, /* the current one, then the saved one */
	k_first_person_pose_bytes = MAXIMUM_FIRST_PERSON_NODES * (long)sizeof(s_animation_node_orientation),
	k_first_person_orientation_bytes = k_first_person_poses_per_weapon * k_first_person_pose_bytes,
	k_first_person_orientation_alignment_bits = 4
};

/* Flags in s_first_person_weapon. Only active slots build and draw a weapon pose.
   A slot can keep its node maps when the camera hides the weapon. */
enum
{
	_first_person_weapon_active_bit = 0,
	_first_person_weapon_has_node_map_bit,
	_first_person_weapon_has_arms_node_map_bit
};

/* Bits of s_first_person_user::flags, shared by both hands. They tell whether the previous view angles,
   the poses and the camera adjustment are usable. Building a pose for either hand sets the pose bit.
   Rebuilding either slot clears it. The weapon's explicit pose save and final pose blend require this bit.
   The animation update can still save a pose when a transition ends. */
enum
{
	_first_person_user_has_last_angles_bit = 0,
	_first_person_user_has_pose_bit,
	_first_person_user_has_adjustment_bit
};

/* The overlays of one weapon slot, which are animations played on top of its pose: aiming, sway, the
   ammunition display and recoil. A graph index of NONE selects the weapon's own animation graph. Other
   graph indices select inherited graphs. An animation index of NONE skips that overlay. Movement and
   charge have their own channels in s_first_person_weapon.
   Recoil has no animation of its own. It plays a frame of the sway animation at recoil_weight
   multiplied by the shared overlay fade weight.
   Primary fire adds to recoil velocity. The weight returns toward zero between shots. */
struct s_first_person_overlays
{
	short aiming_graph_index;
	short aiming_animation_index;
	short sway_graph_index;
	short sway_animation_index;
	short ammo_graph_index;
	short ammo_animation_index;
	real recoil_weight; /* 0 to 1 */
	real recoil_velocity;
};

/* One hand's weapon. Each model maps its nodes into the weapon's animation graph.
   NONE leaves a node unmapped. The offhand map keeps only the arm nodes marked for that hand.
   A mirrored weapon hangs from mirrored_attachment_node_index. */
struct s_first_person_weapon
{
	dword flags;
	long weapon_index; /* NONE for an empty slot */
	s_animation_state animation;
	c_animation_channel movement_overlay;
	c_animation_channel charged_overlay;
	s_first_person_overlays overlays;
	short idle_ticks;
	short idle_delay_ticks; /* Zero picks a new random delay on the next idle check. */
	short resource_request_ticks; /* Counts down to the next request for predicted resources. */
	short fire_hold_ticks; /* Time left to hold the firing pose. */
	long weapon_node_count;
	long arms_node_count;
	long weapon_node_map[MAXIMUM_FIRST_PERSON_NODES];
	long arms_node_map[MAXIMUM_FIRST_PERSON_NODES];
	short mirrored_root_node_index;
	short mirrored_attachment_node_index;
	long orientation_count; /* Animation graph nodes in the pose. */
	long node_count; /* View-relative matrices built from the pose. Cleared when the slot is rebuilt. */
	transform4x3f nodes[MAXIMUM_FIRST_PERSON_NODES];
	long sound_index;
	short sound_animation; /* Low half of the animation name that started the sound, or NONE. */
	byte unknown100e[2];
};

/* Both weapons sway with the user's throttle and the previous tick's change in view angles.
   forward, left, yaw and pitch are weights from -1 to 1. Turning uses yaw rate and negated pitch rate. */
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
	point2f last_angles; /* View yaw and pitch in radians. */
	point2f angle_change;
};
CHECK_SIZE(s_first_person_sway, 0x30);
CHECK_OFFSET(s_first_person_sway, yaw, 0x10);
CHECK_OFFSET(s_first_person_sway, last_angles, 0x20);

/* One local user's view. An adjustment node in the primary weapon's animation graph can move
   the camera. adjustment holds the node's matrix with the weapon's first person offset removed. */
struct s_first_person_user
{
	dword flags;
	long unit_index; /* NONE when detached */
	long representation_index; /* Player representation for the arms and body models. */
	s_first_person_weapon weapons[MAXIMUM_FIRST_PERSON_WEAPONS]; /* Slot 0 is primary, slot 1 is offhand. */
	s_animation_blend_counter overlay_blend; /* Shared fade for movement, charge, aiming and sway. */
	s_first_person_sway sway;
	transform4x3f matrix; /* From view space to world space. */
	long adjustment_node_index; /* NONE if the graph has no adjustment node */
	transform4x3f adjustment;
};

CHECK_SIZE(s_first_person_weapon, 0x1010);
CHECK_OFFSET(s_first_person_weapon, weapon_index, 4);
CHECK_OFFSET(s_first_person_weapon, animation, 8);
CHECK_OFFSET(s_first_person_weapon, nodes, 0x308);
CHECK_OFFSET(s_first_person_weapon, sound_index, 0x1008);
CHECK_SIZE(s_first_person_user, 0x20cc);
CHECK_OFFSET(s_first_person_user, unit_index, 4);
CHECK_OFFSET(s_first_person_user, representation_index, 8);
CHECK_OFFSET(s_first_person_user, weapons, 0xc);
CHECK_OFFSET(s_first_person_user, overlay_blend, 0x202c);
CHECK_OFFSET(s_first_person_user, sway, 0x2030);
CHECK_OFFSET(s_first_person_user, matrix, 0x2060);
CHECK_LAYOUT(k_first_person_pose_bytes == 0x800);

extern void *g_first_person_users;
extern void *g_first_person_orientation_memory;

/* The state of each local user, by user index, and the orientation buffer as bytes. */
#define first_person_users ((s_first_person_user *)g_first_person_users)
#define first_person_orientations ((byte *)g_first_person_orientation_memory)

#endif
