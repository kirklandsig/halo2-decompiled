/* Physics contacts supply the bodies, materials and contact geometry that the game
   uses to group impacts and choose their sounds and effects. */

#ifndef IMPACTS_H
#define IMPACTS_H

#include "base_definitions.h"
#include "real_math_types.h"
#include "layout_checks.h"

/* A 16-bit index selects a global material. NONE means no material is set.
   Particle births use c_particle_surface_material for implicit conversion from a short. */
class c_surface_material_index
{
public:
	c_surface_material_index() : m_index(NONE) {}
	explicit c_surface_material_index(short index) : m_index(index) {}

	bool operator==(c_surface_material_index other) const
	{
		return m_index == other.m_index;
	}

	short m_index;
};

/* The type selects a block in the physics model and the index selects an entry.
   The same pair can identify a shape such as a sphere or box, or a joint.
   In an impact the key identifies a joint. Ordinary contacts and vehicle
   friction points set both parts to NONE. */
struct s_physics_model_shape_key
{
	short type;
	short index;
};

/* A physics model's array of shapes, joints or materials. The block kind determines the element size. */
struct s_impact_tag_block
{
	long count;
	byte *address;
};

/* A contact supplied by physics or a vehicle to find or create an impact.
   A friction point is a vehicle's ground contact, such as a wheel.
   Each point can have its own effect. Points with the same pair of materials
   can share a sound that follows the vehicle. */
struct s_impact_data
{
	bool from_contact_creation; /* Set only when Havok first adds the contact. */
	byte unknown01[3];
	long component_a;
	long rigid_body_index_a;
	c_surface_material_index material_a;
	byte unknown0e[2];
	long component_b; /* NONE for the level. */
	long rigid_body_index_b;
	c_surface_material_index material_b;
	byte unknown1a[2];
	point3f position;
	vector3f normal;
	long friction_point_index; /* NONE for ordinary contacts and joints. */
	bool is_shared_sound;
	byte unknown39;
	s_physics_model_shape_key shape;
};

enum e_impact_type
{
	_impact_hit = 0,
	_impact_quiet = 1,
	_impact_rolling = 2,
	_impact_sliding = 3
};

// Playback can lag behind the contact. The type field records the current motion.
// playback_mode records the mode in use. pending_type records the last requested
// change between modes and keeps its value after the change takes effect.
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
	char friction_point_index; /* NONE for ordinary contacts and joints. */
	bool is_shared_sound;
	byte is_braking_or_locked;
	char impulse_ticks; // Stays at one after the first hit until the run ends or playback resets it.
	bool has_pending_impulse;
	byte unknown12[2];
	real peak_impulse_strength;
	real pending_impulse_strength;
	char impulse_age_ticks; // Playback resets this to zero. It counts up to 126 playback updates to space out hits.
	char playback_mode;
	char active_type_ticks;
	char pending_type;
	char pending_type_ticks;
	byte unknown21[3];
	long component_a;
	long component_b;
	c_surface_material_index material_a;
	c_surface_material_index material_b;
	// For sounds and effects, a holds the primary response and b holds the
	// response from the material that was hit. Either component can supply that material.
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
CHECK_OFFSET(s_impact, priority, 0x4);
CHECK_OFFSET(s_impact, type, 0xc);
CHECK_OFFSET(s_impact, reference_count, 0x8);
CHECK_OFFSET(s_impact, friction_point_index, 0xd);
CHECK_OFFSET(s_impact, material_a, 0x2c);
struct s_impact_sound_location;
struct s_impact_component_iterator;

extern long g_impact_lowest_sorted_position; /* Last slot to check, or NONE. */
extern real g_havok_contact_margin; /* Distance along the normal in world units. */
/* Resumes assigning contacts across updates. */
extern s_impact_component_iterator g_impact_component_iterator;

/* Copies the contact and clears sound sharing. A null shape sets both parts of the key to NONE. */
void impact_data_set(
	s_impact_data *impact_data, bool from_contact_creation, long component_a, long rigid_body_index_a,
	c_surface_material_index material_a, long component_b, long rigid_body_index_b,
	c_surface_material_index material_b, point3f const *position, vector3f const *normal,
	long friction_point_index, s_physics_model_shape_key const *shape);

/* Returns the block for the given joint type and writes its stride in bytes. The caller checks the index. */
s_impact_tag_block *physics_model_constraint_block_get(
	byte *physics_model, s_physics_model_shape_key const *key, long *element_size);

/* Allocates the pools for impacts and component lists. A component gets its list with its first impact. */
void __fastcall impacts_initialize(void);
void __fastcall impacts_dispose(void);

/* Returns the impact index in the last priority slot, or NONE if the slot or list is empty.
   An empty slot moves the cursor past trailing holes for the next call. */
long __fastcall impacts_last_sorted(void);

/* Returns the squared distance to the nearest local camera, capped at the square of 5,000 world units.
   With no local player it returns the cap. All four motion types (hit, quiet, rolling and sliding)
   use the same calculation. */
real __fastcall impact_distance_squared_to_nearest_player(point3f const *point, long type);

/* Returns true if every biped in the contact uses its physics model.
   Other object types pass this test. The level has no component and also passes. */
bool __fastcall impact_components_valid(long component_a, long component_b);

/* Copies a vehicle contact, clears its impulse and records slip above the sliding threshold.
   Braking or locking affects which continuous sound can play. */
void __fastcall impact_set_contact(
	s_impact *impact, s_impact_data const *contact, vector3f const *slip_direction,
	real excess_slip_speed, bool braking_or_locked);

/* Places the impact of a shared sound, which follows the vehicle as a whole. At rest it uses the
   vehicle's forward direction. */
void __fastcall impact_set_contact_from_component(s_impact *impact);

/* Returns true if the contact matches the impact and its components are valid.
   A match on the other component can prevent a new impact without attaching the contact.
   Both must have the same sound sharing setting and the same materials in either order.
   Unshared contacts also need the same component pair in either order, the same friction
   point and the same shape type. The shape index is ignored.
   With check_position, the distance must be under half a world unit, or under four
   with a normal dot product above about 0.525. */
bool __fastcall impact_matches_data(s_impact *impact, s_impact_data const *contact, bool check_position);

/* Drops one reference. Before the count reaches zero, a run of hits gets
   a chance to play its strongest impulse even if it lasts only one tick. */
void __fastcall impact_release(long impact_index, s_impact *impact);

/* Stops sounds and effects, unlinks the impact from its contacts and component, and frees its record. */
void __fastcall impact_delete(long impact_index);

/* Returns a new impact index with the given motion type and no references. The pool has to have room:
   callers first need a true result from havok_component_impact_make_room. The impact uses the smaller
   sound size, or component A's size for level hits. The caller links it to A and adds the contact
   reference. */
long __fastcall impact_new(s_impact_data const *contact, long initial_type);

/* Bind unassigned joints to impacts. The component must use its physics model
   and have at least one active rigid body. The link between the nodes supplies
   both materials. Bit 1 in the joint entry suppresses the impact. */
void __fastcall impact_bind_shape_contacts(long component_index);

/* Updates active impacts, merges nearby contacts and ranks the survivors. Inactive impacts can linger for
   up to 0.2 seconds after losing their last contact or going to sleep. */
void __fastcall impacts_update(void);

/* Tells a looping sound where to play and how loud. Shared vehicle sounds follow a marker or the
   vehicle's position. Other loops start at the impact point and may follow component A's center of mass
   while referenced. Writes a sound scale between 0 and 1. */
void __fastcall impact_sound_location_get(
	s_impact const *impact, s_impact_sound_location *source_location, real *scale);

#endif
