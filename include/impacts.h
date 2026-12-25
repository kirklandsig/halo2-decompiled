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

struct s_impact_tag_block
{
	long count;
	byte *address;
};

/* Component B can be NONE for a hit on the level. The type field gives the index of a vehicle
   friction point or NONE for other contacts. Friction points with the same materials can share
   a sound through is_shared_sound. */
struct s_impact_data
{
	bool unknown00;
	byte unknown01[3];
	long component_a;
	long rigid_body_index_a;
	c_surface_material_index material_a;
	byte unknown0e[2];
	long component_b;
	long rigid_body_index_b;
	c_surface_material_index material_b;
	byte unknown1a[2];
	point3f position;
	vector3f normal;
	long type;
	bool is_shared_sound;
	byte unknown39;
	s_physics_model_shape_key shape;
};

/* unknown08 and unknown14 are the rigid body indices for A and B. A null shape clears
   both parts of the key. Vehicle contacts can request a shared sound after this call. */
void impact_data_set(s_impact_data *data, bool unknown00, long component_a, long unknown08, c_surface_material_index material_a,
	long component_b, long unknown14, c_surface_material_index material_b, point3f const *position, vector3f const *normal,
	long type, s_physics_model_shape_key const *shape);

/* Here the key selects a joint block. The caller uses element_size to locate the joint. */
s_impact_tag_block *physics_model_shape_block_get(byte *physics_model, s_physics_model_shape_key const *key, long *element_size);

struct s_impact;
struct s_impact_sound_location;
struct s_impact_component_iterator;

void __fastcall impacts_initialize(void);
void __fastcall impacts_dispose(void);

/* Returns the last slot as it stood on entry. If it was empty, the scan moves the cursor for the next call
   and this call still returns NONE. */
long __fastcall impacts_last_sorted(void);

/* Priority uses the squared distance to the nearest local camera. The limit is the square of 5,000 world
   units and also applies when there are no local players. */
real __fastcall impact_distance_squared_to_nearest_player(point3f const *point, long type);

/* A biped can contribute to an impact only while it uses its physics model. */
bool __fastcall impact_components_valid(long component_a, long component_b);

void __fastcall impact_set_contact(
	s_impact *impact, s_impact_data const *data, vector3f const *vector, real unknown44, bool unknownf);

/* A shared sound follows the vehicle as a whole. At rest it uses the vehicle's forward direction. */
void __fastcall impact_set_contact_from_component(s_impact *impact);

/* With position checking enabled, contacts closer than half a world unit need no normal test. From there
   to just under four units, their normals must also pass the alignment test. */
bool __fastcall impact_matches_data(s_impact *impact, s_impact_data const *data, bool check_position);

/* The last contact gives a brief impact a chance to play its peak before releasing it. */
void __fastcall impact_release(long impact_index, s_impact *impact);

/* Stops sounds and effects, unlinks the impact from its contacts and component, and frees its record. */
void __fastcall impact_delete(long impact_index);

/* Starts an impact with the smaller of the two sound sizes. The caller links the new record to the first
   component and adds a reference for the contact. */
long __fastcall impact_new(s_impact_data const *data, long type);

/* Links each active component's joints to impacts using the material in the physics model. Bit 1 in the
   material's entry for a joint suppresses its impact. */
void __fastcall impact_bind_shape_contacts(long component_index);

/* Updates active impacts, merges nearby contacts and ranks the survivors. Inactive impacts can linger for
   up to 0.2 seconds after losing their last contact or going to sleep. */
void __fastcall impacts_update(void);

/* Shared vehicle sounds follow a marker or the vehicle's position. Other loops start at the impact point
   and use a body's center of mass when available. The sound level ranges from 0 to 1. */
void __fastcall impact_sound_location_get(
	s_impact const *impact, s_impact_sound_location *source_location, real *scale);

extern long g_impact_lowest_sorted_position;
extern real g_havok_contact_margin;
extern s_impact_component_iterator g_impact_component_iterator;

#endif
