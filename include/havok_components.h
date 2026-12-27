/* A physics component links a game object to its rigid bodies, joints and contacts in Havok.
   Start at s_havok_component for one object's arrays and its searches for a clear position.
   The preceding records show how the game reaches each body's motion and its island, the group
   of bodies that wakes and sleeps together. The functions after the record build and move bodies,
   copy their poses to model nodes and maintain joints, contacts and overlaps with phantoms
   (volumes that can push bodies). */

#ifndef HAVOK_COMPONENTS_H
#define HAVOK_COMPONENTS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"
#include "havok_boolean.h"
#include "havok_motion_kinds.h"
#include "havok_referenced_objects.h"
#include "havok_growable_array.h"
#include "game_time_step.h"
#include <xmmintrin.h>

enum
{
	k_havok_component_maximum_count = 0x200,
	k_havok_model_body_inline_count = 4,
	k_havok_contact_key_bytes = 8
};

#define k_contact_listener_offset 4
/* Creature bodies use the same collision layer in both character poses. */
enum { _collision_layer_creature = 0xf };

/* Query filters store the object slot plus one above the collision layer. */
#define k_collision_filter_group_shift 16

/* Masks for s_havok_component::flags. */
#define k_havok_component_tracks_contacts_flag 1
#define k_havok_component_rotation_locked_flag 2
#define k_havok_component_ignores_gravity_flag 4
#define k_havok_component_cleared_on_wake_flag 8
#define k_havok_component_in_world_flag 0x20
#define k_havok_component_point_tracked_bit 8
#define k_havok_component_point_tracked_flag (1 << k_havok_component_point_tracked_bit)
#define k_havok_component_single_root_body_flag 0x200
#define k_havok_component_uses_physics_model_flag 0x800
#define k_havok_component_phantoms_active_bit 13
#define k_havok_component_phantoms_active_flag (1 << k_havok_component_phantoms_active_bit)
#define k_havok_component_has_phantom_flag 0x4000
/* Components with phantoms (0x4000) or using a replacement body (0x100000). */
#define k_havok_component_phantom_or_replacement_mask 0x104000

/* The level tree and its wrapper carry this marker as their user value. */
#define k_havok_bsp_shape_marker 0xcabcabb0

#define k_havok_recent_impact_seconds 0.35f

/* Bit 3 of s_havok_component_contact::surface_flags marks a surface that can break. */
#define k_havok_contact_breakable_surface_flag 8

/* Body properties identify the component and the body within it. A moving surface also supplies
   a velocity pointer, zero when absent. */
#define HAVOK_PROPERTY_COMPONENT_INDEX 0x2001
#define HAVOK_PROPERTY_RIGID_BODY_INDEX 0x2002
#define HAVOK_PROPERTY_SURFACE_VELOCITY_POINTER 0x2003

/* One value in an entity's property list, sometimes an address. */
class s_havok_property_word
{
public:
	s_havok_property_word() {}
	s_havok_property_word(long value) : m_data(value) {}

	long m_data;
};

/* The same pair as s_havok_description_property. Entity lookups use unsigned keys
   and pass the setting by value as an s_havok_property_word. */
struct s_havok_entity_property
{
	dword key;
	s_havok_property_word stored_setting;
};

/* The top bit of the capacity is set when the array does not own its storage. */
struct s_havok_array
{
	void *data;
	long size;
	dword capacity_and_flags;
};

/* An entity is an object in the simulation, such as a rigid body.
   The world retains a queued entity even if it has left its island.
   The property list links the entity back to the game. */
class hkEntity
{
public:
	/* Removes the first match and returns its value, or zero if the key is absent. */
	s_havok_property_word entity_property_erase(dword key);
	/* Appends only if the key is absent. Erase an existing key before replacing its value. */
	void entity_property_put(dword key, s_havok_property_word value);

	byte unknown00[6];
	unsigned short reference_count;
	byte unknown08[0x30 - 8];
	s_havok_entity_property *m_properties;
	long m_property_count;
	dword m_property_capacity;
	byte unknown3c[0x44 - 0x3c];
	void *island;
};
CHECK_OFFSET(hkEntity, reference_count, 0x6);
CHECK_OFFSET(hkEntity, m_properties, 0x30);
CHECK_OFFSET(hkEntity, island, 0x44);

/* Returns the value stored under this key, or zero if the entity lacks the property. */
inline long havok_entity_property_get(hkEntity const *entity, dword key)
{
	long i;

	for (i = 0; i < entity->m_property_count; i++)
	{
		if (entity->m_properties[i].key == key)
		{
			return entity->m_properties[i].stored_setting.m_data;
		}
	}
	return 0;
}

/* The four components share a 16-byte aligned vector. */
struct hkVector4
{
	__m128 m_quad;

	void operator=(hkVector4 const &source) { m_quad = source.m_quad; }
	real const &operator()(long lane) const { return m_quad.m128_f32[lane]; }
	real &operator()(long lane) { return m_quad.m128_f32[lane]; }

	/* Sets all four coordinates, with zero as the default for w.
	   Each component is stored through the element accessor to match the original's code. */
	void set(real x, real y, real z, real w = 0.0f)
	{
		(*this)(0) = x;
		(*this)(1) = y;
		(*this)(2) = z;
		(*this)(3) = w;
	}
};

/* Three column vectors give the directions of the body axes. */
struct hkRotation
{
	hkVector4 m_col0;
	hkVector4 m_col1;
	hkVector4 m_col2;
};
CHECK_SIZE(hkVector4, 0x10);
CHECK_SIZE(hkRotation, 0x30);

/* A rigid pose combines the rotation with a translation in world units. */
struct hkTransform
{
	void set(hkTransform const &source)
	{
		m_rotation.m_col0 = source.m_rotation.m_col0;
		m_rotation.m_col1 = source.m_rotation.m_col1;
		m_rotation.m_col2 = source.m_rotation.m_col2;
		m_translation = source.m_translation;
	}

	/* Multiplies this transform on the right by the supplied transform. */
	void transform_compose_in_place(hkTransform const &right);
	/* Sets this transform to the inverse of the source. The source must be separate because
	   the transpose reads the original columns. */
	void transform_set_to_inverse(hkTransform const &source);

	hkRotation const &rotation_part() const { return m_rotation; }

	hkRotation m_rotation;
	hkVector4 m_translation;
};

/* A rigid body's pose and motion. Keyframed bodies follow a prescribed motion.
   kind_code returns 6 for keyframed motion, which follows a prescribed path, and 7 for fixed motion.
   The game uses the same fields as c_motion_fields in havok_motion_base.h.
   Unused slots follow c_motion_dispatch in havok_motion_base.h and omit the argument types. */
class c_havok_body_motion_state
{
public:
	virtual void unused_destructor_slot(void) {}
	virtual void unused_integrate_slot(void) {}
	virtual void unused_apply_accumulated_slot(void) {}
	virtual void unused_write_state_slot(void) {}
	virtual void unused_read_state_slot(void) {}
	virtual void unused_output_size_slot(void) {}
	virtual long kind_code(void) const { return 0; }
	virtual void unused_set_mass_slot(void) {}
	virtual void unused_set_inverse_mass_slot(void) {}
	virtual void getInertiaLocal(hkRotation &inertia) const {}
	virtual void unused_inertia_in_world_space_slot(void) {}
	virtual void unused_set_inertia_slot(void) {}
	virtual void unused_set_inverse_inertia_slot(void) {}
	virtual void inverse_inertia_local(hkRotation &inertia) const {}
	virtual void unused_inverse_inertia_world_slot(void) {}
	virtual void unused_set_local_centre_slot(void) {}
	virtual void unused_store_position_slot(void) {}
	virtual void unused_set_rotation_slot(void) {}
	virtual void unused_set_position_rotation_slot(void) {}
	virtual void pose_write(hkTransform const &transform) {}
	virtual void setLinearVelocity(hkVector4 const &velocity) {}
	virtual void setAngularVelocity(hkVector4 const &velocity) {}
	virtual void getPointVelocity(hkVector4 const &point, hkVector4 &velocity) const {}
	virtual void unused_push_linear_change_slot(void) {}
	virtual void applyPointImpulse(hkVector4 const &impulse, hkVector4 const &point) {}
	virtual void unused_push_angular_change_slot(void) {}
	virtual void unused_push_at_slot(void) {}
	virtual void unused_add_force_slot(void) {}
	virtual void add_torque(hkVector4 const &added_torque) {}

	/* Returns the reciprocal of the inverse mass, or zero if the inverse mass is zero. */
	real getMass(void) const
	{
		real mass_inverse = inverse_mass;

		if (mass_inverse == 0.0f)
		{
			return 0.0f;
		}
		return 1.0f / mass_inverse;
	}

	/* Alignment puts the first member at 0x10. c_havok_motion_parameter_base also exposes
	   the reference fields, solver offset and sweep radius before it. */
	real inverse_inertia;
	real linear_damping;
	real angular_damping;
	char unknown1c[4];
	union
	{
		// Pose calculations use all four lanes. The scalar view reads the inverse mass separately.
		__m128 m_local_centre_inverse_mass;
		struct
		{
			point3f local_centre;
			real inverse_mass;
		};
	};
	hkVector4 m_rotation; // Orientation quaternion
	hkVector4 m_linear_velocity; // World units per second
	hkVector4 m_angular_velocity; // Radians per second
	hkVector4 m_previous_centre_and_sweep; // Previous world center and angular sweep distance
	point3f m_center_of_mass;
	real m_sweep_fraction;
	hkTransform m_transform;
};

CHECK_OFFSET(c_havok_body_motion_state, inverse_inertia, 0x10);
CHECK_OFFSET(c_havok_body_motion_state, unknown1c, 0x1c);
CHECK_OFFSET(c_havok_body_motion_state, m_local_centre_inverse_mass, 0x20);
CHECK_OFFSET(c_havok_body_motion_state, inverse_mass, 0x2c);
CHECK_OFFSET(c_havok_body_motion_state, m_center_of_mass, 0x70);

class c_havok_body_group;
class hkWorld;
struct s_havok_body_island_activity;

/* A component holds a pointer to each body. Its island determines when the body sleeps. */
class hkRigidBody
{
public:
	/* Returns true if the body's island is awake. A body without an island counts as asleep. */
	hkBool body_is_simulating(void) const;
	/* Cancels pending sleep requests for a body in a world and wakes its island if asleep.
	   A duplicate request can survive if removal moves it into a slot already checked.
	   A fixed island stays asleep, but the body still tries to cancel its sleep requests.
	   A body outside a world does nothing. */
	void activate(void);
	/* Wakes the body and sets its pose unless it is fixed in a world. */
	inline void motion_transform_set(hkTransform const &transform);

	byte unknown00[0x8];
	hkWorld *m_world;
	void *m_collision_shape;
	byte unknown10[0x3c - 0x10];
	c_havok_body_motion_state *m_motion;
	bool m_fixed;
	byte unknown41[3];
	union
	{
		c_havok_body_group *m_simulation_island;
		/* body_is_simulating copies the activity byte directly into hkBool. */
		s_havok_body_island_activity *group;
	};
};
CHECK_OFFSET(hkRigidBody, m_world, 8);
CHECK_OFFSET(hkRigidBody, m_collision_shape, 0xc);
CHECK_OFFSET(hkRigidBody, m_motion, 0x3c);
CHECK_OFFSET(hkRigidBody, m_fixed, 0x40);
CHECK_OFFSET(hkRigidBody, m_simulation_island, 0x44);

class c_havok_entity_observer;

struct s_havok_island_active_flag
{
	bool value;
};

/* The listener and sleep operations on the same rigid body. */
class c_physics_body_island_view
{
public:
	/* Clears the slot of a registered listener. The caller must check membership. */
	void entity_observer_detach(c_havok_entity_observer *listener);
	/* Queues sleep only in a world on an active, nonfixed island. */
	void queue_deactivation(void);

	s_havok_island_active_flag island_active() const;

	byte unknown00[8];
	hkWorld *m_world;
	byte unknown0c[0x44 - 0xc];
	c_havok_body_group *m_simulation_island;
};
CHECK_OFFSET(c_physics_body_island_view, m_world, 8);
CHECK_OFFSET(c_physics_body_island_view, m_simulation_island, 0x44);

/* An island groups entities that the world activates and deactivates together. */
class c_havok_body_group
{
public:
	byte unknown00[0x24];
	long index; /* Position in the active or inactive list, or -1 for the fixed island. */
	byte unknown28;
	bool active;
	byte unknown2a[0x30 - 0x2a];
	bool can_add_pairs_directly;
	byte unknown31[0x34 - 0x31];
	/* Waking clears the float bits of both timers in c_havok_simulation_island. */
	long strict_elapsed_seconds;
	long relaxed_elapsed_seconds;
	hkEntity **m_entities;
	long m_entity_count;
};
CHECK_OFFSET(c_havok_body_group, index, 0x24);
CHECK_OFFSET(c_havok_body_group, active, 0x29);
CHECK_OFFSET(c_havok_body_group, can_add_pairs_directly, 0x30);
CHECK_OFFSET(c_havok_body_group, strict_elapsed_seconds, 0x34);
CHECK_OFFSET(c_havok_body_group, relaxed_elapsed_seconds, 0x38);
CHECK_OFFSET(c_havok_body_group, m_entities, 0x3c);
CHECK_OFFSET(c_havok_body_group, m_entity_count, 0x40);

inline s_havok_island_active_flag c_physics_body_island_view::island_active() const
{
	s_havok_island_active_flag result;
	result.value = m_simulation_island->active;
	return result;
}

HAVOK_GROWABLE_ARRAY(s_havok_simulation_island_list, c_havok_body_group *);
HAVOK_GROWABLE_ARRAY(s_havok_pending_world_objects, void *);
HAVOK_GROWABLE_ARRAY(s_havok_pending_entity_removals, hkEntity *);

/* The game walks the active islands of the simulation world. */
class hkWorld
{
public:
	/* Removes the entity, drops the world's reference and returns true. A locked world queues
	   the removal and returns false. */
	hkBool entity_world_remove(hkEntity *entity);
	/* Assigns an ID and island, enters the broad phase (the search for overlapping boxes)
	   and returns the retained entity. */
	hkEntity *entity_world_insert(hkEntity *entity);
	/* Moves the island to the inactive list before notifying listeners. */
	void havok_world_deactivate_island(c_havok_body_group *island);
	/* Wakes the island and resets both sleep timers. */
	void havok_world_activate_island(c_havok_body_group *island);
	void havok_world_queue_body_deactivation(void *body);
	void havok_world_queue_entity_compaction(void *entity);
	void havok_world_flush_deactivation_requests();
	void havok_world_flush_entity_removals();

	byte unknown00[8];
	union
	{
		s_havok_simulation_island_list active_islands;
		struct
		{
			c_havok_body_group **m_islands;
			long m_island_count;
		};
	};
	s_havok_simulation_island_list inactive_islands;
	byte unknown20[0xf0 - 0x20];
	s_havok_pending_entity_removals pending_removals;
	byte unknownfc[0x108 - 0xfc];
	s_havok_pending_world_objects pending_deactivations;
	s_havok_pending_world_objects pending_compactions;
};
CHECK_OFFSET(hkWorld, active_islands, 8);
CHECK_OFFSET(hkWorld, m_island_count, 0xc);
CHECK_OFFSET(hkWorld, inactive_islands, 0x14);
CHECK_OFFSET(hkWorld, pending_removals, 0xf0);
CHECK_OFFSET(hkWorld, pending_deactivations, 0x108);
CHECK_OFFSET(hkWorld, pending_compactions, 0x114);

/* A node is a moving part of a model. Each node stores the indices of its parent, sibling and child.
   A flag lets its bodies keep their own motion when the other bodies follow the animation. */
struct s_physics_model_node
{
	byte unknown00[4];
	byte flags;
	byte unknown05;
	short parent;
	short sibling;
	short child;
};
CHECK_SIZE(s_physics_model_node, 0xc);
CHECK_OFFSET(s_physics_model_node, parent, 6);

/* havok_flag marks objects counted in g_havok_object_count. */
struct s_havok_object
{
	byte unknown000[0xb4];
	long havok_component_index; // NONE when the object has no component
	byte unknown0b8[0xc0 - 0xb8];
	word havok_flag : 1;
	word unknownc0 : 15;
};

/* Entry in g_object_headers pointing to the object that owns the component. */
struct s_havok_object_header
{
	byte unknown00[8];
	s_havok_object *object;
};

inline s_havok_object *havok_object_get(long object_index)
{
	return ((s_havok_object_header *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
}

/* Counts the object in g_havok_object_count only once. */
void havok_object_count(long object_index);

#define k_havok_rigid_body_records_impacts_flag 1

/* havok_component_rigid_body_state_update copies the body's position and velocities here.
   Bit 0 of flags allows contacts to create impacts. */
struct s_havok_component_rigid_body
{
	point3f position;
	vector3f linear_velocity; // World units per second
	vector3f angular_velocity; // Radians per second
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
	char *model_body_indices;
	long model_body_count;
	dword model_body_capacity_and_flags;
	byte embedded_model_body_indices[k_havok_model_body_inline_count]; // Short lists point here
	byte pad58[8];
};
CHECK_SIZE(s_havok_component_rigid_body, 0x60);
CHECK_OFFSET(s_havok_component_rigid_body, conveyor_motion, 0x30);
CHECK_OFFSET(s_havok_component_rigid_body, surface_velocity_mode, 0x44);
CHECK_OFFSET(s_havok_component_rigid_body, model_body_indices, 0x48);

/* The constraint identifies the two bodies it joins. */
struct s_havok_constraint_entities
{
	byte unknown00[0xc];
	hkEntity *entity_a;
	hkEntity *entity_b;
};

enum e_physics_joint_kind
{
	_physics_joint_hinge = 0,
	_physics_joint_limited_hinge = 1,
	_physics_joint_ragdoll = 2,
	_physics_joint_spring = 3,
	_physics_joint_ball_and_socket = 4,
	_physics_joint_slider = 5
};

/* The component links a Havok constraint to a joint in its physics model. Types 0 through 5 select
   hinge, limited hinge, ragdoll, spring, ball and socket, and slider respectively. */
struct s_havok_component_constraint
{
	short constraint_type; // e_physics_joint_kind
	short definition_index; // Index among the model joints of this type
	long impact_index; // NONE until an impact is linked
	s_havok_constraint_entities *constraint;
};

/* A contact between two rigid bodies and its impact (src/impacts.cpp).
   A is the body of the component that receives the contact. B is the other body.
   Havok can list either body first. The stored normal reverses when Havok lists A second.
   Restitution determines how much the bodies bounce apart on contact.
   Bit 0x20 of surface_flags marks a surface that moves what lies on it. */
struct s_havok_component_contact
{
	union
	{
		byte id_and_shape_key[k_havok_contact_key_bytes];
		struct
		{
			word contact_id;
			byte unknown02[2];
			dword shape_key; // NONE uses the supplied object index directly
		};
	};
	long impact_index; // NONE until an impact is linked
	long surface_index; // NONE for a contact without a collision surface
	short material_a;
	short material_b;
	/* The other body's component property. NONE marks a body without a component. A missing property gives zero. */
	long component_b;
	long object_index_b;
	point3f position;
	vector3f normal;
	real separation; // Signed distance between surfaces in world units
	real impulse; // Absolute solver impulse divided by the body mass, with a minimum divisor of one
	real friction;
	union
	{
		real restitution;
		long restitution_bits; // Copied to the solver without a floating-point conversion
	};
	byte surface_flags;
	union
	{
		char rigid_body_index_a;
		signed char signed_rigid_body_index_a;
	};
	union
	{
		char rigid_body_index_b;
		signed char signed_rigid_body_index_b;
	};
	byte unknown47;
};
CHECK_SIZE(s_havok_component_contact, 0x48);
CHECK_OFFSET(s_havok_component_contact, shape_key, 4);
CHECK_OFFSET(s_havok_component_contact, surface_index, 0xc);
CHECK_OFFSET(s_havok_component_contact, component_b, 0x14);
CHECK_OFFSET(s_havok_component_contact, object_index_b, 0x18);
CHECK_OFFSET(s_havok_component_contact, position, 0x1c);
CHECK_OFFSET(s_havok_component_contact, normal, 0x28);
CHECK_OFFSET(s_havok_component_contact, impulse, 0x38);
CHECK_OFFSET(s_havok_component_contact, friction, 0x3c);
CHECK_OFFSET(s_havok_component_contact, restitution_bits, 0x40);
CHECK_OFFSET(s_havok_component_contact, surface_flags, 0x44);
CHECK_OFFSET(s_havok_component_contact, signed_rigid_body_index_a, 0x45);
CHECK_OFFSET(s_havok_component_contact, signed_rigid_body_index_b, 0x46);

/* A phantom is a volume that can exert forces on bodies inside it. Each entry counts contacts
   between two bodies for one material. havok_component_apply_phantom_forces uses the material
   to find the force rule for the pair. */
struct s_havok_component_phantom_overlap
{
	signed char material_index;
	signed char body_index; // Body of the overlapping object
	byte count;
	signed char phantom_body_index; // Body of this component
	long object_index;
};
CHECK_SIZE(s_havok_component_phantom_overlap, 8);

/* Component arrays return only the storage they own. */
struct s_havok_component_rigid_body_array
{
	s_havok_component_rigid_body *data;
	long size;
	long capacity_and_flags;

	s_havok_component_rigid_body const &operator[](long index) const { return data[index]; }

	~s_havok_component_rigid_body_array()
	{
		if (!(capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_havok_array_capacity_mask)
				* sizeof(s_havok_component_rigid_body),
				k_havok_array_block_tag);
		}
	}
};
CHECK_SIZE(s_havok_component_rigid_body_array, 0xc);
CHECK_OFFSET(s_havok_component_rigid_body_array, data, 0x0);

/* Joints built for this component, including those attached to the world. */
struct s_havok_component_constraint_array
{
	s_havok_component_constraint *data;
	long size;
	long capacity_and_flags;

	~s_havok_component_constraint_array()
	{
		if (!(capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_havok_array_capacity_mask)
				* sizeof(s_havok_component_constraint),
				k_havok_array_block_tag);
		}
	}
};

/* Live contacts kept by the component listener. Removing a contact can reorder the array. */
struct s_havok_component_contact_array
{
	s_havok_component_contact *data;
	long size;
	long capacity_and_flags;

	~s_havok_component_contact_array()
	{
		if (!(capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_havok_array_capacity_mask)
				* sizeof(s_havok_component_contact),
				k_havok_array_block_tag);
		}
	}
};
CHECK_SIZE(s_havok_component_contact_array, 0xc);
CHECK_OFFSET(s_havok_component_contact_array, data, 0x0);
CHECK_OFFSET(s_havok_component_contact_array, size, 0x4);

/* Each entry pairs a phantom volume with an overlapping object. Removal from the world clears
   the count but keeps this array allocated. */
struct s_havok_component_phantom_overlap_array
{
	s_havok_component_phantom_overlap *data;
	long size;
	long capacity_and_flags;

	~s_havok_component_phantom_overlap_array()
	{
		if (!(capacity_and_flags & k_havok_array_unowned_flag))
		{
			g_havok_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_havok_array_capacity_mask)
				* sizeof(s_havok_component_phantom_overlap),
				k_havok_array_block_tag);
		}
	}

	static void operator delete(void *block)
	{
		g_havok_memory_allocator->release_block((long)block, sizeof(s_havok_component_phantom_overlap_array),
			k_havok_array_block_tag);
	}

	/* Removes the entry at index and fills its place with the last entry. */
	void remove_at(long index)
	{
		size--;
		data[index] = data[size];
	}
};

struct rigid_transform_scaled;

/* One record in g_havok_components for each object with physics. Body and joint indices are local to it. */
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
			dword cleared_on_wake : 1; // Cleared on insertion and when a body wakes
			dword has_swept_shapes : 1;
			dword is_in_world : 1;
			dword transformed : 1;
			dword is_machine : 1;
			dword is_point_tracked : 1;
			dword is_single_root_body : 1;
			dword is_constrained_to_world : 1;
			dword uses_physics_model : 1;
			/* Bit 0 marks an object outside the world and blocks contact creation.
			   The other bits include phantom, replacement body and surface velocity flags. */
			dword remaining_flags : 20;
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
	// The game never reads this value.
	long unknown0c; // Initialized to NONE
	long last_impact_time; // Game tick
	real recent_impact_speed; // Peak speed in world units per second, scaled by restitution
	char main_rigid_body_index; // NONE when no body supplies the object pose
	union
	{
		char main_body_node_index; // NONE for a root body without a node or no main body
		signed char signed_main_body_node_index;
	};
	/* Phantom forces write both levels as bytes from 0 to 255. Object functions read them as fractions. */
	byte phantom_activity;
	byte phantom_speed_ratio;
	signed char maximum_body_level; // Highest level among the model bodies used. Zero bypasses the phantom level test.
	byte unknown1d[3];
	long impact_list_index; // NONE until the first impact allocates a list
	byte unknown24[0x30 - 0x24];
	/* When transformed is set, the game applies this transform when reading body poses
	   and its inverse when writing them. */
	hkTransform transform;
	s_havok_component_rigid_body_array rigid_bodies;
	s_havok_component_constraint_array constraints;
	s_havok_component_contact_array contacts;
	s_havok_component_phantom_overlap_array *phantom_overlaps;
	/* For vehicles, query_shape_volume holds the friction point query volume moved by
	   havok_component_query_shape_transform_set. The second volume is a box. */
	class c_havok_placed_query_shape *query_shape_volume;
	long query_bounds_volume_address;

	/* Leaves the world if necessary, then releases the bodies and the phantom overlap list. */
	~s_havok_component();
	/* Starts with no bodies, contacts or recent impact. */
	void initialize(long object_index);
	/* Rebuilds node poses in the subtree and leaves the model root alone. Saves updated poses
	   relative to their parents if orientations is supplied. Restores other marked nodes to
	   their default poses and sets their bits in updated.
	   orientation_count is passed down without a bounds check. */
	void havok_component_rebuild_node_subtree(long node_index, dword *updated, dword const *restore,
		rigid_transform_scaled *orientations, long orientation_count);

	/* Returns true for a body driven by prescribed motion. */
	bool rigid_body_keyframed(long rigid_body_index);
	/* Writes the inertia tensor in the body's own axes. It describes how the body resists
	   rotation about different axes. The motion method getInertiaLocal occupies slot 9. */
	void rigid_body_inertia_get(long rigid_body_index, struct matrix3x3 *inertia);
	/* Returns the body's mass with a minimum of one. Zero inverse mass also gives one. */
	real rigid_body_mass_get(long rigid_body_index);
	/* Estimates the radius of the collision shape in world units. */
	real havok_component_body_radius_get(long rigid_body_index);
	/* Writes the world pose with the component transform applied and scale one. */
	void rigid_body_matrix_get(long rigid_body_index, struct transform4x3f *matrix);
	/* Multiplies spin by the body mass and adds the result to the torque accumulator. */
	void rigid_body_torque_add(long rigid_body_index, vector3f const *spin);
	/* Sets the sum of the current velocity and change. Fixed bodies stay still. */
	void rigid_body_linear_velocity_change(long rigid_body_index, vector3f const *change);
	void rigid_body_transform_set(long rigid_body_index, hkTransform const *transform);
	/* Moves the body to the first clear height and returns true if it finds one. Tests the shape
	   at step_count times step_height above or below the body, then steps toward zero, excluding
	   zero. On success writes the signed number of tests to signed_test_count. On failure the body
	   stays in place. The member form matches the original's code. */
	bool havok_component_adjust_body_height(long rigid_body_index, long collision_layer, long shape_address,
		real step_height, long step_count, long *signed_test_count);
	/* Returns true if it finds a clear placement near target and writes the object position and cluster.
	   The cluster is the region of the level containing the object position.
	   Skips downward directions unless allowed. A positive minimum_radius skips the target and vertical
	   directions and adds a horizontal shift of minimum_radius times radius.
	   The body must fit at the candidate position. The candidate body position plus offset must lie
	   outside solids. The returned object position can differ from the candidate body position.
	   With root_point supplied, the ray to the offset point must be clear after both ends are clamped
	   to the search box. The ray skips the root object's bodies if root_object_index names an object
	   with a physics component.
	   Failed tests can also write the outputs. */
	bool havok_component_find_clear_position(point3f *clear_position, long rigid_body_index, long collision_layer,
		point3f const *target, vector3f const *offset, struct s_location *location,
		real minimum_radius, real radius, bool allow_downward, point3f const *root_point,
		long root_object_index);
};
CHECK_SIZE(s_havok_component, 0xa0);
CHECK_OFFSET(s_havok_component, flags, 0x4);
CHECK_OFFSET(s_havok_component, object_index, 0x8);
CHECK_OFFSET(s_havok_component, signed_main_body_node_index, 0x19);
CHECK_OFFSET(s_havok_component, rigid_bodies, 0x70);
CHECK_OFFSET(s_havok_component, contacts, 0x88);

inline s_havok_component *havok_component_get(long component_index)
{
	return &((s_havok_component *)g_havok_components->data)[component_index & k_record_pool_index_mask];
}

inline long havok_component_object_index_get(s_havok_component const *component)
{
	return component->object_index;
}

inline hkRigidBody *havok_component_rigid_body_get(long rigid_body_index, s_havok_component const *component)
{
	return component->rigid_bodies[rigid_body_index].rigid_body;
}

/* Sets the body's world pose. Applies the inverse component transform when transformed is set.
   Moving a fixed body in the world requires removing and reinserting the component. */
void havok_component_rigid_body_transform_set(long rigid_body_index, s_havok_component *component,
	hkTransform const *transform);

/* Sets the body's world pose. Callers use this member wrapper to match the original's code. */
inline void s_havok_component::rigid_body_transform_set(long rigid_body_index, hkTransform const *transform)
{
	havok_component_rigid_body_transform_set(rigid_body_index, this, transform);
}

inline void havok_component_rigid_body_matrix_get(long rigid_body_index, s_havok_component *component,
	struct transform4x3f *matrix)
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

/* Returns the main body's index, or NONE if the index is outside the body array. */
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

struct s_component_contact_pair;
struct s_component_frame_owner;
struct s_list_rigid_bodies;
struct s_component_frame_pair;
class c_havok_contact_manager_view;
class c_havok_impact_shape_view;
class c_material_shape;
struct s_havok_query_placement;

// One side of a contact. A child points to its parent. Only the root supplies the fields
// from sweep_box_index through entity.
struct s_havok_contact_body_link
{
	union
	{
		c_havok_impact_shape_view *shape;
		c_material_shape *material_shape; // The material query follows a swept shape to its child.
	};
	long key;
	s_havok_query_placement *placement;
	s_havok_contact_body_link *parent;
	long sweep_box_index;
	long object_id;
	long collidable_kind;
	long collision_filter;
	hkEntity *entity;
};
CHECK_OFFSET(s_havok_contact_body_link, parent, 0xc);
CHECK_OFFSET(s_havok_contact_body_link, entity, 0x20);

struct s_havok_contact_point_list;

// The contact manager sends both bodies the updated points. Each receives its own
// address in receiving_entity.
struct s_havok_contact_update_event
{
	c_havok_contact_manager_view *contact_manager;
	s_havok_contact_body_link *body_a;
	s_havok_contact_body_link *body_b;
	s_havok_contact_point_list **contact_points;
	hkEntity *receiving_entity;
};
CHECK_OFFSET(s_havok_contact_update_event, contact_points, 0xc);
CHECK_OFFSET(s_havok_contact_update_event, receiving_entity, 0x10);

/* Appends a joint with no linked impact. */
void __fastcall havok_component_add_constraint(
	s_havok_component *component, s_havok_constraint_entities *constraint, short constraint_type,
	short definition_index);

/* Writes the object's world matrix. Uses the main body's matrix when available and the object's
   world matrix otherwise. Both pass through havok_component_body_to_object. */
void __fastcall havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result);

/* Returns the total bytes for live contacts, reserved joint, body and overlap storage,
   and separate lists of model body indices. Each list's byte count rounds up to
   a multiple of four. */
long __fastcall havok_component_memory_usage_get(
	s_havok_component const *component, long *contact_bytes, long *body_bytes, long *constraint_bytes,
	long *phantom_bytes);

/* Creates the pool for up to 512 physics components. */
void __fastcall havok_components_initialize(void);

/* Returns the component index, or zero when the property is absent. */
long __fastcall havok_entity_component_index_get(hkEntity const *entity);
void __fastcall havok_entity_component_index_set(hkEntity *entity, long component_index);

/* Returns the body's index in its component, or zero for a missing property. */
long __fastcall havok_entity_rigid_body_index_get(hkEntity const *entity);

/* Returns the address of the velocity supplied by a moving surface, or zero if there is none. */
long __cdecl havok_entity_surface_velocity_pointer_get(hkEntity const *entity);

/* Moves the time of the last impact back so that it counts as recent (within 0.35 seconds) only in this
   tick. */
void __fastcall havok_component_expire_last_impact(s_havok_component *component);

/* Creates an empty component and returns its index. Store the index in the object's
   havok_component_index before calling havok_component_build_for_object.
   The object counts toward g_havok_object_count even before it has bodies. */
long __fastcall havok_component_new(long object_index);

/* Destroys all allocated components and invalidates the pool. */
void __fastcall havok_components_dispose(void);

/* Frees a component and takes its object out of g_havok_object_count. */
void __fastcall havok_component_delete(long component_index);

/* Moves the vehicle's friction point volume to the supplied pose if the vehicle has one.
   The volume must already belong to a world. */
void __fastcall havok_component_query_shape_transform_set(s_havok_component *component, transform4x3f const *matrix);

/* Builds the bodies that the type of the object asks for (0 biped, 1 vehicle, 7 machine, 11 crate, 12
   creature). If any body is awake, copies the object's velocities to bodies that are neither fixed
   nor keyframed. Vehicles use only the main body. A rotation lock leaves angular velocity alone. */
void __fastcall havok_component_build_for_object(long component_index);

/* Writes the world position, including the component transform when enabled. */
void __fastcall havok_component_rigid_body_position_get(
	long rigid_body_index, s_havok_component *component, point3f *position);
/* Writes world units per second, or zero for a fixed body. */
void __fastcall havok_component_rigid_body_linear_velocity_get(
	s_havok_component *component, long rigid_body_index, vector3f *velocity);
/* Writes radians per second, or zero for a fixed body. */
void __fastcall havok_component_rigid_body_angular_velocity_get(
	s_havok_component *component, long rigid_body_index, vector3f *velocity);

/* Writes the body's velocity at the supplied world point, or zero for a fixed body. */
void __fastcall havok_component_rigid_body_point_velocity_get(
	vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point);

/* Wakes a body and sets its velocity. A fixed body is left alone. */
void __fastcall havok_component_rigid_body_linear_velocity_set(
	long rigid_body_index, s_havok_component *component, vector3f const *velocity);

/* Wakes the body and sets its angular velocity unless fixed or locked against rotation. */
void __fastcall havok_component_rigid_body_angular_velocity_set(
	long rigid_body_index, s_havok_component *component, vector3f const *velocity);
/* Returns true if any body belongs to an awake island. */
bool __fastcall havok_component_any_rigid_body_active(s_havok_component *component);

/* Wakes the bodies of a component in the world, except those on the fixed island. */
void __fastcall havok_component_rigid_bodies_activate(s_havok_component *component);

/* Tells whether the component has a main body that is neither keyframed (motion kind 6) nor fixed. */
bool __fastcall havok_component_main_rigid_body_movable(s_havok_component *component);

/* Moves the body to the world pose, ignoring scale. */
void __fastcall havok_component_rigid_body_matrix_set(
	long rigid_body_index, s_havok_component *component, transform4x3f const *matrix);

/* Pushes a body at a point of the world, with an impulse of the given velocity times the mass. Where the
   bodies cannot turn, the body just gets the velocity added. */
void __fastcall havok_component_rigid_body_point_impulse_apply(
	long rigid_body_index, s_havok_component *component, point3f const *point, vector3f const *velocity);

/* Saves the body position and both velocities in the component. */
void __fastcall havok_component_rigid_body_state_update(long rigid_body_index, s_havok_component *component);

/* Rebuilds the component to switch to a replacement body when phantoms turn off, or back
   when they turn on. Flag 0x4000 marks a component with a phantom. */
void __fastcall havok_component_refresh_phantom_bodies(s_havok_component *component);

/* Scales impact_speed by the geometric mean of the two restitutions. Keeps the peak while impacts
   are less than 0.35 seconds apart and always records the latest tick. */
void __fastcall havok_component_record_impact_speed(
	s_component_contact_pair const *contact, s_havok_component *component, real impact_speed);

/* Adds the body and its list of model indices to the component. Stores both the component index
   and the body's index on the body. records_impacts enables impacts from its contacts. */
void __fastcall havok_component_rigid_body_add(
	hkRigidBody *body, s_havok_component *component, byte const *model_body_indices,
	long model_body_count, bool records_impacts);

/* Sets linear and angular velocities to reach the target body transform in one tick. */
void __fastcall havok_component_keyframe_body(
	long rigid_body_index, s_havok_component *component, transform4x3f const *matrix);

/* Returns one tick's velocity change. The step is the change from one tick of acceleration
   before the stopping and speed tests. The returned change cannot exceed its magnitude.
   An exponent above 0.001 scales acceleration by a power of the absolute distance or angle.
   This uses the full distance or angle before subtracting the desired value.
   scale_by_mass divides acceleration by mass when mass exceeds 0.001.
   force_acceleration bypasses the stopping test. When allow_change_against_step is false,
   the clamp uses the current velocity as its lower bound for a step above 0.001 and its upper
   bound otherwise. If the current velocity already exceeds the speed limit in the direction
   of the step, the clamp can still slow the body. A step can still carry the velocity through zero.
   Writes the magnitude of velocity / limit to ratio, or zero when the magnitude of limit is at most 0.001. */
real __fastcall havok_phantom_compute_velocity_change(
	bool allow_change_against_step, bool scale_by_mass, real mass, real current_distance_or_angle, real acceleration,
	real velocity, real limit, real desired_distance_or_angle, real exponent, bool force_acceleration, real *ratio);

/* Removes the overlap on the last contact for this pair of bodies and phantom material. */
void __fastcall havok_component_remove_phantom_overlap(
	hkEntity const *entity, s_havok_component *component, long component_index, long phantom_body_index,
	long material_index);

/* Counts another contact with a different component.
   The first contact can make the owner a biped's carrier. */
void __fastcall havok_component_add_phantom_overlap(
	long component_index, s_havok_component *component, hkEntity const *entity, long phantom_body_index,
	long material_index);

/* Lets go of the joints, the rigid bodies with their lists and a vehicle's query volumes, and clears all
   flags of the component. The bodies lose their component and body indices. */
void __stdcall havok_component_release_bodies(s_havok_component *component);

/* Scales model limits and strength for ragdolls (2) and limited hinges (1). */
void __fastcall havok_component_scale_joint_limits(
	s_havok_component *component, long constraint_index, real scale);

/* Writes the first body's local pivot to both outputs. Springs and sliders give the origin. */
void __fastcall havok_constraint_pivots_get(
	s_havok_component_constraint const *component_joint, point3f *pivot_a, point3f *pivot_b);

/* Returns true if it writes the center and radius of a sphere enclosing the padded body boxes
   with 0.001 extra radius. The component must have bodies in the world, use a physics model and
   have object runtime flag bit 1 clear. Otherwise returns false without writing either output. */
bool __stdcall havok_component_bounding_sphere_get(s_havok_component *component, point3f *center, real *radius);

/* Finds and removes one contact by its id and the rigid bodies on both sides. */
void __fastcall havok_contact_remove_by_id(
	hkEntity const *entity_a, hkEntity const *entity_b, s_havok_component *component,
	short const *contact_id);

/* Adds a contact and returns its index. A component keeps at most 28 contacts and returns NONE
   for more. A biped makes room by dropping the contact whose normal points up the least.
   The caller passes the bits of mass_scale in unused_mass_scale_bits. This function never reads them. */
long __stdcall havok_component_contact_add(
	s_havok_component *component, short contact_id, void const *unused_mass_scale_bits, long key, long surface_index,
	long object_index, char contact_surface_flags, hkEntity *entity_a, hkEntity *entity_b, real friction,
	real restitution, short material_a, short material_b);

/* Returns the last rigid body index with model entries, or NONE, regardless of node_index.
   On the console a preliminary search can loop forever if the node has a parent and neither
   has a model body. */
long __fastcall havok_component_last_mapped_body(s_havok_component *component, long node_index);

/* Copies body poses to eligible unmarked model nodes, adds height_offset in world units and marks
   the nodes in updated. Skips single-root components and keyframed bodies. Each body's first model
   node supplies its reference pose. The copy skips descendants of that node and applies the child
   shape's transform to nodes outside its subtree. A second pass restores missing ancestors below
   the root. */
void __stdcall havok_component_update_node_matrices(byte *component_bytes, dword *updated, real height_offset);

/* Limits speed to 100 world units per second and rotation to 50 radians per second while the
   component is in the world and any body is awake. Keyframed bodies skip both limits. The setters
   leave fixed bodies alone and respect the rotation lock on angular velocity. Saves each body's
   state before applying gravity to awake dynamic bodies unless gravity is disabled. */
void __fastcall havok_component_step_velocities(s_havok_component *component);

/* Finds each body and its local joint frame. Without a second body the joint anchors to the world
   at the current position of the first frame. */
void __fastcall havok_constraint_resolve_body_frames(
	hkTransform *frame_a, s_havok_component *component, s_component_frame_owner *owner,
	s_list_rigid_bodies const *mapping, hkTransform *frame_b, hkRigidBody **body_a, hkRigidBody **body_b,
	s_component_frame_pair const *pair);

/* Refreshes the contact geometry and impulse per unit mass for the receiving body.
   The component stores that body as A. If Havok lists it second, is_second_body is true
   and the stored normal reverses. Otherwise the component supplies friction and restitution
   to Havok. The update can request a damage check and push existing contacts on moving surfaces. */
void __fastcall havok_component_update_contact(
	s_havok_component_contact *contact, c_havok_contact_manager_view *contact_manager,
	bool is_new_contact, bool is_second_body, long component_index, long rigid_body_index);

/* Looks up the refreshed points by ID and updates the component's contacts for this pair of bodies. */
void __fastcall havok_component_refresh_pair_contacts(
	s_havok_contact_update_event *event, s_havok_component *component, long component_index,
	long other_component_index, long rigid_body_index, long other_rigid_body_index);

#endif
