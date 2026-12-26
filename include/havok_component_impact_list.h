/* A component keeps a list of impacts for sounds and effects. A vehicle can release the impacts
   of one friction point when it loses contact. */

#ifndef HAVOK_COMPONENT_IMPACT_LIST_H
#define HAVOK_COMPONENT_IMPACT_LIST_H

#include "base_definitions.h"
#include "data_array.h"
#include "impacts.h"
#include "layout_checks.h"

#define MAXIMUM_IMPACTS_PER_COMPONENT 15
#define k_havok_datum_index_mask 0xffff

/* Each record in g_impact_arrays lists one component's indices into g_impacts.
   Deletion fills the gap with the last index and frees the list when it empties. */
struct s_havok_impact_list
{
	short salt;
	short count;
	long impact_indices[MAXIMUM_IMPACTS_PER_COMPONENT];
};
CHECK_SIZE(s_havok_impact_list, 0x40);

enum e_impact_type
{
	_impact_hit = 0,
	_impact_quiet = 1,
	_impact_rolling = 2,
	_impact_sliding = 3
};

/* Playback can lag behind the contact. The three e_impact_type fields record the current
   motion, the mode still playing and the change waiting for its timer. */
struct s_impact
{
	short salt;
	union
	{
		byte flags;
		struct
		{
			byte : 1;
			byte component_b_faster : 1;
			byte : 6;
		};
	};
	char sort_index;
	real priority; // Squared camera distance, scaled by 1.5 during updates for playing sounds or effects
	short reference_count; // Contacts, joints and friction points can hold references
	char inactive_ticks;
	char sound_size;
	char type;
	char ground_contact_index; // Vehicle friction point index or NONE
	bool is_shared_sound;
	byte is_braking_or_locked;
	char impulse_ticks;
	bool has_pending_impulse;
	byte unknown12[2];
	real peak_impulse_strength;
	real pending_impulse_strength;
	char impulse_age_ticks;
	char playback_mode;
	char active_type_ticks;
	char pending_type;
	char pending_type_ticks;
	byte unknown21[3];
	long component_a;
	long component_b;
	c_surface_material_index material_a;
	c_surface_material_index material_b;
	long looping_sound_a;
	long looping_sound_b;
	long effect_a;
	long effect_b;
	real contact_impulse;
	real tangential_speed;
	real sliding_level;
	real rolling_level;
	vector3f motion_direction;
	vector3f normal;
	point3f position;
	point3f local_position_a;
	point3f local_position_b;
	real peak_speed_squared;
	char peak_speed_age_ticks;
	char continuous_ticks;
	byte unknown92[2];
	long last_impulse_time;
	real last_impulse_scale;
	s_physics_model_shape_key shape;
};

CHECK_SIZE(s_impact, 0xa0);
CHECK_OFFSET(s_impact, reference_count, 0x8);
CHECK_OFFSET(s_impact, ground_contact_index, 0xd);
CHECK_OFFSET(s_impact, material_a, 0x2c);

struct s_havok_component;

extern s_record_pool *g_impact_arrays;

/* Requires a list index other than NONE. */
static inline s_havok_impact_list *havok_impact_list_get(long list_index)
{
	return &((s_havok_impact_list *)g_impact_arrays->data)[list_index & k_havok_datum_index_mask];
}

/* A component without a list counts as having zero impacts. */
static inline long havok_impact_list_count(long list_index)
{
	return list_index == NONE ? 0 : havok_impact_list_get(list_index)->count;
}

/* Allocates the list on first use and appends without checking capacity.
   Call havok_component_impact_make_room first. */
void __fastcall havok_component_impact_add(s_havok_component *component, long impact_index);

/* Releases one reference to each impact of this friction point with a positive count.
   The shared sound pass sets preserve to skip the scan. */
void __fastcall vehicle_release_contact_impacts(long const *object_index, long friction_point_index, bool preserve);

#endif
