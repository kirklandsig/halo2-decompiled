#ifndef WEAPON_DEFINITION_H
#define WEAPON_DEFINITION_H

#include "base_definitions.h"
#include "layout_checks.h"

struct s_weapon_player_animation;
struct s_weapon_magazine_definition;
struct s_weapon_trigger_definition;
struct s_weapon_barrel_definition;

struct s_weapon_definition
{
	byte object_type;
	byte unknown001[0x38 - 1];
	long model_index;
	byte unknown03c[0x12c - 0x3c];
	union
	{
		dword flags;
		struct
		{
			dword flag0 : 1;
			dword flag1 : 1;
			dword flag2 : 1;
			dword cannot_be_stowed : 1;
			dword flag4 : 1;
			dword flag5 : 1;
			dword prevents_grenade_throwing : 1;
			dword flag7 : 1;
			dword flag8 : 1;
			dword flag9 : 1;
			dword detonates_when_loose : 1;
			dword stops_when_depleted : 1;
			dword flag12 : 1;
			dword flag13 : 1;
			dword flag14 : 1;
			dword flag15 : 1;
			dword flag16 : 1;
			dword flag17 : 1;
			dword prevents_sprinting : 1;
			dword blocks_fire_while_boosting : 1;
			dword prevents_driver_seat : 1;
			dword prevents_gunner_seat : 1;
			dword can_dual_wield : 1;
			dword is_offhand_only : 1;
			dword is_melee_weapon : 1;
			dword blocks_on_parent_death : 1;
			dword drains_on_hit : 1;
			dword uses_dual_wield_spread : 1;
			dword has_alternate_melee_input : 1;
			dword flag29 : 1;
			dword flag30 : 1;
			dword flag31 : 1;
		};
	};
	byte unknown130[0x138 - 0x130];
	real draw_delay;
	byte unknown13c[0x144 - 0x13c];
	long draw_effect;
	byte unknown148[0x150 - 0x148];
	real overheat_recovery_threshold;
	real overheat_threshold;
	byte unknown158[0x160 - 0x158];
	real cooling_rate;
	real heat_output_scale;
	real overheated_cooling_rate;
	byte unknown16c[0x170 - 0x16c];
	long overheat_effect;
	byte unknown174[0x180 - 0x174];
	long detonation_effect;
	byte unknown184[0x190 - 0x184];
	long melee_damage_index;
	byte unknown194[0x198 - 0x194];
	long melee_self_damage_index;
	byte unknown19c[0x1fe - 0x19c];
	short zoom_level_count;
	real zoom_magnification_minimum;
	real zoom_magnification_maximum;
	byte unknown208[0x238 - 0x208];
	real combat_strength;
	byte unknown23c[0x268 - 0x23c];
	long ammunition_pickup_sound;
	byte unknown26c[0x270 - 0x26c];
	long zoom_in_sound;
	byte unknown274[0x278 - 0x274];
	long zoom_out_sound;
	byte unknown27c[0x284 - 0x27c];
	long hand_marker_name;
	long animation_weapon_class;
	long animation_weapon_type;
	short objective_type;
	short reload_style;
	short tracking_mode;
	byte unknown296[0x2a8 - 0x296];
	long player_animation_count;
	s_weapon_player_animation *player_animations;
	byte unknown2b0[4];
	long hud_layout_index;
	byte unknown2b8[0x2c0 - 0x2b8];
	long magazine_count;
	s_weapon_magazine_definition *magazines;
	long trigger_count;
	s_weapon_trigger_definition *triggers;
	long barrel_count;
	s_weapon_barrel_definition *barrels;
	byte unknown2d8[0x2f4 - 0x2d8];
	long deployed_definition_index;
	byte unknown2f8[0x2fc - 0x2f8];
	long depletion_effect;
	byte unknown300[4];
	long depleted_definition_index;
};
CHECK_OFFSET(s_weapon_definition, flags, 0x12c);
CHECK_OFFSET(s_weapon_definition, draw_delay, 0x138);
CHECK_OFFSET(s_weapon_definition, draw_effect, 0x144);
CHECK_OFFSET(s_weapon_definition, overheat_recovery_threshold, 0x150);
CHECK_OFFSET(s_weapon_definition, overheat_threshold, 0x154);
CHECK_OFFSET(s_weapon_definition, cooling_rate, 0x160);
CHECK_OFFSET(s_weapon_definition, heat_output_scale, 0x164);
CHECK_OFFSET(s_weapon_definition, overheated_cooling_rate, 0x168);
CHECK_OFFSET(s_weapon_definition, overheat_effect, 0x170);
CHECK_OFFSET(s_weapon_definition, detonation_effect, 0x180);
CHECK_OFFSET(s_weapon_definition, melee_damage_index, 0x190);
CHECK_OFFSET(s_weapon_definition, melee_self_damage_index, 0x198);
CHECK_OFFSET(s_weapon_definition, zoom_level_count, 0x1fe);
CHECK_OFFSET(s_weapon_definition, combat_strength, 0x238);
CHECK_OFFSET(s_weapon_definition, ammunition_pickup_sound, 0x268);
CHECK_OFFSET(s_weapon_definition, zoom_in_sound, 0x270);
CHECK_OFFSET(s_weapon_definition, zoom_out_sound, 0x278);
CHECK_OFFSET(s_weapon_definition, hand_marker_name, 0x284);
CHECK_OFFSET(s_weapon_definition, animation_weapon_class, 0x288);
CHECK_OFFSET(s_weapon_definition, animation_weapon_type, 0x28c);
CHECK_OFFSET(s_weapon_definition, objective_type, 0x290);
CHECK_OFFSET(s_weapon_definition, reload_style, 0x292);
CHECK_OFFSET(s_weapon_definition, hud_layout_index, 0x2b4);
CHECK_OFFSET(s_weapon_definition, magazine_count, 0x2c0);
CHECK_OFFSET(s_weapon_definition, deployed_definition_index, 0x2f4);
CHECK_OFFSET(s_weapon_definition, depleted_definition_index, 0x304);
CHECK_SIZE(s_weapon_definition, 0x308);

#endif
