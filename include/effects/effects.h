/* An effect plays a sequence of events at named markers. Events can push an object, create parts
   such as lights and decals, draw beams and start particle systems that outlive the event.
   A marker gives a position and orientation. An effect turns each marker it finds into a location,
   an s_effect_location_datum, and keeps one list of locations for each marker name in its tag.
   An s_location is something else: the leaf and cluster of the level where an effect or system is.
   A tag holds the settings for one kind of effect.
   s_effect_parameters holds what the caller supplies and s_effect_definition what the tag says.
   A running effect is an s_effect_datum, and each of its particle systems an s_particle_system_datum.
   The interface to the two kinds of particle tag and the work on the pools follow at the end. */

#ifndef EFFECTS_H
#define EFFECTS_H

#include "tag_groups.h"
#include "effect_owner.h"
#include "base_definitions.h"
#include "real_math_types.h"
#include "data_array.h"
#include "globals.h"
#include "object_queries.h"
#include "biped_airborne.h"
#include "particle_locations.h"
#include "particle_records.h"

/* Neutral packed color for effects and particle systems. */
#define k_default_effect_color 0xff808080

/* s_effect_parameters.flags */
enum
{
	_effect_attached_bit = 0,
	_effect_forces_creation_bit = 2,
	k_attach_effect = 1 << _effect_attached_bit,
	k_effect_uses_object_functions_flag = 2,
	k_force_effect_creation = 1 << _effect_forces_creation_bit
};

/* The flags of a particle system's definition that are read as bytes */
enum
{
	k_particle_system_stops_on_first_expiry_low_flag = 1,
	_particle_system_is_disabled_bit = 3,
	k_particle_system_recycles_while_visible_high_flag = 1,
};

/* Water test for a part or a particle system. */
enum e_effect_placement
{
	_effect_placement_anywhere = 0,
	_effect_placement_above_water = 1,
	_effect_placement_under_water = 2,
	_effect_placement_nowhere = 3,
};

/* A long-dead biped can use a different set of parts and particle systems. */
enum e_effect_biped_mode
{
	_effect_on_any_biped = 0,
	_effect_not_on_dead_biped = 1,
	_effect_only_on_dead_biped = 2,
};

/* Selects which markers of an effect are used: those on the holder's first-person weapon, all others or both.
   With one local user, _effect_location_first_person needs the weapon's first-person view to create and emit,
   and _effect_location_third_person_only does neither in that view.
   In a first-person view, _effect_location_third_person_only also leaves out the particle systems of effects on
   the viewer's own unit, even in split screen. */
enum e_effect_location_mode
{
	_effect_location_third_person = 0,  /* skips first-person weapon nodes */
	_effect_location_first_person = 1,  /* first-person weapon nodes only */
	_effect_location_third_person_only = 2,  /* skips first-person weapon nodes and tests the view */
	_effect_location_any = 3,
};

/* Bits of a_scales and b_scales in s_effect_part. They select what scale_a and scale_b multiply in a part.
   Both fields use the same bits. */
enum
{
	_effect_scales_velocity_lower_bit = 0,
	_effect_scales_velocity_range_bit = 1,  /* the width of the range */
	_effect_scales_cone_angle_bit = 2,
	_effect_scales_spin_lower_bit = 3,
	_effect_scales_spin_range_bit = 4,
	_effect_scales_part_bit = 5,

	k_effect_scales_cone_angle_flag = 1 << _effect_scales_cone_angle_bit,
	k_effect_scales_part_flag = 1 << _effect_scales_part_bit,
};

enum
{
	k_effect_location_limit = 32,  /* marker names in the tag */
	k_effect_particle_system_slot_limit = 16,  /* slots for systems defined by the effect's own events */
	k_effect_markers_per_location_limit = 16,
	k_particle_system_random_count = 2,  /* system random inputs 0 and 1 */
};

/* s_effect_datum.flags */
enum
{
	_effect_is_hidden_bit = 3,

	k_effect_event_is_active_flag = 1,
	k_effect_is_stopped_flag = 4,
	k_effect_is_hidden_flag = 1 << _effect_is_hidden_bit,
	k_effect_finishes_on_resume_flag = 0x10,
};

/* s_effect_location_datum.node_index */
enum
{
	k_effect_node_is_first_person_flag = 0x8000,
	k_effect_node_index_mask = 0x7fff,
};

/* Masks and a bit index for s_particle_system_datum.flags */
enum
{
	k_particle_system_emitting_flag = 1,
	k_particle_system_simulating_flag = 8,
	k_particle_system_current_emission_flag = 0x100,
	_particle_system_in_sky_bit = 10,
};

/* A caller-supplied marker takes precedence over an object marker of the same name. */
struct s_effect_marker
{
	point3f position;
	vector3f forward;
	dword name;  /* string ID, _string_id_any for the fallback */
};

/* Prefix of s_collision_test_result. The range test uses the hit point and end cluster.
   Supply the full result for surface lighting or decals. Both can read past this record. */
struct s_effect_source
{
	long collision_type;  /* e_collision_hit */
	real hit_fraction;  /* fraction along the trace */
	point3f position;
	s_location start_location;
	long end_leaf_index;
	short cluster_index;  /* end cluster, NONE bypasses the range test */
};
CHECK_OFFSET(s_effect_source, position, 0x8);
CHECK_OFFSET(s_effect_source, end_leaf_index, 0x1c);
CHECK_OFFSET(s_effect_source, cluster_index, 0x20);

/* Supply the effect tag and starting conditions. Attached effects follow their objects.
   With uses_object_functions set, object functions can supply scales and a valid nonzero
   tint_color_index selects an object color. Otherwise the effect uses tint_color.
   Forced creation skips the range test and permits deterministic tags, whose event times and skips
   come from the random seed shared by all machines. It still needs an event and a slot. A full pool can
   evict the first nondeterministic effect for a deterministic one.
   The impact initializer uses s_effect_new_data to write flags and source as signed longs. */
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
			dword colors_set : 1;  /* light_color and surface_color were supplied or saved from a light sample */
			dword : 28;
		};
	};
	long tag_index;
	long object_index;  /* NONE for a free effect */
	s_effect_owner owner;
	short node_index;  /* NONE selects node zero for markers supplied on an object. */
	s_effect_marker *markers;
	long marker_count;
	vector3f velocity;
	long marker_name;  /* replaces _marker_effect_given_at_start in the tag */
	long scale_a_function;
	long scale_b_function;
	short tint_color_index;
	real scale_a;
	real scale_b;
	point3f const *tint_color;
	vector3f const *direction;
	long const *spawn_extents;  /* optional bits of two reals, half-width then half-height */
	dword light_color;  /* packed color of the light that falls on the surface */
	dword surface_color;  /* packed color of the lit surface itself */
	s_effect_source *source;  /* optional collision for the initial update */
};

/* An effect event, particle or breakable surface can own a particle system definition.
   Particles fade in after near_distance and out before far_distance. Distances are in world units,
   and a zoomed view counts as closer. Within near_fade_range of near_distance, visibility is the
   distance past near_distance times near_fade_scale. Within far_fade_range of far_distance, it is
   the distance left times far_fade_scale. The near range takes precedence.
   Emission at a transform uses the greatest fade across sampled views, or one for a first-person weapon marker.
   Direct emission from a breakable surface keeps the initial fade of one.
   Drawing uses the current view and skips distance fading for camera-relative and sky locations.
   Cutscenes and sky systems give full visibility in sampled views. */
struct s_effect_particle_system_definition
{
	byte unknown00[4];
	long tag_index;
	long location_index;  /* index into the marker names, NONE skips creation on an effect */
	/* _particle_world_space keeps particles in the world. With other values they follow the emitter. */
	short coordinate_system;
	short placement;  /* e_effect_placement */
	short create_in_mode;  /* e_effect_biped_mode */
	word location_mode;  /* e_effect_location_mode */
	short sort_depth_bias;  /* Each positive unit sorts the location as if it were 0.05 world units farther away. */
	union
	{
		struct
		{
			word stops_on_first_expiry : 1;
			word persists_offscreen : 1;
			word recycles_particles : 1;  /* Wrap particle age while emitting without resetting motion or position.
                                        Accumulate new particles only when the emitter's list is empty. */
			word is_disabled : 1;  /* never created */
			word inherits_velocity : 1;
			word is_hidden : 1;
			word draws_when_zoomed : 1;
			word spreads_births : 1;  /* Spread births over the step if the previous step had an emission request.
                               In world space, also spread them along the emitter's path. */
			word recycles_while_visible : 1;  /* Recycle while the location's stored distance fade is positive.
                                       The fade starts at one. Each emitter update replaces it.
                                       It stays unchanged after emission stops. */
			word ignores_cluster_visibility : 1;
			word : 6;
		};
		struct
		{
			byte flags_low;
			byte flags_high;
		};
	};
	real near_distance;
	real near_fade_range;
	real near_fade_scale;
	real far_distance;
	real far_fade_range;
	real far_fade_scale;
	long emitter_count;
	s_particle_emitter_definition *emitters;

	/* Advances one location's particles by dt seconds during simulation.
	   Estimates bounds before motion rules and offscreen clearing.
	   Nonpersistent locations unseen since before the previous frame lose their particles. */
	void particle_location_update_particles(
		struct s_particle_system_datum *system, real dt, s_particle_location_datum *location);
};

/* A visible event creates most parts once at eligible third-person markers.
   While active, visible and neither stopped nor finishing, the effect submits flares and sprite
   beams and updates liquid opacity using first-person weapon markers in the holder's first-person view. */
struct s_effect_part
{
	short create_in;  /* e_effect_placement */
	short create_in_mode;  /* e_effect_biped_mode */
	short location;  /* marker name index, NONE skips the part */
	word faces_down : 1;
	word seeks_free_space : 1;
	word is_detached : 1;
	word : 1;
	word always_places_decal : 1;
	word : 11;
	dword base_group_tag;
	dword group_tag;
	long tag_index;
	real velocity_lower;  /* launch speeds for swarms and objects, trace lengths for decals */
	real velocity_upper;
	real velocity_cone_angle;  /* radians */
	real angular_velocity_lower;  /* spin limits for an object launched about a random axis */
	real angular_velocity_upper;
	/* The free-space test uses this radius in world units. Decal projection multiplies
	   the tag radius by a random value from this range, treating zero as one. */
	real radius_lower;
	real radius_upper;
	dword a_scales;  /* _effect_scales_* bits for scale_a and scale_b */
	dword b_scales;
};

/* Each visible step of the active event pushes the object at each matching third-person marker.
   The impulse turns from forward by a random angle between the limits in radians, or stays
   forward if the axis cannot be normalized. Ignores create_in and create_in_mode. */
struct s_effect_acceleration
{
	short create_in;  /* e_effect_placement */
	short create_in_mode;  /* e_effect_biped_mode */
	short location;  /* marker name index, NONE skips the impulse */
	byte unknown06[2];
	real acceleration;  /* multiplied by the object definition's acceleration scale */
	real inner_cone_angle;
	real outer_cone_angle;
};

/* One step in an effect tag. Delay and duration are drawn from their ranges in seconds. */
struct s_effect_event
{
	byte unknown00[4];
	real skip_chance;  /* probability of skipping this event when advancing from the previous one */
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

/* The effect tag ('effe') defines events and marker names. Each location flag selects a name.
   On object deletion, surviving effects with particle systems keep selected markers in world
   space except first-person weapon markers. An update that finds the object gone deletes the effect.
   Until stopped, an effect can delay checkpoints where a player's sphere meets a nonzero
   danger_radius at a non-first-person location of the first marker name. */
struct s_effect_definition
{
	dword ends_when_inactive : 1;
	dword advances_on_creation : 1;
	dword is_deterministic : 1;
	/* Either flag requests lighting from supplied colors, the root object's cached light,
	   the impact surface or a ray from the first marker, in that order.
	   Object updates can replace the colors with the root object's cached light. */
	dword takes_light_color_first : 1;
	dword takes_light_color_second : 1;
	dword has_liquid_parts : 1;
	dword : 26;
	short restart_event_index;  /* sustained and function-driven effects loop here, or at event 0 for NONE */
	short location_flags_low;
	real danger_radius;  /* world units, 0 disables the checkpoint test */
	long location_count;
	dword *locations;
	long event_count;
	s_effect_event *events;
	byte unknown1c[4];
	long looping_sound_tag_index;  /* NONE for silence */
	short looping_sound_location;  /* marker name index */
	short location_flags_high;
	/* The nearest local camera must be closer than distance_lower or within distance_upper
	   with the source cluster visible. Forced creation, cutscenes, a missing source or cluster
	   and either zero limit bypass the test. */
	real distance_lower;
	real distance_upper;
};

/* One entry in an effect's table of the particle systems that its own events define.
   The effect finds an existing system by the address of its definition in the tag. A free slot holds 0 and NONE. */
struct s_effect_particle_system_slot
{
	long definition_address;  /* of an s_effect_particle_system_definition */
	long particle_system_index;
};

/* One live effect in g_effects. Its timer measures the delay first and the duration once the
   event is active. Its marker lists and particle systems can survive a change of event.
   light_color and surface_color tint its particle systems. Both start at k_default_effect_color.
   Supplied colors or a light sample can replace them. direction is stored but never read. */
struct s_effect_datum
{
	short salt;
	union
	{
		word flags;
		byte flags_low;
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
			word has_no_owner : 1;  /* Creation clears all flags after setting this bit. */
			word is_sustained : 1;  /* renewed for one update at a time */
			word suppresses_object_parts : 1;
			word : 5;
		};
	};
	long tag_index;
	long looping_sound_index;  /* NONE while no loop is playing */
	long marker_name;  /* replaces _marker_effect_given_at_start in the tag */
	long scale_a_function;
	long scale_b_function;
	short tint_color_index;
	short unknown1a;
	s_location location;
	point3f tint_color;
	vector3f velocity;
	union
	{
		vector3f direction;
		struct
		{
			real direction_i;
			long direction_j_bits;
			long direction_k_bits;
		};
	};
	long object_index;  /* NONE for a free effect */
	s_effect_owner owner;
	long weapon_view_index;  /* local user, NONE without a first-person weapon view */
	short event_index;
	short previous_event_index;  /* Holds NONE until the first activation, then the last event activated. */
	real event_elapsed_time;  /* seconds into the delay or duration */
	real event_phase_duration;  /* total seconds in that phase */
	real unknown68;  /* Set to -1 when the event becomes active, never read. */
	real scale_a;
	real scale_b;
	real spawn_half_width;
	real spawn_half_height;
	long location_indices[k_effect_location_limit];  /* head for each marker name, NONE for an empty list */
	long first_particle_system_index;  /* NONE when there are no systems */
	long last_particle_system_index;
	dword light_color;  /* packed color of the light that falls on the surface */
	dword surface_color;  /* packed color of the lit surface itself */
	byte unknown10c[4];
	s_effect_particle_system_slot particle_system_slots[k_effect_particle_system_slot_limit];
};

/* The effect locations (g_effect_locations, 0x3c bytes each), in a list for each marker name of an effect.
   With node_index equal to NONE the matrix is in world space. Otherwise it is relative to the node,
   and k_effect_node_is_first_person_flag in node_index marks a first person weapon node. */
struct s_effect_location_datum
{
	short salt;
	short node_index;
	long next_index;
	transform4x3f matrix;
};

/* A live system in g_particle_system_pool owns a list of emitter locations and a list of child
   systems attached to its particles. NONE marks the ends of both lists. */
struct s_particle_system_datum
{
	short salt;
	short unknown02;
	real normalized_age;  /* 1 marks one lifetime */
	real inverse_lifetime;  /* reciprocal seconds */
	union
	{
		word flags;
		struct
		{
			word is_emitting : 1;
			word : 1;
			word : 1;
			word simulates_particles : 1;
			word stops_on_first_expiry : 1;
			word persists_offscreen : 1;
			word recycles_particles : 1;
			word : 1;
			word has_current_emission : 1;
			word has_previous_emission : 1; /* Read separately by s_particle_system_flags_view in particle_emitter_placement.cpp. */
			word is_in_sky : 1;
			word : 5;
		};
	};
	word definition_index;  /* system within the source event, particle or breakable surface */
	long tag_index;  /* tag containing the definition */
	long event_index;  /* used for effect tags */
	long effect_index;  /* NONE for an independent system */
	s_location location;
	long source_location_index;  /* marker name index, zero for the parent's first name in child systems */
	real random[k_particle_system_random_count];  /* shader inputs in [0, 1], chosen at creation */
	long first_location_index;
	long last_location_index;
	long next_index;
	long previous_index;
	long first_child_index;
	long last_child_index;
	s_particle_system_datum *parent;  /* null for a root system */
	long parent_particle_index;
	dword color;

	/* Copies the map location to this system and all its descendants. */
	void set_location(s_location const *location);

	/* Returns the original system definition, or null for an unsupported source tag. */
	struct s_effect_particle_system_definition *find_definition();

	/* Sets the system's color from the two that its particle tag asks for. Both flags multiply matching
	   RGB components. uses_surface_color alone halves the surface RGB. Both cases clear alpha.
	   uses_light_color alone copies light_color. With neither flag, the system keeps its color.
	   An effect passes its own light_color and surface_color. A child system gets its parent's color in place
	   of the light and white in place of the surface. */
	void particle_system_set_tint(dword light_color, dword surface_color, bool uses_light_color, bool uses_surface_color);
};

/* One emission step in seconds. elapsed_seconds is the event's age at the start of the step
   or the parent particle's current age minus step_seconds for a child system.
   location_index selects the next particle location. NONE requests a new one. */
struct s_particle_system_spawn
{
	real elapsed_seconds;
	real step_seconds;
	long location_index;
};

/* Reads a particle tag of either group, sprite particle or particle model. Each group has one shared
   object with this interface. Initialization replaces its selected tag.
   Marker names direct child systems up, down or opposite the parent particle's motion.
   An effect index of NONE means no effect. Both groups return NONE for birth.
   Callers pass a word index and render pointers where c_particle_definition_interface takes longs. */
class c_particle_tag_interface
{
public:
	virtual dword impact_effect_group() { return 0; }
	virtual long impact_effect_index() { return 0; }
	virtual dword death_effect_group() { return 0; }
	virtual long death_effect_index() { return 0; }
	virtual dword birth_effect_group() { return 0; }
	virtual long birth_effect_index() { return 0; }
	virtual long particle_system_count() { return 0; }
	virtual struct s_effect_particle_system_definition *particle_system_at(word index) { return 0; }
	virtual long marker_name_count() { return 0; }
	virtual long const *marker_names() { return 0; }
	virtual long const *shader_reference() { return 0; }
	virtual void render(s_particle_system_datum *particle_system, s_particle_location_datum *particle_location,
		long stage, long pass) {}
	/* Returns true to request the hit material's first sound and effect variants
	   for responses that add a material tag. */
	virtual bool uses_first_material_variant() { return false; }
	virtual bool dies_at_rest() { return false; }
	virtual bool dies_on_surface() { return false; }
	virtual bool dies_on_fog_plane() { return false; }
	/* Returns true if flag12 is set in the particle or particle model tag.
	   No caller asks for this flag, so its purpose is unknown. */
	virtual bool has_flag12() { return false; }
	virtual bool uses_light_color() { return false; }
	virtual bool uses_surface_color() { return false; }
	virtual real maximum_size() { return 0.0f; }
	virtual void initialize(long tag_index) {}
};

class c_particle_interface;
class c_particle_model_interface;

extern c_particle_interface g_particle_tag_interface;
extern c_particle_model_interface g_particle_model_tag_interface;

extern s_record_pool *g_effects;
extern s_record_pool *g_effect_locations;
extern s_record_pool *g_particle_system_pool;
extern s_record_pool *g_particle_pool;
extern s_record_pool *g_particle_emitter_pool;
extern s_record_pool *g_particle_location_pool;

/* The low 16 bits select a record of the given type in the pool. */
#define DATUM(array, type, index) ((type *)((array)->data) + ((index) & k_record_pool_index_mask))

/* The low 16 bits select the tag whose definition is read as type. */
#define TAG_GET(type, index) ((type *)g_tag_instances[(index) & k_tag_index_mask].bytes)

/* The group code of a tag. The low 16 bits of the index are signed here, unlike in TAG_GET. */
#define TAG_GROUP(index) (g_tag_instances[(short)(index)].group_tag)

/* Returns the live record or null for NONE or a stale index. The high 16 bits must match
   the salt, which distinguishes successive occupants of the slot. A free slot has salt zero. */
static inline byte *record_pool_lookup_checked(s_record_pool *data, long datum_index)
{
	byte *result = 0;

	if (datum_index != NONE)
	{
		long index = datum_index & k_record_pool_index_mask;

		if (index < data->high_water_index)
		{
			byte *datum = data->data + data->size * index;

			if (((s_record_pool_slot *)datum)->salt != 0 &&
				((s_record_pool_slot *)datum)->salt == (datum_index >> k_record_pool_salt_shift))
				result = datum;
		}
	}
	return result;
}

/* Marks the pool valid and releases all records. Kept inline to match the original's code. */
static inline void data_make_valid_inlined(s_record_pool *data)
{
	data->valid = true;
	record_pool_release_all(data);
}

/* Empties all four particle pools and marks them valid. */
static inline void particle_pools_reset(void)
{
	data_make_valid_inlined(g_particle_system_pool);
	data_make_valid_inlined(g_particle_pool);
	data_make_valid_inlined(g_particle_emitter_pool);
	data_make_valid_inlined(g_particle_location_pool);
}

/* Marks all four particle pools invalid and leaves their data intact. */
static inline void particle_pools_invalidate(void)
{
	g_particle_location_pool->valid = false;
	g_particle_emitter_pool->valid = false;
	g_particle_pool->valid = false;
	g_particle_system_pool->valid = false;
}

/* Selects the shared sprite or model interface and points it at this tag. Returns null for other groups.
   particle_get_tag_interface makes the same choice out of line. */
inline c_particle_tag_interface *particle_object_for_tag(long tag_index)
{
	c_particle_tag_interface *result = 0;

	/* Only the common view of the virtual methods is defined here. */
	switch (TAG_GROUP(tag_index))
	{
	case _tag_code_particle:
		result = (c_particle_tag_interface *)&g_particle_tag_interface;
		break;
	case _tag_code_particle_model:
		result = (c_particle_tag_interface *)&g_particle_model_tag_interface;
		break;
	}
	if (result)
		result->initialize(tag_index);
	return result;
}

/* Allocates the system, location, emitter and particle pools in game state memory. */
void particle_allocate_pools(void);

/* Updates particle systems whose stored level section differs from the one now loaded.
   Uses the first emitter location to find the leaf and cluster in the new section.
   Sets both to NONE if there is no location or no section is loaded. Children inherit the result. */
void particle_systems_update_locations(void);

/* Releases the system, its locations and all descendants. The caller must unlink the system first.
   If the system belongs to an effect and its definition comes from an effect tag,
   this also clears its slot on the owning effect. */
void __stdcall particle_system_destroy_tree(long particle_system_index);

/* particle_system_unlink removes a system from the list whose first and last indices the caller supplies,
   and particle_system_link appends it to that list. */
void particle_system_unlink(s_particle_system_datum *particle_system, long *first_index, long *last_index);
void particle_system_link(s_particle_system_datum *particle_system, long *first_index, long *last_index);

/* Returns the new system's index or NONE for a disabled definition, a missing or unsupported particle tag,
   no emitters, a full effect table or an exhausted pool. source_tag_index names the tag containing the
   definition. Any system with an effect needs a free slot, but only an effect tag uses one. */
long particle_system_create(struct s_effect_particle_system_definition *definition, long effect_index,
	long source_tag_index, short definition_index, long event_index);

/* Emits at the next location and advances spawn. NONE requests a new location.
   Failed location allocation records the request but emits nothing. Emitter exhaustion keeps earlier emissions.
   for_first_person bypasses distance fading for weapon markers in world or view coordinates. */
void particle_system_emit_at_transform(s_particle_system_datum *particle_system, s_particle_system_spawn *spawn,
	transform4x3f const *matrix, bool for_first_person);

/* Immediately detaches and deletes a live effect, including its locations and particle systems. */
void effect_release(long effect_index);

/* Attaches an effect and returns its index or NONE if creation or the first update leaves no effect.
   Up and down start at the object's world position and follow node zero. Other names can use model
   or first-person weapon markers. Owner, tint and direction are optional. */
long effect_start_at_object_position(long tag_index, s_effect_owner const *owner, long object_index,
	real scale_a, real scale_b, point3f const *tint_color, vector3f const *direction);

/* Attaches the same effect with the object index first. Returns its index or NONE if no effect remains.
   Owner, tint and direction are optional. */
inline long effect_start_at_object_position(long object_index, s_effect_owner const *owner, real scale_a,
	long tag_index, real scale_b, point3f const *tint_color, vector3f const *direction)
{
	return effect_start_at_object_position(tag_index, owner, object_index, scale_a, scale_b, tint_color, direction);
}

#endif
