// @flags /O2 /Gr
/* The sound scenery object type: its definition and the callbacks that create and place an object. */

#include "sound_emitter.h"
#include "game_engine_defaults.h"
#include "object_base_type.h"
#include "object_memory_and_update.h"
#include "tag_groups.h"

enum
{
	k_scenario_sound_scenery_offset = 0xd8,
	k_scenario_sound_scenery_palette_offset = 0xe0
};

// Turns off the shadow of a new sound scenery object. Creation always succeeds.
// @retail 0x207b90
bool __stdcall sound_emitter_create(long object_index, long placement, long out_of_memory_address)
{
	s_sound_emitter_datum *scenery = sound_emitter_get(object_index);
	dword *flags = &scenery->object_flags;
	*flags |= k_object_shadow_disabled;
	return true;
}

// Copies the settings of the object's sounds from its place in the scenario.
// Unless the loop is under explicit control, object_looping_sound_get_location takes the mode
// and height, positive distances and cone angles, and a negative outer cone gain.
// @retail 0x207bc0
void __stdcall sound_emitter_place(long object_index, s_sound_emitter_placement *placement)
{
	s_sound_emitter_datum *scenery = sound_emitter_get(object_index);
	scenery->sound_overrides[_sound_override_distance_mode] = placement->sound_overrides[_sound_override_distance_mode];
	scenery->sound_overrides[_sound_override_height] = placement->sound_overrides[_sound_override_height];
	scenery->sound_overrides[_sound_override_minimum_distance] = placement->sound_overrides[_sound_override_minimum_distance];
	scenery->sound_overrides[_sound_override_maximum_distance] = placement->sound_overrides[_sound_override_maximum_distance];
	scenery->sound_overrides[_sound_override_inner_cone_angle] = placement->sound_overrides[_sound_override_inner_cone_angle];
	scenery->sound_overrides[_sound_override_outer_cone_angle] = placement->sound_overrides[_sound_override_outer_cone_angle];
	scenery->sound_overrides[_sound_override_outer_cone_gain] = placement->sound_overrides[_sound_override_outer_cone_gain];
}

// The definition of the object type, with the callbacks in the same slots as in s_object_type_definition. It names
// only those that sound scenery fills in. The others stay NULL.
struct s_sound_emitter_type_definition
{
	char const *name;
	dword group_tag;
	short datum_size;
	short scenario_datums_offset;
	short scenario_palette_offset;
	short scenario_datum_size;
	void *callbacks_before_create[7];
	bool (__stdcall *create)(long, long, long);
	void (__stdcall *place)(long, s_sound_emitter_placement *);
	void *callbacks_after_place[19];
	void (__stdcall *callback_80)(dword);	/* its purpose is unknown, and the function here does nothing */
	void *type_hierarchy[2];
	byte rest_of_hierarchy_and_next[0xc8 - 0x8c];	/* 14 empty places of type_hierarchy, then next */
};

CHECK_SIZE(s_sound_emitter_type_definition, 0xc8);
CHECK_OFFSET(s_sound_emitter_type_definition, create, 0x2c);
CHECK_OFFSET(s_sound_emitter_type_definition, type_hierarchy, 0x84);

s_sound_emitter_type_definition g_object_type_sound_scenery =
{
	"sound_scenery", _tag_code_sound_scenery, sizeof(s_sound_emitter_datum),
	k_scenario_sound_scenery_offset, k_scenario_sound_scenery_palette_offset, sizeof(s_sound_emitter_placement),
	{ NULL, NULL, NULL, NULL, NULL, NULL, NULL },
	sound_emitter_create,
	sound_emitter_place,
	{ NULL },
	callback_ignore_argument,
	{ &g_object_type_base, &g_object_type_sound_scenery }
};
