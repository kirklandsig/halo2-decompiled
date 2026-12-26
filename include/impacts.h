/* Physics contacts supply the bodies, materials and contact geometry that the game
   uses to group impacts and choose their sounds and effects. */

#ifndef IMPACTS_H
#define IMPACTS_H

#include "base_definitions.h"
#include "real_math_types.h"

/* A 16-bit index selects a global material. NONE means no material is set. */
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
   The same pair can identify a shape such as a sphere or box, or a joint. */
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
   Friction points with the same materials can share a sound. */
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

struct s_impact;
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

/* A biped can contribute to an impact only while it uses its physics model. */
bool __fastcall impact_components_valid(long component_a, long component_b);

/* Copies a vehicle contact, clears its impulse and records slip above the sliding threshold.
   Braking or locking affects which continuous sound can play. */
void __fastcall impact_set_contact(
	s_impact *impact, s_impact_data const *contact, vector3f const *slip_direction,
	real excess_slip_speed, bool braking_or_locked);

/* A shared sound follows the vehicle as a whole. At rest it uses the vehicle's forward direction. */
void __fastcall impact_set_contact_from_component(s_impact *impact);

/* Requires valid contact components, the same sound sharing setting and the same materials in either
   order. Unshared contacts also need the same component pair in either order, friction point and shape
   type. The shape index is ignored. With check_position, the distance must be under half a world unit,
   or under four with a normal dot product above about 0.525. */
bool __fastcall impact_matches_data(s_impact *impact, s_impact_data const *contact, bool check_position);

/* Drops one reference. On the last one, gives a one-tick peak a chance to play before the count reaches zero. */
void __fastcall impact_release(long impact_index, s_impact *impact);

/* Stops sounds and effects, unlinks the impact from its contacts and component, and frees its record. */
void __fastcall impact_delete(long impact_index);

/* Returns a new impact index with the given motion type and no references. Uses the smaller sound size,
   or component A's size for level hits. The caller links it to A and adds the contact reference. */
long __fastcall impact_new(s_impact_data const *contact, long initial_type);

/* For an active physics model, binds unassigned joints to impacts. The link between the nodes supplies
   both materials. Bit 1 in the joint entry suppresses the impact. */
void __fastcall impact_bind_shape_contacts(long component_index);

/* Updates active impacts, merges nearby contacts and ranks the survivors. Inactive impacts can linger for
   up to 0.2 seconds after losing their last contact or going to sleep. */
void __fastcall impacts_update(void);

/* Shared vehicle sounds follow a marker or the vehicle's position. Other loops start at the impact point
   and may follow component A's center of mass while referenced. Writes a sound scale between 0 and 1. */
void __fastcall impact_sound_location_get(
	s_impact const *impact, s_impact_sound_location *source_location, real *scale);

#endif
