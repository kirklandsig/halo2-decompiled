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

#endif
