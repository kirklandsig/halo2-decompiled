/* Four-character codes identify groups of tags in map data, from weapons and vehicles to lights and sounds. */

#ifndef TAG_GROUPS_H
#define TAG_GROUPS_H

/* Read a code from the high byte to the low byte. In the little-endian file 'weap' appears as "paew".
   This list covers shared names. Some files define their own, such as 'lifi' in scenario_light_fixtures.cpp.
   cache_tag_get_in_group accepts the tag's own group or either of its two parent groups. */
enum e_tag_code
{
	_tag_code_object = 'obje',
	_tag_code_biped = 'bipd',
	_tag_code_vehicle = 'vehi',
	_tag_code_creature = 'crea',
	_tag_code_item = 'item',
	_tag_code_equipment = 'eqip',
	_tag_code_weapon = 'weap',
	_tag_code_projectile = 'proj',
	_tag_code_collision_model = 'coll',
	_tag_code_physics_model = 'phmo',
	_tag_code_item_collection = 'itmc',
	_tag_code_vehicle_collection = 'vehc',
	_tag_code_damage = 'jpt!',
	_tag_code_sound = 'snd!',
	_tag_code_sound_scenery = 'ssce',
	_tag_code_looping_sound = 'lsnd',
	_tag_code_effect = 'effe',
	_tag_code_light = 'ligh',
	_tag_code_bitmap = 'bitm',
	_tag_code_decal = 'deca',
	_tag_code_character = 'char',
	_tag_code_lens_flare = 'lens',
	_tag_code_material_effects = 'foot',
	_tag_code_breakable_surface = 'bsdt',
	_tag_code_sprite_beam = 'MGS2',
	_tag_code_contrail = 'cont',
	_tag_code_antenna = 'ant!',
	_tag_code_cloth = 'clwd',
	_tag_code_liquid = 'tdtl',
	_tag_code_shader = 'shad',
	_tag_code_particle = 'prt3',
	_tag_code_particle_model = 'PRTM'
};

#endif
