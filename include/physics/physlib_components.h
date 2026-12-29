/* A physics component links a game object to its rigid bodies, joints and contacts in the physics library. Start at
   s_physlib_component, the record of one object's arrays, with the methods that read its bodies and look for a clear
   position. The records before it show how the game reaches a body's motion, its island (the group of bodies that wakes
   and sleeps together) and the world.
   The functions after it build, read, move and push bodies, copy their poses to model nodes (the moving
   parts of a model) and maintain joints, contacts and overlaps with phantoms, the volumes that track
   other bodies and can push them. */

#ifndef PHYSLIB_COMPONENTS_H
#define PHYSLIB_COMPONENTS_H

#include "layout_checks.h"
#include "base_definitions.h"
#include "globals.h"
#include "physlib_boolean.h"
#include "physlib_motion_kinds.h"
#include "physlib_referenced_objects.h"
#include "physlib_growable_array.h"
#include "game_time_step.h"
#include <xmmintrin.h>

enum
{
	k_physlib_component_maximum_count = 0x200,
	k_physlib_model_body_inline_count = 4,
	k_physlib_contact_key_bytes = 8
};

/* g_physlib_component_listener holds two listeners. The one for contacts starts here, after the one for waking
   and sleeping. */
#define k_contact_listener_offset 4
/* A creature's body requests this layer both alive and fallen. Bit 6 of its character physics flags forces
   layer 10 instead, the layer of a fallen biped. */
enum { _collision_layer_creature = 0xf };

/* Query filters store the object slot plus one above the collision layer. */
#define k_collision_filter_group_shift 16

/* Masks for s_physlib_component::flags. Names ending in _bit give positions. The bit fields of the record show
   the low bits by name. A component is point tracked while an animation moves its character.
   A replacement is a model body that takes another one's place while phantoms are off. Available means that
   the model names one, active that the component uses it now. */
#define k_physlib_component_tracks_contacts_flag 1
#define k_physlib_component_rotation_locked_flag 2
#define k_physlib_component_ignores_gravity_flag 4
#define k_physlib_component_cleared_on_wake_flag 8
#define k_physlib_component_in_world_flag 0x20
#define k_physlib_component_transformed_flag 0x40
#define k_physlib_component_machine_flag 0x80
#define k_physlib_component_point_tracked_bit 8
#define k_physlib_component_point_tracked_flag (1 << k_physlib_component_point_tracked_bit)
#define k_physlib_component_single_root_body_flag 0x200
#define k_physlib_component_uses_physics_model_flag 0x800
#define k_physlib_component_phantoms_active_bit 13
#define k_physlib_component_phantoms_active_flag (1 << k_physlib_component_phantoms_active_bit)
#define k_physlib_component_has_phantom_flag 0x4000
#define k_physlib_component_has_movable_body_flag 0x8000
#define k_physlib_component_was_active_at_build_bit 17
#define k_physlib_component_was_active_at_build_flag (1 << k_physlib_component_was_active_at_build_bit)
#define k_physlib_component_replacement_available_flag 0x80000
#define k_physlib_component_replacement_active_flag 0x100000
/* Either k_physlib_component_has_phantom_flag or k_physlib_component_replacement_active_flag. */
#define k_physlib_component_phantom_or_replacement_mask 0x104000

/* The level tree and its wrapper carry this marker as their user value. */
#define k_physlib_bsp_shape_marker 0xcabcabb0

/* An impact counts as recent for this many seconds, rounded to ticks. Damage can end the interval early. */
#define k_physlib_recent_impact_seconds 0.35f

/* Bit 3 of s_physlib_component_contact::surface_flags marks a surface that can break. */
#define k_physlib_contact_breakable_surface_flag 8

/* Body properties identify the component and the body within it. The surface velocity pointer leads to the
   body's conveyor_motion while surface_velocity_mode is _surface_velocity_direct, unless the component ignores
   surface velocity. Otherwise it is zero. */
#define PHYSLIB_PROPERTY_COMPONENT_INDEX 0x2001
#define PHYSLIB_PROPERTY_RIGID_BODY_INDEX 0x2002
#define PHYSLIB_PROPERTY_SURFACE_VELOCITY_POINTER 0x2003

/* One value in an entity's property list, sometimes an address. */
class s_physlib_property_word
{
public:
	s_physlib_property_word() {}
	s_physlib_property_word(long value) : m_data(value) {}

	long m_data;
};

/* Like s_physlib_description_property, this pairs a key with a value. The key is unsigned here.
   Insertion takes a copy of the value, removal returns a copy and lookup returns its long. */
struct s_physlib_entity_property
{
	dword key;
	s_physlib_property_word value;
};

/* The top bit of the capacity is set when the array does not own its storage. */
struct s_physlib_array
{
	void *data;
	long size;
	dword capacity_and_flags;
};

/* The parts of an entity that the game's code uses. An entity is an object in the simulation, such as a rigid body.
   The world retains a queued entity even if it has left its island.
   The property list links the entity back to the game. */
class c_physlib_entity_view
{
public:
	/* Removes the first match and returns its value, or zero if the key is absent. */
	s_physlib_property_word entity_property_erase(dword key);
	/* Appends only if the key is absent. Erase an existing key before replacing its value. */
	void entity_property_put(dword key, s_physlib_property_word value);

	byte unknown00[6];
	unsigned short reference_count;
	byte unknown08[0x30 - 8];
	s_physlib_entity_property *m_properties;
	long m_property_count;
	dword m_property_capacity_and_flags;
	byte unknown3c[0x44 - 0x3c];
	void *island;
};
CHECK_OFFSET(c_physlib_entity_view, reference_count, 0x6);
CHECK_OFFSET(c_physlib_entity_view, m_properties, 0x30);
CHECK_OFFSET(c_physlib_entity_view, island, 0x44);

/* Returns the value stored under this key, or zero if the entity lacks the property. */
inline long physlib_entity_property_get(c_physlib_entity_view const *entity, dword key)
{
	long i;

	for (i = 0; i < entity->m_property_count; i++)
	{
		if (entity->m_properties[i].key == key)
		{
			return entity->m_properties[i].value.m_data;
		}
	}
	return 0;
}

/* A vector of the physics library: four numbers in 16 aligned bytes, reached one by one or all at once. */
struct s_physlib_vector4
{
	__m128 m_quad;

	void operator=(s_physlib_vector4 const &source) { m_quad = source.m_quad; }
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

/* Three columns give the body axes for a rotation. Inertia and inverse inertia
   use the same layout. */
struct s_physlib_rotation
{
	s_physlib_vector4 m_col0;
	s_physlib_vector4 m_col1;
	s_physlib_vector4 m_col2;
};
CHECK_SIZE(s_physlib_vector4, 0x10);
CHECK_SIZE(s_physlib_rotation, 0x30);

/* A rigid pose combines the rotation with a translation in world units. */
struct s_physlib_pose
{
	void set(s_physlib_pose const &source)
	{
		m_rotation.m_col0 = source.m_rotation.m_col0;
		m_rotation.m_col1 = source.m_rotation.m_col1;
		m_rotation.m_col2 = source.m_rotation.m_col2;
		m_translation = source.m_translation;
	}

	/* Multiplies this transform on the right by the supplied transform. */
	void transform_compose_in_place(s_physlib_pose const &right);
	/* Sets this transform to the inverse of the source. The source must be separate because
	   the transpose reads the original columns. */
	void transform_set_to_inverse(s_physlib_pose const &source);

	s_physlib_rotation const &rotation_part() const { return m_rotation; }

	s_physlib_rotation m_rotation;
	s_physlib_vector4 m_translation;
};

/* A rigid body's pose and motion. The virtual functions map the motion's existing table.
   kind_code returns 6 for keyframed motion, which follows a prescribed path, and 7 for fixed motion.
   The fields match c_motion_fields in physlib_motion_base.h. Unused slots follow
   c_motion_dispatch in that header and omit the argument types. */
class c_physlib_body_motion_state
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
	virtual void getInertiaLocal(s_physlib_rotation &inertia) const {}
	virtual void unused_inertia_in_world_space_slot(void) {}
	virtual void unused_set_inertia_slot(void) {}
	virtual void unused_set_inverse_inertia_slot(void) {}
	virtual void inverse_inertia_local(s_physlib_rotation &inertia) const {}
	virtual void unused_inverse_inertia_world_slot(void) {}
	virtual void unused_set_local_centre_slot(void) {}
	virtual void unused_store_position_slot(void) {}
	virtual void unused_set_rotation_slot(void) {}
	virtual void unused_set_position_rotation_slot(void) {}
	virtual void pose_write(s_physlib_pose const &transform) {}
	virtual void setLinearVelocity(s_physlib_vector4 const &velocity) {}
	virtual void setAngularVelocity(s_physlib_vector4 const &velocity) {}
	virtual void getPointVelocity(s_physlib_vector4 const &point, s_physlib_vector4 &velocity) const {}
	virtual void unused_apply_impulse_slot(void) {}
	virtual void applyPointImpulse(s_physlib_vector4 const &impulse, s_physlib_vector4 const &point) {}
	virtual void unused_apply_spin_impulse_slot(void) {}
	virtual void unused_add_force_at_slot(void) {}
	virtual void unused_add_force_slot(void) {}
	virtual void add_torque(s_physlib_vector4 const &added_torque) {}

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

	/* Alignment puts the first member at 0x10. c_physlib_motion_parameter_base also exposes
	   the reference fields, solver offset and sweep radius before it. */
	real inverse_inertia;
	real linear_damping;
	real angular_damping;
	char space_before_aligned_vectors[4];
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
	s_physlib_vector4 m_rotation; // Orientation quaternion
	s_physlib_vector4 m_linear_velocity; // World units per second
	s_physlib_vector4 m_angular_velocity; // Radians per second
	s_physlib_vector4 m_previous_centre_and_sweep; // Previous world center and angular sweep distance
	point3f m_center_of_mass;
	real m_sweep_fraction;
	s_physlib_pose m_transform;
};

CHECK_OFFSET(c_physlib_body_motion_state, inverse_inertia, 0x10);
CHECK_OFFSET(c_physlib_body_motion_state, space_before_aligned_vectors, 0x1c);
CHECK_OFFSET(c_physlib_body_motion_state, m_local_centre_inverse_mass, 0x20);
CHECK_OFFSET(c_physlib_body_motion_state, inverse_mass, 0x2c);
CHECK_OFFSET(c_physlib_body_motion_state, m_center_of_mass, 0x70);

class c_physlib_body_group;
class c_physlib_game_world;
struct s_physlib_body_island_activity;

/* The parts of a rigid body that the game's code uses. The library's own class is c_physlib_rigid_body.
   A component holds a pointer to each body. Its island determines when the body sleeps. */
class c_physlib_rigid_body_view
{
public:
	/* Returns true if the body's island is awake. A body without an island counts as asleep. */
	c_physlib_boolean body_is_simulating(void) const;
	/* Cancels pending sleep requests for a body in a world and wakes its island if asleep.
	   A duplicate request can survive if removal moves it into a slot already checked.
	   A fixed island stays asleep, but the body still tries to cancel its sleep requests.
	   A body outside a world does nothing. */
	void activate(void);
	/* Sets the body's pose unless it is fixed in a world.
	   Requests activation first if its island is asleep. */
	inline void motion_transform_set(s_physlib_pose const &transform);

	byte unknown00[0x8];
	c_physlib_game_world *m_world;
	void *m_collision_shape;
	byte unknown10[0x3c - 0x10];
	c_physlib_body_motion_state *m_motion;
	bool m_fixed;
	byte unknown41[3];
	union
	{
		c_physlib_body_group *m_simulation_island;
		/* body_is_simulating copies the activity byte directly into c_physlib_boolean. */
		s_physlib_body_island_activity *group;
	};
};
CHECK_OFFSET(c_physlib_rigid_body_view, m_world, 8);
CHECK_OFFSET(c_physlib_rigid_body_view, m_collision_shape, 0xc);
CHECK_OFFSET(c_physlib_rigid_body_view, m_motion, 0x3c);
CHECK_OFFSET(c_physlib_rigid_body_view, m_fixed, 0x40);
CHECK_OFFSET(c_physlib_rigid_body_view, m_simulation_island, 0x44);

class c_physlib_entity_observer;

struct s_physlib_island_active_flag
{
	bool value;
};

/* c_physlib_rigid_body_view seen for its listeners and its requests to sleep. */
class c_physics_body_island_view
{
public:
	/* Clears the slot of a registered listener. The caller must check membership. */
	void entity_observer_detach(c_physlib_entity_observer *listener);
	/* Queues sleep only in a world on an active, nonfixed island. */
	void queue_deactivation(void);

	/* Returns true in value if the island is awake. The body must have an island. */
	s_physlib_island_active_flag island_active() const;

	byte unknown00[8];
	c_physlib_game_world *m_world;
	byte unknown0c[0x44 - 0xc];
	c_physlib_body_group *m_simulation_island;
};
CHECK_OFFSET(c_physics_body_island_view, m_world, 8);
CHECK_OFFSET(c_physics_body_island_view, m_simulation_island, 0x44);

/* An island groups entities that the world activates and deactivates together. */
class c_physlib_body_group
{
public:
	byte unknown00[0x24];
	long index; /* Position in the active or inactive list, or -1 for the fixed island. */
	bool dirty; /* Asks for a check whether the island has come apart. See c_physlib_simulation_island. */
	bool active;
	byte unknown2a[0x30 - 0x2a];
	bool can_add_pairs_directly;
	byte unknown31[0x34 - 0x31];
	/* Seconds counted toward the island's next strict and relaxed sleep tests, held as the bits of floats.
	   Waking clears both. See c_physlib_simulation_island. */
	long strict_elapsed_seconds;
	long relaxed_elapsed_seconds;
	c_physlib_entity_view **m_entities;
	long m_entity_count;
};
CHECK_OFFSET(c_physlib_body_group, index, 0x24);
CHECK_OFFSET(c_physlib_body_group, active, 0x29);
CHECK_OFFSET(c_physlib_body_group, can_add_pairs_directly, 0x30);
CHECK_OFFSET(c_physlib_body_group, strict_elapsed_seconds, 0x34);
CHECK_OFFSET(c_physlib_body_group, relaxed_elapsed_seconds, 0x38);
CHECK_OFFSET(c_physlib_body_group, m_entities, 0x3c);
CHECK_OFFSET(c_physlib_body_group, m_entity_count, 0x40);

inline s_physlib_island_active_flag c_physics_body_island_view::island_active() const
{
	s_physlib_island_active_flag result;
	result.value = m_simulation_island->active;
	return result;
}

PHYSLIB_GROWABLE_ARRAY(s_physlib_simulation_island_list, c_physlib_body_group *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_pending_world_objects, void *);
PHYSLIB_GROWABLE_ARRAY(s_physlib_pending_entity_removals, c_physlib_entity_view *);

/* The physics world as the game's code uses it: its lists of islands and its queues of pending work.
   A locked world queues removals until it is unlocked. */
class c_physlib_game_world
{
public:
	/* Removes the entity, drops the world's reference and returns true. A locked world queues
	   the removal and returns false. */
	c_physlib_boolean entity_world_remove(c_physlib_entity_view *entity);
	/* Adds the entity to the world, which retains it, assigns an ID and island and returns the entity.
	   Registers its shape, if any, in the broad phase (the search for overlapping boxes). */
	c_physlib_entity_view *entity_world_insert(c_physlib_entity_view *entity);
	/* Moves one of this world's active islands to the inactive list before notifying listeners. */
	void physlib_world_deactivate_island(c_physlib_body_group *island);
	/* Wakes one of this world's inactive islands and resets both sleep timers. */
	void physlib_world_activate_island(c_physlib_body_group *island);
	/* Queues sleep for the body's island. The world retains the body so the request
	   follows it across islands. */
	void physlib_world_queue_body_deactivation(void *body);
	/* Queues compaction of the entity's listener, constraint and action lists.
	   The world retains the entity until then. */
	void physlib_world_queue_entity_compaction(void *entity);
	/* Puts each queued body's current island to sleep and releases every queued
	   reference, even for bodies without islands. */
	void physlib_world_flush_deactivation_requests();
	/* Removes queued entities that still belong to an island and releases each
	   request's reference. The world must be unlocked or removals rejoin the queue. */
	void physlib_world_flush_entity_removals();

	byte unknown00[8];
	union
	{
		s_physlib_simulation_island_list active_islands;
		struct
		{
			c_physlib_body_group **m_islands;
			long m_island_count;
		};
	};
	s_physlib_simulation_island_list inactive_islands;
	byte unknown20[0xf0 - 0x20];
	s_physlib_pending_entity_removals pending_removals;
	s_physlib_pending_world_objects pending_constraint_removals;
	s_physlib_pending_world_objects pending_deactivations;
	s_physlib_pending_world_objects pending_compactions;
};
CHECK_OFFSET(c_physlib_game_world, active_islands, 8);
CHECK_OFFSET(c_physlib_game_world, m_island_count, 0xc);
CHECK_OFFSET(c_physlib_game_world, inactive_islands, 0x14);
CHECK_OFFSET(c_physlib_game_world, pending_removals, 0xf0);
CHECK_OFFSET(c_physlib_game_world, pending_constraint_removals, 0xfc);
CHECK_OFFSET(c_physlib_game_world, pending_deactivations, 0x108);
CHECK_OFFSET(c_physlib_game_world, pending_compactions, 0x114);

/* A node is a moving part of a model. Each node stores the indices of its parent, sibling and child.
   Bit 0 of flags lets its bodies keep their own motion when the other bodies follow the animation. It is
   k_physics_node_keeps_motion_flag in physlib_component_model_bodies.cpp. */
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

/* The physics part of a game object. is_counted_in_physlib_object_count marks objects counted in
   g_physlib_object_count. */
struct s_physlib_object
{
	byte unknown000[0xb4];
	long physlib_component_index; // NONE when the object has no component
	byte unknown0b8[0xc0 - 0xb8];
	word is_counted_in_physlib_object_count : 1;
	word unknownc0 : 15;
};

/* Entry in g_object_headers pointing to a game object. */
struct s_physlib_object_header
{
	byte unknown00[8];
	s_physlib_object *object;
};

/* Returns the object in the slot named by the low 16 bits.
   Supply a valid index. The upper bits that distinguish successive occupants go unchecked. */
inline s_physlib_object *physlib_object_get(long object_index)
{
	return ((s_physlib_object_header *)g_object_headers->data)[object_index & k_record_pool_index_mask].object;
}

/* Counts the object in g_physlib_object_count only once. */
void physlib_object_count(long object_index);

#define k_physlib_rigid_body_records_impacts_flag 1

/* Whether a body touches a moving surface, such as a conveyor, and how the surface then carries it. */
enum e_surface_velocity_mode
{
	_surface_velocity_none = 0, /* It touches no moving surface. */
	_surface_velocity_direct = 1, /* The last check found no other support. The solver can use the surface velocity. */
	_surface_velocity_supported = 2 /* The last check found other support. Contacts can push the body. */
};

/* physlib_component_rigid_body_state_update copies the body's position and velocities here.
   Bit 0 of flags allows contacts to create impacts. */
struct s_physlib_component_rigid_body
{
	point3f position;
	vector3f linear_velocity; // World units per second
	vector3f angular_velocity; // Radians per second
	byte unknown24[0x30 - 0x24];
	/* physlib_body_update_surface_velocity combines the velocities of up to three surface materials. */
	s_physlib_vector4 conveyor_motion;
	c_physlib_rigid_body_view *rigid_body;
	/* An e_surface_velocity_mode, set by physlib_body_update_surface_velocity.
	   A stationary contact supports the body if its normal dots above 0.25 with the normalized sum
	   of the first normals for up to three moving materials. Up replaces a sum too short to normalize. */
	byte surface_velocity_mode;
	byte flags;
	byte unknown46[0x48 - 0x46];
	/* Physics model body indices. A character built without the model has one entry of -1. */
	char *model_body_indices;
	long model_body_count;
	dword model_body_capacity_and_flags;
	byte embedded_model_body_indices[k_physlib_model_body_inline_count]; // Short lists point here
	byte pad58[8];
};
CHECK_SIZE(s_physlib_component_rigid_body, 0x60);
CHECK_OFFSET(s_physlib_component_rigid_body, conveyor_motion, 0x30);
CHECK_OFFSET(s_physlib_component_rigid_body, surface_velocity_mode, 0x44);
CHECK_OFFSET(s_physlib_component_rigid_body, model_body_indices, 0x48);

/* The constraint identifies the two bodies it joins. */
struct s_physlib_constraint_entities
{
	byte unknown00[0xc];
	c_physlib_entity_view *entity_a;
	c_physlib_entity_view *entity_b;
};

/* The kinds of joint that a physics model can have. A limited hinge and a ragdoll joint have angle limits. */
enum e_physics_joint_kind
{
	_physics_joint_hinge = 0,
	_physics_joint_limited_hinge = 1,
	_physics_joint_ragdoll = 2,
	_physics_joint_spring = 3,
	_physics_joint_ball_and_socket = 4,
	_physics_joint_slider = 5
};

/* The component links a constraint of the physics library, which holds two bodies together, to the joint of the physics
   model that it was built from. */
struct s_physlib_component_constraint
{
	short constraint_type; // e_physics_joint_kind
	short definition_index; // Index among the model joints of this type
	long impact_index; // NONE until an impact is linked
	s_physlib_constraint_entities *constraint;
};

/* A contact between two rigid bodies and its impact (src/weapons/impacts.cpp).
   A is the body of the component that receives the contact. B is the other body.
   The physics library can list either body first. The stored normal reverses when it lists A
   second. Restitution determines how much the bodies bounce apart on contact.
   Bit 0x20 of surface_flags marks a surface that moves what lies on it. */
struct s_physlib_component_contact
{
	union
	{
		byte id_and_shape_key[k_physlib_contact_key_bytes];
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
	real impulse; // Absolute impulse / max(body A's mass, 1). Nonfinite impulses count as zero.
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
CHECK_SIZE(s_physlib_component_contact, 0x48);
CHECK_OFFSET(s_physlib_component_contact, shape_key, 4);
CHECK_OFFSET(s_physlib_component_contact, surface_index, 0xc);
CHECK_OFFSET(s_physlib_component_contact, component_b, 0x14);
CHECK_OFFSET(s_physlib_component_contact, object_index_b, 0x18);
CHECK_OFFSET(s_physlib_component_contact, position, 0x1c);
CHECK_OFFSET(s_physlib_component_contact, normal, 0x28);
CHECK_OFFSET(s_physlib_component_contact, impulse, 0x38);
CHECK_OFFSET(s_physlib_component_contact, friction, 0x3c);
CHECK_OFFSET(s_physlib_component_contact, restitution_bits, 0x40);
CHECK_OFFSET(s_physlib_component_contact, surface_flags, 0x44);
CHECK_OFFSET(s_physlib_component_contact, signed_rigid_body_index_a, 0x45);
CHECK_OFFSET(s_physlib_component_contact, signed_rigid_body_index_b, 0x46);

/* A phantom is a volume that can exert forces on bodies inside it. Each entry counts contacts
   between two bodies for one material. physlib_component_apply_phantom_forces uses the material
   to find the force rule for the pair. */
struct s_physlib_component_phantom_overlap
{
	signed char material_index;
	signed char body_index; // Body of the overlapping object
	byte count;
	signed char phantom_body_index; // Body of this component
	long object_index;
};
CHECK_SIZE(s_physlib_component_phantom_overlap, 8);

/* The component's rigid bodies. This array and the three below free their storage only if they own it. */
struct s_physlib_component_rigid_body_array
{
	s_physlib_component_rigid_body *data;
	long size;
	long capacity_and_flags;

	s_physlib_component_rigid_body const &operator[](long index) const { return data[index]; }

	~s_physlib_component_rigid_body_array()
	{
		if (!(capacity_and_flags & k_physlib_array_unowned_flag))
		{
			g_physlib_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_physlib_array_capacity_mask)
				* sizeof(s_physlib_component_rigid_body),
				k_physlib_array_block_tag);
		}
	}
};
CHECK_SIZE(s_physlib_component_rigid_body_array, 0xc);
CHECK_OFFSET(s_physlib_component_rigid_body_array, data, 0x0);

/* Joints built for this component, including those attached to the world. */
struct s_physlib_component_constraint_array
{
	s_physlib_component_constraint *data;
	long size;
	long capacity_and_flags;

	~s_physlib_component_constraint_array()
	{
		if (!(capacity_and_flags & k_physlib_array_unowned_flag))
		{
			g_physlib_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_physlib_array_capacity_mask)
				* sizeof(s_physlib_component_constraint),
				k_physlib_array_block_tag);
		}
	}
};

/* Live contacts kept by the component listener. Removing a contact can reorder the array. */
struct s_physlib_component_contact_array
{
	s_physlib_component_contact *data;
	long size;
	long capacity_and_flags;

	~s_physlib_component_contact_array()
	{
		if (!(capacity_and_flags & k_physlib_array_unowned_flag))
		{
			g_physlib_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_physlib_array_capacity_mask)
				* sizeof(s_physlib_component_contact),
				k_physlib_array_block_tag);
		}
	}
};
CHECK_SIZE(s_physlib_component_contact_array, 0xc);
CHECK_OFFSET(s_physlib_component_contact_array, data, 0x0);
CHECK_OFFSET(s_physlib_component_contact_array, size, 0x4);

/* Each entry pairs a phantom volume with an overlapping object. Removal from the world clears
   the count but keeps this array allocated. */
struct s_physlib_component_phantom_overlap_array
{
	s_physlib_component_phantom_overlap *data;
	long size;
	long capacity_and_flags;

	~s_physlib_component_phantom_overlap_array()
	{
		if (!(capacity_and_flags & k_physlib_array_unowned_flag))
		{
			g_physlib_memory_allocator->release_block((long)data,
				(capacity_and_flags & k_physlib_array_capacity_mask)
				* sizeof(s_physlib_component_phantom_overlap),
				k_physlib_array_block_tag);
		}
	}

	static void operator delete(void *block)
	{
		g_physlib_memory_allocator->release_block((long)block, sizeof(s_physlib_component_phantom_overlap_array),
			k_physlib_array_block_tag);
	}

	/* Removes the entry at index and fills its place with the last entry. */
	void remove_at(long index)
	{
		size--;
		data[index] = data[size];
	}
};

struct rigid_transform_scaled;

/* One record per physics component in g_physlib_components. Body and joint indices are local.
   g_physlib_object_count can include objects without components. */
struct s_physlib_component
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
			dword body_sweep_enabled : 1; // Set by physlib_component_enable_body_sweep and never tested
			dword is_in_world : 1;
			dword transformed : 1;
			dword is_machine : 1;
			dword is_point_tracked : 1;
			dword is_single_root_body : 1;
			dword is_constrained_to_world : 1;
			dword uses_physics_model : 1;
			/* Bit 0 marks an object outside the world and blocks contact creation. It is
			   k_physlib_component_outside_world_flag in boundary_overlap_listener.h.
			   The other bits include phantom, replacement body and surface velocity flags. */
			dword remaining_flags : 20;
		};
		struct
		{
			dword : 18;
			/* This bit blocks both the surface velocity supplied by physlib_body_update_surface_velocity
			   and the push applied by physlib_component_update_contact. */
			dword ignores_surface_velocity : 1;
		};
	};
	long object_index;
	long unused_index; // Set to NONE. The game never reads it.
	long last_impact_time; // Game tick
	real recent_impact_speed; // Peak speed in world units per second, scaled by restitution
	char main_rigid_body_index; // NONE when no body supplies the object pose
	union
	{
		char main_body_node_index; // NONE for a root body without a node or no main body
		signed char signed_main_body_node_index;
	};
	/* Phantom forces write both levels as bytes from 0 to 255. Object functions, the named values that drive a
	   model's effects, read them as fractions. */
	byte phantom_activity;
	byte phantom_speed_ratio;
	signed char maximum_body_level; // Highest level among the model bodies used. Phantoms accept a range of these numbers. Zero bypasses that test.
	byte unknown1d[3];
	long impact_list_index; // The first impact allocates the list. An empty list returns to NONE.
	byte unknown24[0x30 - 0x24];
	/* When transformed is set, rigid_body_matrix_get applies this transform and
	   rigid_body_transform_set applies its inverse. Placement and height searches use the stored pose. */
	s_physlib_pose transform;
	s_physlib_component_rigid_body_array rigid_bodies;
	s_physlib_component_constraint_array constraints;
	s_physlib_component_contact_array contacts;
	s_physlib_component_phantom_overlap_array *phantom_overlaps;
	/* The query volumes of a vehicle, which test for overlaps without pushing what they find.
	   query_shape_volume surrounds the friction points, the vehicle's contacts with the ground such as its
	   wheels. physlib_component_query_shape_transform_set moves it. The second volume is a box. */
	class c_physlib_placed_query_volume *query_shape_volume;
	long query_bounds_volume_address;

	/* Leaves the world if necessary, then releases the bodies and the phantom overlap list. */
	~s_physlib_component();
	/* Starts with no bodies, contacts or recent impact. */
	void initialize(long object_index);
	/* Fills in the model nodes at and below node_index that no body has posed, except the model's root.
	   A node marked in restore but not in updated gets its default pose and its bit in updated.
	   If orientations is supplied, every node marked in updated also gets its pose relative to
	   its parent there. orientation_count is passed down without a bounds check. */
	void physlib_component_rebuild_node_subtree(long node_index, dword *updated, dword const *restore,
		rigid_transform_scaled *orientations, long orientation_count);

	/* Returns true for a body driven by prescribed motion. */
	bool rigid_body_keyframed(long rigid_body_index);
	/* Writes the inertia tensor, which describes resistance to rotation about the body's axes.
	   Fixed and keyframed bodies give zero. The motion method getInertiaLocal occupies slot 9. */
	void rigid_body_inertia_get(long rigid_body_index, struct matrix3x3 *inertia);
	/* Returns the body's mass with a minimum of one. Zero inverse mass also gives one. */
	real rigid_body_mass_get(long rigid_body_index);
	/* Estimates the radius of the collision shape in world units. */
	real physlib_component_body_radius_get(long rigid_body_index);
	/* Writes the world pose with scale one, applying the component transform if enabled. */
	void rigid_body_matrix_get(long rigid_body_index, struct transform4x3f *matrix);
	/* Adds spin times mass to the torque that turns the body in the next step. Only dynamic bodies turn. */
	void rigid_body_torque_add(long rigid_body_index, vector3f const *spin);
	/* Adds change to the body's linear velocity. Fixed bodies stay still. */
	void rigid_body_linear_velocity_change(long rigid_body_index, vector3f const *change);
	/* Moves the body to a world pose. See physlib_component_rigid_body_transform_set. */
	void rigid_body_transform_set(long rigid_body_index, s_physlib_pose const *transform);
	/* Moves the body to the first clear height and returns true if it finds one. Tests the shape
	   at step_count times step_height above or below the body, then steps toward zero, excluding
	   zero. On success signed_test_count gets the test count with the sign of step_count.
	   Failure leaves the body in place. The member form matches the original's code. */
	bool physlib_component_adjust_body_height(long rigid_body_index, long collision_layer, long shape_address,
		real step_height, long step_count, long *signed_test_count);
	/* Returns true if it finds a clear placement near target and writes the object position and cluster.
	   The cluster is the region of the level containing the object position.
	   Tries the target itself, then points at distance radius from it in up to 26 directions.
	   Skips downward directions unless allowed. A positive minimum_radius skips the target and vertical
	   directions. It shortens each step by minimum_radius and adds minimum_radius times radius
	   along the same horizontal heading.
	   The shape (the child for a swept shape) must fit. The body position plus offset must lie
	   outside solids. The returned object position can differ from the body position.
	   With root_point supplied, the ray test clamps both ends to the search box and ignores
	   the bodies of root_object_index if it has a physics component. Only hits before the
	   offset endpoint with normals opposing the original ray block placement.
	   Failed tests can also write the outputs. */
	bool physlib_component_find_clear_position(point3f *clear_position, long rigid_body_index, long collision_layer,
		point3f const *target, vector3f const *offset, struct s_location *location,
		real minimum_radius, real radius, bool allow_downward, point3f const *root_point,
		long root_object_index);
};
CHECK_SIZE(s_physlib_component, 0xa0);
CHECK_OFFSET(s_physlib_component, flags, 0x4);
CHECK_OFFSET(s_physlib_component, object_index, 0x8);
CHECK_OFFSET(s_physlib_component, signed_main_body_node_index, 0x19);
CHECK_OFFSET(s_physlib_component, rigid_bodies, 0x70);
CHECK_OFFSET(s_physlib_component, contacts, 0x88);

/* Returns the component in the slot named by the low 16 bits. As for objects, a valid index is the caller's
   business and the upper bits go unchecked. */
inline s_physlib_component *physlib_component_get(long component_index)
{
	return &((s_physlib_component *)g_physlib_components->data)[component_index & k_record_pool_index_mask];
}

inline long physlib_component_object_index_get(s_physlib_component const *component)
{
	return component->object_index;
}

inline c_physlib_rigid_body_view *physlib_component_rigid_body_get(long rigid_body_index,
	s_physlib_component const *component)
{
	return component->rigid_bodies[rigid_body_index].rigid_body;
}

/* Moves the body to a world pose. Applies the inverse component transform when transformed is set.
   Moving a fixed body in the world requires removing and reinserting the component. If a locked world
   defers the removal, the fixed body stays in place. */
void physlib_component_rigid_body_transform_set(long rigid_body_index, s_physlib_component *component,
	s_physlib_pose const *transform);

/* Callers use this member wrapper to match the original's code. */
inline void s_physlib_component::rigid_body_transform_set(long rigid_body_index, s_physlib_pose const *transform)
{
	physlib_component_rigid_body_transform_set(rigid_body_index, this, transform);
}

inline void physlib_component_rigid_body_matrix_get(long rigid_body_index, s_physlib_component *component,
	struct transform4x3f *matrix)
{
	component->rigid_body_matrix_get(rigid_body_index, matrix);
}

inline real physlib_component_rigid_body_mass_get(long rigid_body_index, s_physlib_component *component)
{
	return component->rigid_body_mass_get(rigid_body_index);
}

inline bool physlib_component_rigid_body_keyframed(long rigid_body_index, s_physlib_component *component)
{
	return component->rigid_body_keyframed(rigid_body_index);
}

/* Returns the main body's index, or NONE if the index is outside the body array. */
inline short physlib_component_main_rigid_body_index_get(s_physlib_component const *component)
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
struct s_node_component_bodies;
struct s_component_frame_pair;
class c_physlib_contact_manager_view;
class c_physlib_impact_shape_view;
class c_material_shape;
struct s_physlib_query_placement;

// One side of a contact. A child points to its parent. Only the root supplies the fields
// from sweep_box_index through entity.
struct s_physlib_contact_body_link
{
	union
	{
		c_physlib_impact_shape_view *shape;
		c_material_shape *material_shape; // The material query follows a swept shape to its child.
	};
	long key;
	s_physlib_query_placement *placement;
	s_physlib_contact_body_link *parent;
	long sweep_box_index;
	long object_id;
	long collidable_kind;
	long collision_filter;
	c_physlib_entity_view *entity;
};
CHECK_OFFSET(s_physlib_contact_body_link, parent, 0xc);
CHECK_OFFSET(s_physlib_contact_body_link, entity, 0x20);

struct s_physlib_contact_point_list;

// Reports new geometry for the contact points of two bodies. The world's listeners receive it before those of
// the bodies.
// receiving_entity is null for world listeners and the body's address for body listeners.
struct s_physlib_contact_update_event
{
	c_physlib_contact_manager_view *contact_manager;
	s_physlib_contact_body_link *body_a;
	s_physlib_contact_body_link *body_b;
	s_physlib_contact_point_list **contact_points;
	c_physlib_entity_view *receiving_entity;
};
CHECK_OFFSET(s_physlib_contact_update_event, contact_points, 0xc);
CHECK_OFFSET(s_physlib_contact_update_event, receiving_entity, 0x10);

/* Appends a joint with no linked impact. */
void __fastcall physlib_component_add_constraint(
	s_physlib_component *component, s_physlib_constraint_entities *constraint, short constraint_type,
	short definition_index);

/* Writes the object's world matrix. Uses the main body's matrix when available and the object's
   world matrix otherwise. Both pass through physlib_component_body_to_object. */
void __fastcall physlib_component_object_matrix_get(s_physlib_component *component, transform4x3f *result);

/* Returns the total bytes for live contacts, reserved joint, body and overlap storage,
   and separate lists of model body indices. Each list's byte count rounds up to
   a multiple of four. */
long __fastcall physlib_component_memory_usage_get(
	s_physlib_component const *component, long *contact_bytes, long *body_bytes, long *constraint_bytes,
	long *phantom_bytes);

/* Creates the pool for up to 512 physics components. */
void __fastcall physlib_components_initialize(void);

/* Returns the component index, or zero when the property is absent. */
long __fastcall physlib_entity_component_index_get(c_physlib_entity_view const *entity);
void __fastcall physlib_entity_component_index_set(c_physlib_entity_view *entity, long component_index);

/* Returns the body's index in its component, or zero for a missing property. */
long __fastcall physlib_entity_rigid_body_index_get(c_physlib_entity_view const *entity);

/* Returns the address of the velocity supplied by a moving surface, or zero if there is none. */
long __cdecl physlib_entity_surface_velocity_pointer_get(c_physlib_entity_view const *entity);

/* Lets the last impact count as recent for the rest of this tick only. The assigned time ends its
   0.35-second window, rounded to ticks, with this tick. It can also move the time forward, so callers
   check first that the impact is recent. */
void __fastcall physlib_component_expire_last_impact(s_physlib_component *component);

/* Creates an empty component and returns its index. Store the index in the object's
   physlib_component_index before calling physlib_component_build_for_object.
   The object counts toward g_physlib_object_count even before it has bodies. */
long __fastcall physlib_component_new(long object_index);

/* Destroys all allocated components and invalidates the pool. */
void __fastcall physlib_components_dispose(void);

/* Frees a component and takes its object out of g_physlib_object_count. */
void __fastcall physlib_component_delete(long component_index);

/* Moves the vehicle's friction point volume to the supplied pose if the vehicle has one.
   The volume must already belong to a world. */
void __fastcall physlib_component_query_shape_transform_set(s_physlib_component *component,
	transform4x3f const *matrix);

/* Builds the bodies of a biped, vehicle, machine, crate or creature. No other object type may be passed.
   Offers the object's velocities to the new bodies, which take them only if one is awake. Bodies outside
   the world count as asleep. This copy skips fixed and keyframed bodies and uses only the main body
   for vehicles. A rotation lock prevents angular velocity changes. physlib_component_add_to_world
   copies the velocities again, this time to every nonfixed body. */
void __fastcall physlib_component_build_for_object(long component_index);

/* Writes the world position, including the component transform when enabled. */
void __fastcall physlib_component_rigid_body_position_get(
	long rigid_body_index, s_physlib_component *component, point3f *position);
/* Writes world units per second, or zero for a fixed body. */
void __fastcall physlib_component_rigid_body_linear_velocity_get(
	s_physlib_component *component, long rigid_body_index, vector3f *velocity);
/* Writes radians per second, or zero for a fixed body. */
void __fastcall physlib_component_rigid_body_angular_velocity_get(
	s_physlib_component *component, long rigid_body_index, vector3f *velocity);

/* Writes the body's velocity at the supplied world point, or zero for a fixed body. */
void __fastcall physlib_component_rigid_body_point_velocity_get(
	vector3f *velocity, long rigid_body_index, s_physlib_component *component, point3f const *point);

/* Sets a nonfixed body's linear velocity in world units per second. In the world this first wakes the body
   if its island is asleep. */
void __fastcall physlib_component_rigid_body_linear_velocity_set(
	long rigid_body_index, s_physlib_component *component, vector3f const *velocity);

/* Sets a body's angular velocity in radians per second, unless the body is fixed or the component locks
   rotation. In the world this first wakes the body if its island is asleep. */
void __fastcall physlib_component_rigid_body_angular_velocity_set(
	long rigid_body_index, s_physlib_component *component, vector3f const *velocity);
/* Returns true if any body belongs to an awake island. */
bool __fastcall physlib_component_any_rigid_body_active(s_physlib_component *component);

/* Wakes the bodies of a component in the world, except those on the fixed island. */
void __fastcall physlib_component_rigid_bodies_activate(s_physlib_component *component);

/* Returns true if the component has a main body that is neither keyframed nor fixed. */
bool __fastcall physlib_component_main_rigid_body_movable(s_physlib_component *component);

/* Moves the body to the world pose, ignoring scale. */
void __fastcall physlib_component_rigid_body_matrix_set(
	long rigid_body_index, s_physlib_component *component, transform4x3f const *matrix);

/* Pushes a dynamic body at a world point with an impulse of velocity times its mass, which can also turn it.
   With the component's rotation locked, adds velocity to any nonfixed body's linear velocity instead. */
void __fastcall physlib_component_rigid_body_point_impulse_apply(
	long rigid_body_index, s_physlib_component *component, point3f const *point, vector3f const *velocity);

/* Saves the body position and both velocities in the component. */
void __fastcall physlib_component_rigid_body_state_update(long rigid_body_index, s_physlib_component *component);

/* Makes the bodies fit the state of the phantoms. Rebuilds the component if phantoms are off and an available
   replacement body is not in use, or if phantoms are on and one still is. Skips a component that has
   neither a phantom nor a replacement body in use. */
void __fastcall physlib_component_refresh_phantom_bodies(s_physlib_component *component);

/* Records an impact on the component: impact_speed times the geometric mean of the two restitutions.
   While the last impact is less than 0.35 seconds old, rounded to ticks, only a higher speed replaces the
   stored one. Damage can end that time early. The current tick is recorded either way. */
void __fastcall physlib_component_record_impact_speed(
	s_component_contact_pair const *contact, s_physlib_component *component, real impact_speed);

/* Adds the body and its list of model indices to the component. Stores both the component index
   and the body's index on the body. records_impacts enables impacts from its contacts. */
void __fastcall physlib_component_rigid_body_add(
	c_physlib_rigid_body_view *body, s_physlib_component *component, byte const *model_body_indices,
	long model_body_count, bool records_impacts);

/* Sets linear and angular velocities to reach the target body transform in one tick.
   A turn smaller than 0.001 radians gives zero angular velocity. */
void __fastcall physlib_component_keyframe_body(
	long rigid_body_index, s_physlib_component *component, transform4x3f const *matrix);

/* Returns how much a phantom changes the velocity of a body inside it in one tick.
   velocity is the part of the body's motion in one direction: toward a marker, toward the marker's axis, along
   that axis, or around the axis of a turn. current_distance_or_angle is what is left to that goal, and
   desired_distance_or_angle is how much of it can remain. The push along the axis passes a fixed distance.
   Close to the goal, the stopping test picks a speed that falls to zero at the desired distance or angle.
   The step is the change from one tick of acceleration
   before the stopping and speed tests. The returned change cannot exceed its magnitude.
   An exponent above 0.001 scales acceleration by a power of the absolute distance or angle.
   This uses the full distance or angle before subtracting the desired value.
   scale_by_mass divides acceleration by mass when mass exceeds 0.001.
   Steps above 0.001 use the stopping test unless force_acceleration is set.
   With allow_change_against_step false, current velocity bounds the clamp from below
   for steps above 0.001 and from above otherwise. The speed limit can still slow
   the body. A step can carry velocity through zero.
   Writes the magnitude of velocity / limit to ratio, or zero when the magnitude of limit is at most 0.001. */
real __fastcall physlib_phantom_compute_velocity_change(
	bool allow_change_against_step, bool scale_by_mass, real mass, real current_distance_or_angle, real acceleration,
	real velocity, real limit, real desired_distance_or_angle, real exponent, bool force_acceleration, real *ratio);

/* Counts one contact less for this pair of bodies and phantom material and removes the overlap with the
   last one. */
void __fastcall physlib_component_remove_phantom_overlap(
	c_physlib_entity_view const *entity, s_physlib_component *component, long component_index, long phantom_body_index,
	long material_index);

/* Counts one more contact of a phantom's body with a body of another component, if the phantom's rule accepts
   that component's object. Each pair of bodies and phantom material has its own count.
   On the first contact for these bodies and material, the rule can make the phantom
   owner the carrier of a biped that has none. */
void __fastcall physlib_component_add_phantom_overlap(
	long component_index, s_physlib_component *component, c_physlib_entity_view const *entity, long phantom_body_index,
	long material_index);

/* Releases the component's joints, its rigid bodies with their lists and a vehicle's query volumes, and clears
   all flags of the component. The bodies lose their component and body indices. */
void __stdcall physlib_component_release_bodies(s_physlib_component *component);

/* Scales the angle limits and friction of a ragdoll or limited hinge joint, starting from the values in the
   model. Other joints stay as they are. */
void __fastcall physlib_component_scale_joint_limits(
	s_physlib_component *component, long constraint_index, real scale);

/* Writes the pivot of a joint in the space of its first body to both outputs. Springs and sliders give the
   origin. */
void __fastcall physlib_constraint_pivots_get(
	s_physlib_component_constraint const *component_joint, point3f *pivot_a, point3f *pivot_b);

/* Returns true if it writes the center and radius of a sphere enclosing the padded body boxes
   with 0.001 extra radius. The component must have bodies in the world, use a physics model and
   have object runtime flag bit 1 clear. Otherwise returns false without writing either output. */
bool __stdcall physlib_component_bounding_sphere_get(s_physlib_component *component, point3f *center, real *radius);

/* Finds and removes one contact by its id and the rigid bodies on both sides. */
void __fastcall physlib_contact_remove_by_id(
	c_physlib_entity_view const *entity_a, c_physlib_entity_view const *entity_b, s_physlib_component *component,
	short const *contact_id);

/* Adds a contact and returns its index. A component keeps at most 28 contacts and returns NONE
   for more. A biped makes room by dropping the contact whose normal points up the least.
   The caller passes the bits of mass_scale in unused_mass_scale_bits. This function never reads them. */
long __stdcall physlib_component_contact_add(
	s_physlib_component *component, short contact_id, void const *unused_mass_scale_bits, long key, long surface_index,
	long object_index, char contact_surface_flags, c_physlib_entity_view *entity_a, c_physlib_entity_view *entity_b,
	real friction, real restitution, short material_a, short material_b);

/* Returns the index of the component's last rigid body that stands for any model body, or NONE.
   node_index has no influence on the result. A character's body with its single index of -1 counts too.
   On the console a preliminary search can loop forever if the node has a parent and neither
   has a model body. */
long __fastcall physlib_component_last_mapped_body(s_physlib_component *component, long node_index);

/* Poses the model by its rigid bodies: copies body poses to the model nodes, raised by height_offset in world
   units, and marks those nodes in updated. The node of a body's first model body takes the body's pose.
   This pass skips its descendants. Nodes of the body's other model bodies outside that subtree also take
   the child shape's transform.
   Nodes marked already, keyframed bodies and components with a single root body are skipped.
   A second pass restores unposed ancestors below the root when the render model has nodes.
   component_bytes points to an s_physlib_component. */
void __stdcall physlib_component_update_node_matrices(byte *component_bytes, dword *updated, real height_offset);

/* Limits speed to 100 world units per second and rotation to 50 radians per second while the
   component is in the world and any body is awake. Keyframed bodies skip both limits. The setters
   leave fixed bodies alone and respect the rotation lock on angular velocity. Saves each body's
   state before applying gravity to awake dynamic bodies unless gravity is disabled. */
void __fastcall physlib_component_step_velocities(s_physlib_component *component);

/* Finds the two bodies of a joint and the joint's frame in each. Without a second body the joint holds to
   the fixed body of the world, in the place where the first frame is now. */
void __fastcall physlib_constraint_resolve_body_frames(
	s_physlib_pose *frame_a, s_physlib_component *component, s_component_frame_owner *owner,
	s_node_component_bodies const *mapping, s_physlib_pose *frame_b, c_physlib_rigid_body_view **body_a,
	c_physlib_rigid_body_view **body_b, s_component_frame_pair const *pair);

/* Copies a contact's geometry and impulse from the physics library to the component's record of it. The impulse is
   stored as its magnitude divided by the receiving body's mass or 1, whichever is greater.
   A nonfinite impulse counts as zero.
   The receiving body is A in the record. If the physics library lists it second, is_second_body is true and the normal
   is reversed. If first, the contact's friction and restitution go to the solver. A vehicle listed first
   supplies zero friction if configured to disable friction when driven and it has a driver or is
   directly controlled.
   The update can ask for a check of collision damage. It can also push a supported body at a contact with
   a moving surface, unless is_new_contact is set or the component ignores surface velocity. */
void __fastcall physlib_component_update_contact(
	s_physlib_component_contact *contact, c_physlib_contact_manager_view *contact_manager,
	bool is_new_contact, bool is_second_body, long component_index, long rigid_body_index);

/* Updates the component's stored contacts from the points that the physics library reports for a pair of bodies. A
   contact matches by its point ID, the other component and both body indices.
   Nothing happens unless the event's body_a itself, without its parents, names a rigid body. */
void __fastcall physlib_component_refresh_pair_contacts(
	s_physlib_contact_update_event *event, s_physlib_component *component, long component_index,
	long other_component_index, long rigid_body_index, long other_rigid_body_index);

#endif
