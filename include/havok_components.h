/* A physics component links a game object to its rigid bodies, joints and contacts in Havok.
   The game uses these parts of the bodies, motions and physics world to run the simulation. */

#ifndef HAVOK_COMPONENTS_H
#define HAVOK_COMPONENTS_H

#include "base_definitions.h"
#include "globals.h"
#include <xmmintrin.h>

class s_havok_property_word
{
public:
	s_havok_property_word() {}
	s_havok_property_word(long value) : m_data(value) {}

	long m_data;
};

struct s_havok_entity_property
{
	dword m_key;
	s_havok_property_word m_value;
};

/* The top bit of the capacity is set when the array does not own its storage. */
struct s_havok_array
{
	void *data;
	long size;
	dword capacity_and_flags;
};

class hkEntity
{
public:
	s_havok_property_word entity_property_erase(dword key);
	void entity_property_put(dword key, s_havok_property_word value);

	byte unknown00[0x30];
	s_havok_entity_property *m_properties;
	long m_property_count;
	dword m_property_capacity;
};

/* Returns zero if the entity lacks the property. */
inline long havok_entity_property_get(hkEntity const *entity, dword key)
{
	long i;

	for (i = 0; i < entity->m_property_count; i++)
	{
		if (entity->m_properties[i].m_key == key)
		{
			return entity->m_properties[i].m_value.m_data;
		}
	}
	return 0;
}

/* The four components share a 16-byte aligned vector. */
struct hkVector4
{
	__m128 m_quad;

	void operator=(hkVector4 const &v) { m_quad = v.m_quad; }
	real const &operator()(long i) const { return m_quad.m128_f32[i]; }
	real &operator()(long i) { return m_quad.m128_f32[i]; }

	/* Each component is stored through the element accessor to match the original's code. */
	void set(real x, real y, real z, real w = 0.0f)
	{
		(*this)(0) = x;
		(*this)(1) = y;
		(*this)(2) = z;
		(*this)(3) = w;
	}
};

struct hkRotation
{
	hkVector4 m_col0;
	hkVector4 m_col1;
	hkVector4 m_col2;
};

struct hkTransform
{
	void set(hkTransform const &t)
	{
		m_rotation.m_col0 = t.m_rotation.m_col0;
		m_rotation.m_col1 = t.m_rotation.m_col1;
		m_rotation.m_col2 = t.m_rotation.m_col2;
		m_translation = t.m_translation;
	}

	/* Multiplies this transform on the right by b. */
	void transform_compose_in_place(hkTransform const &b);
	void transform_set_to_inverse(hkTransform const &t);

	hkRotation const &rotation_part() const { return m_rotation; }

	hkRotation m_rotation;
	hkVector4 m_translation;
};

/* The library returns this boolean through a hidden pointer. */
class hkBool
{
public:
	hkBool() {}

	char m_bool;
};

/* The motion of a rigid body: its inverse mass, velocities and transform, and the functions the game calls.
   The other slots have numbers only. kind_code gives 6 for a keyframed motion and 7 for a fixed one. */
class c_havok_body_motion_state
{
public:
	virtual void slot00(void) {}
	virtual void slot01(void) {}
	virtual void slot02(void) {}
	virtual void slot03(void) {}
	virtual void slot04(void) {}
	virtual void slot05(void) {}
	virtual long kind_code(void) const { return 0; }
	virtual void slot07(void) {}
	virtual void slot08(void) {}
	virtual void getInertiaWorld(hkRotation &inertia) const {}
	virtual void slot0a(void) {}
	virtual void slot0b(void) {}
	virtual void slot0c(void) {}
	virtual void slot0d(void) {}
	virtual void slot0e(void) {}
	virtual void slot0f(void) {}
	virtual void slot10(void) {}
	virtual void slot11(void) {}
	virtual void slot12(void) {}
	virtual void pose_write(hkTransform const &transform) {}
	virtual void setLinearVelocity(hkVector4 const &velocity) {}
	virtual void setAngularVelocity(hkVector4 const &velocity) {}
	virtual void getPointVelocity(hkVector4 const &point, hkVector4 &velocity) const {}
	virtual void slot17(void) {}
	virtual void applyPointImpulse(hkVector4 const &impulse, hkVector4 const &point) {}
	virtual void slot19(void) {}
	virtual void slot1a(void) {}
	virtual void slot1b(void) {}
	virtual void applyLinearImpulse(hkVector4 const &impulse) {}

	/* Returns zero for zero inverse mass. */
	real getMass(void) const
	{
		real mass_inverse = ((real const *)&m_inertia_and_mass_inverse)[3];

		if (mass_inverse == 0.0f)
		{
			return 0.0f;
		}
		return 1.0f / mass_inverse;
	}

	/* The padding after the virtual table pointer brings the next field to offset 0x10. */
	byte unknown10[0x20 - 0x10];
	hkVector4 m_inertia_and_mass_inverse;
	byte unknown30[0x40 - 0x30];
	hkVector4 m_linear_velocity;
	hkVector4 m_angular_velocity;
	byte unknown60[0x80 - 0x60];
	hkTransform m_transform;
};

class c_havok_body_group;

class hkRigidBody
{
public:
	void pose_write(hkTransform const &transform);
	hkBool body_is_simulating(void) const;
	void activate(void);
	inline void motion_transform_set(hkTransform const &transform);

	byte unknown00[0x8];
	void *m_world;
	byte unknown0c[0x3c - 0xc];
	c_havok_body_motion_state *m_motion;
	bool m_fixed;
	byte unknown41[3];
	c_havok_body_group *m_simulation_island;
};

class c_havok_entity_observer;

class c_physics_body_island_view
{
public:
	void entity_observer_detach(c_havok_entity_observer *listener);
	void activate(void);

	byte unknown00[0x44];
	struct s_havok_motion_type_view
	{
		byte unknown00[0x40];
		long m_type;
	} *m_motion;
};

class c_havok_body_group
{
public:
	byte unknown00[0x3c];
	hkEntity **m_entities;
	long m_entity_count;
};

class hkWorld
{
public:
	hkBool entity_world_remove(hkEntity *entity);
	hkEntity *entity_world_insert(hkEntity *entity);
	void world_island_discard(c_havok_body_group *island);

	byte unknown00[8];
	c_havok_body_group **m_islands;
	long m_island_count;
};

/* havok_flag marks objects counted in g_havok_object_count. */
struct s_havok_object
{
	byte unknown000[0xb4];
	long havok_component_index;
	byte unknown0b8[0xc0 - 0xb8];
	word havok_flag : 1;
	word unknownc0 : 15;
};

struct s_havok_object_header
{
	byte unknown00[8];
	s_havok_object *object;
};

inline s_havok_object *havok_object_get(long object_index)
{
	return ((s_havok_object_header *)g_object_headers->data)[object_index & 0xffff].object;
}

/* Counts the object in g_havok_object_count only once. */
void havok_object_count(long object_index);

/* havok_component_rigid_body_state_update copies the body's position and velocities here.
   Bit 0 of flags allows contacts to create impacts. */
struct s_havok_component_rigid_body
{
	point3f position;
	vector3f linear_velocity;
	vector3f angular_velocity;
	byte unknown24[0x30 - 0x24];
	/* havok_body_update_surface_velocity combines the velocities of up to three surface materials. */
	hkVector4 conveyor_motion;
	hkRigidBody *rigid_body;
	/* Mode 0 means no moving surface. Mode 2 requires another contact on a nonmoving surface
	   whose normal has a dot product above 0.25 with the mean moving surface normal.
	   Moving surfaces without such support give mode 1. */
	byte surface_velocity_mode;
	byte flags;
	byte unknown46[0x48 - 0x46];
	/* Each entry indexes a rigid body in the physics model. A character has a single entry of -1. */
	char *nodes;
	long node_count;
	byte unknown50[0x60 - 0x50];
};

/* The constraint identifies the two bodies it joins. */
struct s_havok_contact_entities
{
	byte unknown00[0xc];
	hkEntity *entity_a;
	hkEntity *entity_b;
};

/* A joint between two bodies: its type (0 hinge, 1 hinge with limits, 2 ragdoll joint, 3 spring, 4 ball and
   socket, 5 slider), its index among the physics model's joints of that type, and the library's
   constraint. */
struct s_havok_component_element0c
{
	short constraint_type;
	short definition_index;
	long impact_index;
	s_havok_contact_entities *contact;
};

/* A contact of a body of the component with another body, its impact (src/impacts.cpp) and the rigid bodies
   on both sides. Bit 0x20 of surface_flags marks a surface that moves what lies on it. */
struct s_havok_component_element48
{
	byte id_and_shape_key[0x8];
	long impact_index;
	byte unknown0c[0x10 - 0xc];
	short material_a;
	short material_b;
	/* This is NONE if the other body has no component. */
	long component_b;
	long object_index_b;
	point3f position;
	vector3f normal;
	byte unknown34[0x38 - 0x34];
	real impulse;
	byte unknown3c[0x44 - 0x3c];
	byte surface_flags;
	char rigid_body_index_a;
	char rigid_body_index_b;
	byte unknown47;
};

struct s_havok_component_element08
{
	byte unknown[0x8];
};

/* The arrays of a component. The function of the allocator that takes memory back is named allocate here; it
   gets the block, its size and its category. */
struct s_havok_array60
{
	s_havok_component_rigid_body *data;
	long size;
	long capacity_and_flags;

	s_havok_component_rigid_body const &operator[](long i) const { return data[i]; }

	~s_havok_array60()
	{
		if (!(capacity_and_flags & 0x80000000))
		{
			g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_component_rigid_body), 0x12);
		}
	}
};

struct s_havok_array0c
{
	s_havok_component_element0c *data;
	long size;
	long capacity_and_flags;

	~s_havok_array0c()
	{
		if (!(capacity_and_flags & 0x80000000))
		{
			g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_component_element0c), 0x12);
		}
	}
};

struct s_havok_array48
{
	s_havok_component_element48 *data;
	long size;
	long capacity_and_flags;

	~s_havok_array48()
	{
		if (!(capacity_and_flags & 0x80000000))
		{
			g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_component_element48), 0x12);
		}
	}
};

/* Each entry pairs a phantom volume with an overlapping object. Removal from the world clears
   the count but keeps this array allocated. */
struct s_havok_array08
{
	s_havok_component_element08 *data;
	long size;
	long capacity_and_flags;

	~s_havok_array08()
	{
		if (!(capacity_and_flags & 0x80000000))
		{
			g_havok_memory_allocator->allocate((long)data, (capacity_and_flags & 0x7fffffff) * sizeof(s_havok_component_element08), 0x12);
		}
	}

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->allocate((long)block, sizeof(s_havok_array08), 0x12);
	}

	/* The last element takes the removed one's place. */
	void remove_at(long index)
	{
		size--;
		data[index] = data[size];
	}
};

struct rigid_transform_scaled;

struct s_havok_component
{
	short identifier;
	byte unknown02[2];
	union
	{
		dword flags;
		struct
		{
			dword tracks_contacts : 1;
			dword is_rotation_locked : 1;
			dword ignores_gravity : 1;
			dword flag3 : 1;
			dword flag4 : 1;
			dword is_in_world : 1;
			dword transformed : 1;
			dword flag7 : 1;
			dword is_point_tracked : 1;
			dword is_single_root_body : 1;
			dword is_constrained_to_world : 1;
			dword uses_physics_model : 1;
			dword outside_world_flags : 20;
		};
		struct
		{
			dword : 18;
			/* This bit blocks both the surface velocity supplied by havok_body_update_surface_velocity
			   and the push applied by havok_component_update_contact. */
			dword ignores_surface_velocity : 1;
		};
	};
	long object_index;
	long unknown0c;
	long last_impact_time;
	real recent_impact_speed;
	char main_rigid_body_index;
	char main_body_node_index;
	bool phantom_activity;
	bool phantom_speed_ratio;
	signed char maximum_body_level;
	byte unknown1d[3];
	long impact_list_index;
	byte unknown24[0x30 - 0x24];
	/* When transformed is set, the game applies this transform when reading body poses
	   and its inverse when writing them. */
	hkTransform transform;
	s_havok_array60 rigid_bodies;
	s_havok_array0c constraints;
	s_havok_array48 contacts;
	s_havok_array08 *phantom_overlaps;
	/* For vehicles, rigid_body holds the friction point query volume moved by
	   havok_component_transform_set. The second volume is a box. */
	hkRigidBody *rigid_body;
	long query_bounds_volume;

	~s_havok_component();
	void initialize(long object_index);
	void havok_component_rebuild_node_subtree(long node_index, dword *updated, dword const *restore,
		rigid_transform_scaled *orientations, long unknown);

	bool rigid_body_keyframed(long rigid_body_index);
	void rigid_body_inertia_get(long rigid_body_index, struct matrix3x3 *inertia);
	real rigid_body_mass_get(long rigid_body_index);
	real havok_component_body_radius_get(long rigid_body_index);
	void rigid_body_matrix_get(long rigid_body_index, struct transform4x3f *matrix);
	void rigid_body_linear_velocity_add(long rigid_body_index, vector3f const *velocity);
	void rigid_body_linear_velocity_change(long rigid_body_index, vector3f const *change);
	void rigid_body_transform_set(long rigid_body_index, hkTransform const *transform);
	/* The member form matches the original's code. On success the last parameter receives
	   the signed test count. */
	bool havok_component_adjust_body_height(long rigid_body_index, long a, long b, real rate, long value, long *result);
	bool havok_component_find_clear_position(point3f *clear_position, long rigid_body_index, long collision_layer, point3f const *target,
		vector3f const *offset, struct s_location *location, real minimum_radius, real radius, bool allow_downward,
		point3f const *root_point, long root_object_index);
};

inline s_havok_component *havok_component_get(long component_index)
{
	return &((s_havok_component *)g_havok_components->data)[component_index & 0xffff];
}

inline long havok_component_object_index_get(s_havok_component const *component)
{
	return component->object_index;
}

inline hkRigidBody *havok_component_rigid_body_get(long rigid_body_index, s_havok_component const *component)
{
	return component->rigid_bodies[rigid_body_index].rigid_body;
}

void havok_component_rigid_body_transform_set(long rigid_body_index, s_havok_component *component, hkTransform const *transform);

/* Callers use this member wrapper to match the original's code. */
inline void s_havok_component::rigid_body_transform_set(long rigid_body_index, hkTransform const *transform)
{
	havok_component_rigid_body_transform_set(rigid_body_index, this, transform);
}

inline void havok_component_rigid_body_matrix_get(long rigid_body_index, s_havok_component *component, struct transform4x3f *matrix)
{
	component->rigid_body_matrix_get(rigid_body_index, matrix);
}

inline real havok_component_rigid_body_mass_get(long rigid_body_index, s_havok_component *component)
{
	return component->rigid_body_mass_get(rigid_body_index);
}

inline bool havok_component_rigid_body_keyframed(long rigid_body_index, s_havok_component *component)
{
	return component->rigid_body_keyframed(rigid_body_index);
}

/* Returns NONE if the main body index is outside the body array. */
inline short havok_component_main_rigid_body_index_get(s_havok_component const *component)
{
	short rigid_body_index;

	if (component->main_rigid_body_index >= 0 && component->main_rigid_body_index < component->rigid_bodies.size)
	{
		rigid_body_index = component->main_rigid_body_index;
	}
	else
	{
		rigid_body_index = NONE;
	}
	return rigid_body_index;
}

#include "game_time_step.h"

/* The keys of the properties that the game keeps on a body: the index of its component, its own index in that
   component, and the address of the velocity that a moving surface gives it, 0 for none. */
#define HAVOK_PROPERTY_COMPONENT_INDEX 0x2001
#define HAVOK_PROPERTY_2002 0x2002
#define HAVOK_PROPERTY_2003 0x2003

#endif
