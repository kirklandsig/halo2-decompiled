/* An impact stands for a group of nearby physics contacts, so that they can share sounds and effects.
   A joint or a vehicle's friction point can have an impact too. This file declares the contact that finds
   or creates an impact, the record of an impact and the functions that create, match, update and delete impacts.
   Contacts supply the bodies, materials and contact geometry that the game uses to group impacts
   and choose their sounds and effects. A physics component holds the bodies of one object.
   Start at s_impact and impacts_update. */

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

/* Names one entry of a physics model. The type selects a block of the model and the index an entry in it.
   Some keys name a shape, such as a sphere or box, others a joint. The two number their types separately, so the
   place of a key tells which it is. In an impact it names a joint. */
struct s_physics_model_element_key
{
	short type;
	short index;
};

/* A physics model's array of shapes, joints or shape data. The block kind sets the element size. */
struct s_physics_model_block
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
	bool from_contact_creation; /* Set only when the physics library first adds the contact. */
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
	s_physics_model_element_key joint; /* Both parts are NONE for ordinary contacts and friction points. */
};

/* The number of impacts that can exist at once, and of the component lists that hold them. */
#define k_maximum_impacts 0x20

/* How the two sides of an impact move against each other. */
enum e_impact_type
{
	_impact_hit = 0,
	_impact_quiet = 1, /* Initial type and the result when the impact qualifies for no other motion type. */
	_impact_rolling = 2,
	_impact_sliding = 3
};

// One impact with its sounds and effects. It stands for a group of nearby contacts, a joint, a vehicle's
// friction point or the sound that several friction points share.
// Playback can lag behind the contact. The type field records the current motion.
// playback_mode records the mode for continuous sounds or effects, or NONE. pending_type keeps the
// last requested mode even after the change takes effect or playback stops.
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
	char sort_index; // Slot in g_impacts_by_priority, or NONE
	// A larger value makes the impact easier to drop. It is the capped squared distance to the nearest camera before
	// merging, times 1.5 while the impact has a loop or effect.
	real priority;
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
	// Spaces out hits. Counts up to 126 updates from the last attempt to play one, even if no tag was found for it.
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
	point3f local_position_a; // The position in the coordinates of A's body, to follow its motion. Then the same for B
	point3f local_position_b;
	real peak_speed_squared;
	char peak_speed_age_ticks;
	char continuous_ticks;
	byte unknown92[2];
	long last_impulse_time;
	real last_impulse_scale;
	s_physics_model_element_key joint; // Both parts are NONE for ordinary contacts and friction points.
};

CHECK_SIZE(s_impact, 0xa0);
CHECK_OFFSET(s_impact, priority, 0x4);
CHECK_OFFSET(s_impact, type, 0xc);
CHECK_OFFSET(s_impact, reference_count, 0x8);
CHECK_OFFSET(s_impact, friction_point_index, 0xd);
CHECK_OFFSET(s_impact, material_a, 0x2c);

struct s_impact_sound_location;
struct s_impact_component_iterator;

/* Last slot of the priority order, or NONE. When only the global pool is full, this slot supplies the impact
   to consider dropping unless that impact was deleted. */
extern long g_impact_lowest_sorted_position;
/* The distance within which physics bodies count as touching, in world units. */
extern real g_physlib_contact_margin;

/* A test whether a character's capsule fits takes the contact margin and this extra clearance off its radius,
   in world units. The radius never drops below the margin within which bodies count as touching. */
#define k_capsule_clearance 0.001f
/* The scan of the physics components for contacts without an impact. Each update goes on where the last one stopped. */
extern s_impact_component_iterator g_impact_component_iterator;

/* Fills in the description of a contact and clears its sound sharing. A null joint sets both parts of the key to
   NONE. */
void impact_data_set(
	s_impact_data *impact_data, bool from_contact_creation, long component_a, long rigid_body_index_a,
	c_surface_material_index material_a, long component_b, long rigid_body_index_b,
	c_surface_material_index material_b, point3f const *position, vector3f const *normal,
	long friction_point_index, s_physics_model_element_key const *joint);

/* Returns the joint block and writes its stride in bytes. The caller checks the index.
   Types 0 through 5 are hinge, limited hinge, ragdoll, spring, ball and socket and prismatic. */
s_physics_model_block *physics_model_constraint_block_get(
	byte *physics_model, s_physics_model_element_key const *key, long *element_size);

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
   Both must have the same sound sharing setting and the same materials in either order.
   Unshared contacts also need the same component pair in either order, the same friction
   point and the same joint type, or no joint on either side. The joint index is ignored.
   With check_position, the distance must be under half a world unit, or under four
   with a normal dot product above about 0.525.
   Callers can also test the impacts of the contact's component B. A match there stops them from
   creating a new impact, but they do not attach the contact to the impact they found. */
bool __fastcall impact_matches_data(s_impact *impact, s_impact_data const *contact, bool check_position);

/* Drops one reference. Before the count reaches zero, a run of hits gets
   a chance to play its strongest impulse even if it lasts only one tick. */
void __fastcall impact_release(long impact_index, s_impact *impact);

/* Unlinks and frees the impact after requesting loop stops and pausing or finishing effects.
   Releasing the last reference can still play a hit. */
void __fastcall impact_delete(long impact_index);

/* Returns a new impact index with the given motion type and no references. The pool has to have room:
   callers first need a true result from physlib_component_impact_make_room. The impact uses the smaller
   sound size, or component A's size for level hits. The caller links it to A and adds the contact
   reference. */
long __fastcall impact_new(s_impact_data const *contact, long initial_type);

/* Tries to bind unassigned joints to impacts. The component must use its physics model
   and have an active rigid body. Each live joint needs a valid definition.
   The link between two nodes or between a node and the world supplies both materials.
   A joint without a link is skipped, and so is one whose entry in the link has bit 1 set to suppress impacts. */
void __fastcall impact_bind_joints(long component_index);

/* Assigns contacts and joints, updates impacts, merges nearby contacts and ranks the survivors.
   Impacts can linger for up to 0.2 seconds without references or an active body on component A. */
void __fastcall impacts_update(void);

/* Positions a looping sound and writes a volume scale from 0 to 1. Shared sounds follow a vehicle
   marker or the vehicle. Other loops use the impact point. While the impact has references,
   they use the main body's center of mass if component A has that body and a maximum body level of 3 or less.
   The physics model gives each body a level, a number that also helps to choose the collision layer of a crate. */
void __fastcall impact_sound_location_get(
	s_impact const *impact, s_impact_sound_location *source_location, real *scale);

#endif
