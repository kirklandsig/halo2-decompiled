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

/* A physics model's array of shapes, joints or shape data. The block kind sets the element size. */
struct s_impact_tag_block
{
	long count;
	byte *address;
};

/* A contact supplied by physics or a vehicle to find or create an impact.
   A friction point is a vehicle's ground contact, such as a wheel.
   Each point can have its own effect. Points can share a vehicle sound if their
   materials match in either order. Only exact order matches affect motion and level. */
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

/* The number of impacts that can exist at once, and of the component lists that hold them. */
#define k_maximum_impacts 0x20

enum e_impact_type
{
	_impact_hit = 0,
	_impact_quiet = 1,
	_impact_rolling = 2,
	_impact_sliding = 3
};

// Playback can lag behind the contact. The type field records the current motion.
// playback_mode records the current loop mode or NONE. pending_type keeps the
// last requested loop mode even after the change takes effect or the loop stops.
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
	real priority; // Capped squared camera distance before merging, scaled by 1.5 for loops or effects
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
	char impulse_age_ticks; // To space out hits, this counts up to 126 updates starting with the last playback attempt, even without a tag.
	char playback_mode;
	char active_type_ticks;
	char pending_type;
	char pending_type_ticks;
	byte unknown21[3];
	long component_a;
	long component_b;
	c_surface_material_index material_a;
	c_surface_material_index material_b;
	// For sounds and effects, a holds the primary response and b the hit material's
	// response. Either component can supply the hit material. Liquid replaces it underwater.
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

/* A test whether a character's capsule fits takes the contact margin and this extra clearance off its radius,
   in world units. The radius never drops below the margin within which bodies count as touching. */
#define k_capsule_clearance 0.001f
/* Resumes assigning contacts across updates. */
extern s_impact_component_iterator g_impact_component_iterator;

/* Copies the contact and clears sound sharing. A null shape sets both parts of the key to NONE. */
void impact_data_set(
	s_impact_data *impact_data, bool from_contact_creation, long component_a, long rigid_body_index_a,
	c_surface_material_index material_a, long component_b, long rigid_body_index_b,
	c_surface_material_index material_b, point3f const *position, vector3f const *normal,
	long friction_point_index, s_physics_model_shape_key const *shape);

/* Returns the joint block and writes its stride in bytes. The caller checks the index.
   Types 0 through 5 are hinge, limited hinge, ragdoll, spring, ball and socket and prismatic. */
s_impact_tag_block *physics_model_constraint_block_get(
	byte *physics_model, s_physics_model_shape_key const *key, long *element_size);

/* Allocates the pools for impacts and component lists. A component gets its list with its first impact. */
void __fastcall impacts_initialize(void);
void __fastcall impacts_dispose(void);

/* Returns the impact index in the last priority slot, or NONE if the slot or list is empty.
   An empty slot moves the cursor past trailing holes for the next call. */
long __fastcall impacts_last_sorted(void);

/* Returns the squared distance to the nearest local camera, capped at the square of 5,000 world units.
   With no local player it returns the cap. Otherwise a level section must be loaded.
   All four motion types use the same calculation. */
real __fastcall impact_distance_squared_to_nearest_player(point3f const *point, long type);

/* Returns true if every biped in the contact uses its physics model.
   Other object types pass this test. The level has no component and also passes. */
bool __fastcall impact_components_valid(long component_a, long component_b);

/* Copies the vehicle contact's position and normal and clears the impulse.
   The caller supplies the slip direction and excess speed above the sliding threshold,
   or zero for no excess. Braking or locking rules out rolling. */
void __fastcall impact_set_contact(
	s_impact *impact, s_impact_data const *contact, vector3f const *slip_direction,
	real excess_slip_speed, bool braking_or_locked);

/* Places a shared sound's impact at the vehicle's position. It points along the vehicle's
   velocity or faces forward at speeds below 0.0001 world units per second. */
void __fastcall impact_set_contact_from_component(s_impact *impact);

/* Returns true if the contact matches and its components pass impact_components_valid.
   A match on the other component can prevent creation without attaching the contact.
   Both must have the same sound sharing setting and the same materials in either order.
   Unshared contacts also need the same component pair in either order, the same friction
   point and the same shape type. The shape index is ignored.
   With check_position, the distance must be under half a world unit, or under four
   with a normal dot product above about 0.525. */
bool __fastcall impact_matches_data(s_impact *impact, s_impact_data const *contact, bool check_position);

/* Drops one reference. Before the count reaches zero, a run of hits gets
   a chance to play its strongest impulse even if it lasts only one tick. */
void __fastcall impact_release(long impact_index, s_impact *impact);

/* Unlinks and frees the impact after requesting loop stops and pausing or finishing effects.
   Releasing the last reference can still play a hit. */
void __fastcall impact_delete(long impact_index);

/* Returns a new impact index with the given motion type and no references. The pool has to have room:
   callers first need a true result from havok_component_impact_make_room. The impact uses the smaller
   sound size, or component A's size for level hits. The caller links it to A and adds the contact
   reference. */
long __fastcall impact_new(s_impact_data const *contact, long initial_type);

/* Tries to bind unassigned joints to impacts. The component must use its physics model
   and have an active rigid body. Each live joint needs a valid definition.
   A link supplies both materials. A missing link or bit 1 in the joint entry skips the joint. */
void __fastcall impact_bind_joints(long component_index);

/* Assigns contacts and joints, updates impacts, merges nearby contacts and ranks the survivors.
   Impacts can linger for up to 0.2 seconds without references or an active body on component A. */
void __fastcall impacts_update(void);

/* Positions a looping sound and writes a volume scale from 0 to 1. Shared sounds follow a vehicle
   marker or the vehicle. Other loops use the impact point. While the impact has references,
   they use the main body's center of mass if component A has that body and a maximum body level of 3 or less. */
void __fastcall impact_sound_location_get(
	s_impact const *impact, s_impact_sound_location *source_location, real *scale);

#endif
