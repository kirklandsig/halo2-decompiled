/* The effects, their tag, their locations and the particle systems they start (src/effect_instances.cpp and
   src/particle_simulation_and_rendering.cpp). */

#ifndef EFFECTS_H
#define EFFECTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "data_array.h"
#include "globals.h"
#include "object_queries.h"

/* a marker an effect is placed at: a point, a direction and the marker's
   name (a string id) */
struct s_effect_marker
{
	point3f position;
	vector3f forward;
	dword name;
};

/* who caused an effect */
struct s_effect_owner
{
	long player_index;
	long object_index;
	short team;
};

/* The source supplies the collision position and cluster index for the distance and visibility tests. */
struct s_effect_source
{
	byte unknown00[8];
	point3f position;
	byte unknown14[0xc];
	short index;
};

/* What a new effect is made from (0x60 bytes). attached lets it follow the object, uses_object_functions
   takes its scales and color from the object's functions, and origin is the tint color. The forces_creation
   flag skips the range test and permits deterministic tags. The colors_set flag means that color_a and
   color_b hold the effect's colors. */
struct s_effect_parameters
{
	union
	{
		dword flags;
		struct
		{
			dword attached : 1;
			dword uses_object_functions : 1;
			dword forces_creation : 1;
			dword colors_set : 1;
			dword : 28;
		};
	};
	long tag_index;
	long object_index;
	s_effect_owner owner;
	short node_index;
	s_effect_marker *markers;
	long marker_count;
	vector3f velocity;
	long marker_name;
	long scale_a_function;
	long scale_b_function;
	short tint_color_index;
	real scale_a;
	real scale_b;
	point3f const *origin;
	vector3f const *direction;
	long const *spawn_extents;
	dword color_a;
	dword color_b;
	s_effect_source *source;
};

/* A particle system of an effect event (0x38 bytes). With coordinate_system 0 its particles stay in the
   world, otherwise they move with the effect. placement: 0 anywhere, 1 only above water, 2 only under water,
   3 nowhere. A create_in_mode of 1 excludes effects using special parts for long-dead bipeds, 2 requires
   them. A location_mode of 1 selects first-person weapon nodes, 3 accepts all locations and 0 or 2 skips
   first-person nodes. With one local player, mode 1 also requires a first-person view and 2 excludes it. */
struct s_effect_particle_system_definition
{
	byte unknown00[4];
	long tag_index;
	long location_index;
	short coordinate_system;
	short placement;
	short create_in_mode;
	word location_mode;
	byte sort_depth_bias[2];
	word stops_on_first_expiry : 1;
	word persists_offscreen : 1;
	word recycles_particles : 1;
	word flag3 : 1;
	word inherits_velocity : 1;
	word is_hidden : 1;
	word draws_when_zoomed : 1;
	word flag7 : 1;
	word flag8 : 1;
	word ignores_cluster_visibility : 1;
	word : 6;
	byte unknown18[0x30 - 0x18];
	long emitter_count;
	byte emitters[4];
};

/* A part of an effect event: most kinds are created once, when the event becomes active. create_in and
   create_in_mode have the values of placement and create_in_mode above. a_scales and b_scales tell what the
   effect's scale_a and scale_b multiply: bits 0 and 1 the start and the width of the velocity range, 2 the
   cone angle, 3 and 4 the start and the width of the angular velocity range, 5 the scale of the part. */
struct s_effect_part
{
	short create_in;
	short create_in_mode;
	short location;
	word faces_down : 1;
	word seeks_free_space : 1;
	word is_detached : 1;
	word flag3 : 1;
	word always_places_decal : 1;
	word : 11;
	dword base_group_tag;
	dword group_tag;
	long tag_index;
	real velocity_lower;
	real velocity_upper;
	real velocity_cone_angle;
	real angular_velocity_lower;
	real angular_velocity_upper;
	real radius_lower;
	real radius_upper;
	dword a_scales;
	dword b_scales;
};

/* a beam of an effect event (0x3c bytes) */
struct s_effect_beam
{
	byte unknown00[8];
	short location;
	byte unknown0a[0x3c - 0xa];
};

/* an acceleration an effect event applies to its object (0x14 bytes) */
struct s_effect_acceleration
{
	short create_in;
	short create_in_mode;
	short location;
	byte unknown06[2];
	real acceleration;
	real inner_cone_angle;
	real outer_cone_angle;
};

/* an event of an effect; it waits for the delay and then runs for the duration, both random and in seconds */
struct s_effect_event
{
	byte unknown00[4];
	real skip_chance;
	real delay_lower;
	real delay_upper;
	real duration_lower;
	real duration_upper;
	long part_count;
	s_effect_part *parts;
	long beam_count;
	struct s_effect_beam *beams;
	long acceleration_count;
	s_effect_acceleration *accelerations;
	long particle_system_count;
	s_effect_particle_system_definition *particle_systems;
};

/* The effect tag ('effe'). locations are marker names. The two halves of the location flags have a bit for
   each location that stays where it is in the world when the effect loses its object. For an effect still
   running, a nonzero danger_radius around any non-first-person location of the first marker name can
   delay a checkpoint if it touches a player's bounding sphere. */
struct s_effect_definition
{
	dword ends_when_inactive : 1;
	dword advances_on_creation : 1;
	dword is_deterministic : 1;
	dword flag3 : 1;
	dword flag4 : 1;
	dword has_liquid_parts : 1;
	dword : 26;
	short restart_event_index;
	short location_flags_low;
	real danger_radius;
	long location_count;
	dword *locations;
	long event_count;
	s_effect_event *events;
	byte unknown1c[4];
	long looping_sound_tag_index;
	short looping_sound_location;
	short location_flags_high;
	/* With both limits set, the nearest local camera must be within distance_upper. At or beyond
	   distance_lower the source cluster must also be visible. Forced creation, cutscenes and sources
	   without a cluster bypass these tests. */
	real distance_lower;
	real distance_upper;
};

/* a particle system of an effect and the address of the definition it was made from */
struct s_effect_event_slot
{
	long source_block;
	long particle_system_index;
};

/* The effects (g_effects, 0x190 bytes each). origin is the tint color. event_delay is the length of the
   current event's delay and, once is_event_active is set, that of its duration. location_indices holds the
   first location for each marker name of the tag. */
struct s_effect_datum
{
	short salt;
	union
	{
		word flags;
		struct
		{
			word is_event_active : 1;
			word uses_object_functions : 1;
			word is_stopped : 1;
			word is_hidden : 1;
			word finishes_on_resume : 1;
			word uses_dead_biped_parts : 1;
			word is_finishing : 1;
			word is_attached : 1;
			word has_no_owner : 1;
			word is_sustained : 1;
			word suppresses_object_parts : 1;
			word : 5;
		};
	};
	long tag_index;
	long looping_sound_index;
	long marker_name;
	long scale_a_function;
	long scale_b_function;
	short tint_color_index;
	short unknown1a;
	s_location location;
	point3f origin;
	vector3f velocity;
	union
	{
		vector3f direction;
		struct
		{
			real unknown3c;
			long unknown40;
			long unknown44;
		};
	};
	long object_index;
	s_effect_owner owner;
	long weapon_view_index;
	short event_index;
	short previous_event_index;
	real event_elapsed_time;
	real event_delay;
	real unknown68;
	real scale_a;
	real scale_b;
	real spawn_half_width;
	real spawn_half_height;
	long location_indices[32];
	long first_particle_system_index;
	long last_particle_system_index;
	dword color_a;
	dword color_b;
	byte unknown10c[4];
	s_effect_event_slot event_slots[16];
};

/* The effect locations (g_effect_locations, 0x3c bytes each), in a list for each marker name of an effect.
   With node_index equal to NONE the matrix is in world space. Otherwise it is relative to the node,
   and the top bit of node_index marks a first person weapon node. */
struct s_effect_location_datum
{
	short salt;
	short node_index;
	long next_index;
	transform4x3f matrix;
};

/* Each record in g_particle_system_pool takes 0x54 bytes. A normalized_age of 1 marks one lifetime. */
struct s_particle_system_datum
{
	short salt;
	short unknown02;
	real normalized_age;
	real inverse_lifetime;
	word is_emitting : 1;
	word flag1 : 1;
	word flag2 : 1;
	word simulates_particles : 1;
	word stops_on_first_expiry : 1;
	word persists_offscreen : 1;
	word recycles_particles : 1;
	word flag7 : 1;
	word has_current_emission : 1;
	word has_previous_emission : 1;
	word is_in_sky : 1;
	word : 5;
	word definition_index;
	long tag_index;
	long event_index;
	long effect_index;
	s_location location;
	long source_location_index;
	real random[2];
	long location_index;
	long last_location_index;
	long next_index;
	long previous_index;
	long first_child_index;
	long last_child_index;
	s_particle_system_datum *parent;
	long parent_particle_index;
	dword color;

	void set_location(s_location const *location);
	struct s_effect_particle_system_definition *particle_system_lookup_source_block();
	void particle_system_set_tint(dword color_a, dword color_b, bool multiplied, bool tinted);
};

/* the particle locations (g_particle_location_pool, 0x34 bytes each) */
struct s_particle_location_datum
{
	short salt;
	short unknown02;
	byte unknown04[8];
	long next_index;
	point3f position;
	byte unknown1c[0x34 - 0x1c];
};

extern s_record_pool *g_effects;
extern s_record_pool *g_effect_locations;
extern s_record_pool *g_particle_system_pool;
extern s_record_pool *g_particle_pool;
extern s_record_pool *g_particle_emitter_pool;
extern s_record_pool *g_particle_location_pool;

// The low 16 bits select a record of the given type in the pool.
#define DATUM(array, type, index) ((type *)((array)->data) + ((index) & 0xffff))

/* The low 16 bits select the tag whose definition is read as type. */
#define TAG_GET(type, index) ((type *)g_tag_instances[(index) & 0xffff].bytes)
// Read the group word at the start of the tag entry.
#define TAG_GROUP(index) (*(dword *)&g_tag_instances[(short)(index)])

/* the datum of an index, or null if it is gone; the high 16 bits of the index must equal its salt */
static inline byte *record_pool_lookup_checked(s_record_pool *data, long datum_index)
{
	byte *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & 0xffff;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;

			if (*(short *)datum != 0 && *(short *)datum == (datum_index >> 16))
				result = datum;
		}
	}
	return result;
}

/* record_pool_activate, inline to match the original's code */
static inline void data_make_valid_inlined(s_record_pool *data)
{
	data->valid = true;
	record_pool_release_all(data);
}

/* Reset empties all four particle pools and marks them valid. Invalidation leaves their data intact. */
static inline void particle_pools_reset(void)
{
	data_make_valid_inlined(g_particle_system_pool);
	data_make_valid_inlined(g_particle_pool);
	data_make_valid_inlined(g_particle_emitter_pool);
	data_make_valid_inlined(g_particle_location_pool);
}

static inline void particle_pools_invalidate(void)
{
	g_particle_location_pool->valid = false;
	g_particle_emitter_pool->valid = false;
	g_particle_pool->valid = false;
	g_particle_system_pool->valid = false;
}

/* What a particle tag answers about itself. There is one object for the particles ('prt3') and one for the
   particle models ('PRTM'); particle_get_tag_interface picks one by the group of a tag and points it at that
   tag. */
class c_particle_tag_interface
{
public:
	virtual void v0() {}
	virtual void v1() {}
	virtual void v2() {}
	virtual void v3() {}
	virtual void v4() {}
	virtual void v5() {}
	virtual void v6() {}
	virtual struct s_effect_particle_system_definition *particle_system_lookup_source_block(word index) { return 0; }
	virtual void v8() {}
	virtual void v9() {}
	virtual long const *particle_get_material_parameters() { return 0; }
	virtual void render(s_particle_system_datum *system, void *a, void *b, void *c) {}
	virtual void v12() {}
	virtual void v13() {}
	virtual void v14() {}
	virtual void v15() {}
	virtual void v16() {}
	virtual bool multiplied() { return false; }
	virtual bool tinted() { return false; }
	virtual void v19() {}
	virtual void initialize(long tag_index) {}
};

c_particle_tag_interface *particle_get_tag_interface(long tag_index);

class c_particle_interface;
class c_particle_model_interface;

extern c_particle_interface g_particle_tag_interface;
extern c_particle_model_interface g_particle_model_tag_interface;

/* the interface object for a tag's group, pointed at the tag, or null for other groups;
   particle_get_tag_interface (biped_airborne.cpp) is the same out of line */
inline c_particle_tag_interface *particle_object_for_tag(long tag_index)
{
	c_particle_tag_interface *result = 0;

	switch (TAG_GROUP(tag_index))
	{
	case 'prt3':
		result = (c_particle_tag_interface *)&g_particle_tag_interface;
		break;
	case 'PRTM':
		result = (c_particle_tag_interface *)&g_particle_model_tag_interface;
		break;
	}
	if (result)
		result->initialize(tag_index);
	return result;
}

/* For one step of effect_emit_particle_system, scale gives the time since the event began at the start
   of the step and step_seconds gives the step length, both in seconds. location_index selects the next particle
   location to use. */
struct s_particle_system_spawn
{
	real scale;
	real step_seconds;
	long location_index;
};

/* particles (src/particle_simulation_and_rendering.cpp) */
void particle_allocate_pools(void);
void particle_systems_update_locations(void);
void __stdcall particle_system_destroy_tree(long particle_system_index);
void particle_system_unlink(s_particle_system_datum *particle_system, long *first_index, long *last_index);
void particle_system_link(s_particle_system_datum *particle_system, long *first_index, long *last_index);
long particle_system_create(struct s_effect_particle_system_definition *definition, long effect_index, long tag_index, short definition_index, long event_index);
void particle_system_emit_at_transform(s_particle_system_datum *particle_system, s_particle_system_spawn *spawn, transform4x3f const *matrix, bool field_b4);

/* effects (src/effect_instances.cpp) */
void effect_release(long effect_index);
void effect_remove_event_slot(long effect_index, long value);
/* starts an effect on an object; origin is the tint color; the order of the arguments matches the original's
   code */
long effect_start_at_object_position(long tag_index, s_effect_owner const *owner, long object_index, real scale_a, real scale_b, point3f const *origin, vector3f const *direction);
/* the same with the object first */
inline long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a, long tag_index, real scale_b, point3f const *origin, vector3f const *direction)
{
	return effect_start_at_object_position(tag_index, owner, object_index, scale_a, scale_b, origin, direction);
}

#endif
