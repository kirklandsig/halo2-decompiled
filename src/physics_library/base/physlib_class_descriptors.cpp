// @flags /O2 /GL-
// The physics library uses type descriptors to create objects from descriptions and write objects back into
// descriptions. A description is the record of an object's settings.
// The file starts with the descriptors of properties, world objects, placed shapes and entities and the
// parent types of joints and deactivators. property_members shows how a type names its fields.
// Then come the callback tables of the shapes, the mask filter, the volumes, the world and the rigid body.
// Their descriptors stand in other files, such as physlib_swept_shape_type.cpp.
// The comment above g_physlib_type_descriptor_callback_table explains the six callbacks in order.
// The joints and deactivators at the end have both a table and a descriptor here.
// c_descriptor_registration builds these descriptors. All descriptors here are built at start-up
// and destroyed at exit.
#include "physlib_entity.h"
#include "physlib_paired_shape_export.h"
#include "descriptor_callbacks.h"
#include <new>
#include "layout_checks.h"

#include "physlib_class_descriptors.h"
#include "physlib_object_base.h"
#include "physlib_world_object_dispatch.h"
#include "physlib_contact_constraint_sizes.h"
#include "physlib_multisphere_factory.h"
#include "physlib_multisphere_defaults.h"
#include "physlib_multisphere_description_cleanup.h"
#include "physlib_multisphere_description_export.h"
#include "physlib_shape_user_value_import.h"
#include "physlib_convex_hull_factory.h"
#include "physlib_hull_description_defaults.h"
#include "physlib_hull_description_cleanup.h"
#include "physlib_hull_export.h"
#include "physlib_shape_list_factory.h"
#include "physlib_shape_list_defaults.h"
#include "physlib_shape_list_description_cleanup.h"
#include "physlib_shape_list_export.h"
#include "physlib_shape_list_import.h"
#include "physlib_transform_volume_factory.h"
#include "physlib_transform_volume_settings.h"
#include "physlib_object_description_cleanup.h"
#include "physlib_placed_shape_settings.h"
#include "physlib_world_factory.h"
#include "physlib_world_and_body_callbacks.h"
#include "game_subsystem_callbacks.h"
#include "physlib_world_description_callbacks.h"
#include "physlib_world_reference_collection.h"
#include "physlib_body_descriptor_factory.h"
#include "physlib_body_description_and_destruction.h"
#include "physlib_box_volume_factory.h"
#include "physlib_box_volume_defaults.h"
#include "physlib_box_volume_callbacks.h"
#include "physlib_type_descriptor_callbacks.h"
#include "physlib_type_description_clear.h"
#include "physlib_swept_shape_create.h"
#include "physlib_swept_shape_defaults.h"
#include "physlib_swept_shape_configure.h"
#include "physlib_mask_filter_factory.h"
#include "physlib_mask_filter_defaults.h"
#include "physlib_mask_filter_callbacks.h"
#include "physlib_child_wrapper_defaults.h"
#include "physlib_child_wrapper_export.h"
#include "physlib_triangle_creation.h"
#include "physlib_triangle_export.h"
#include "physlib_tree_shape_creation.h"
#include "physlib_tree_shape_export.h"
#include "physlib_paired_shape_description.h"
#include "physlib_box_shape_factory.h"
#include "physlib_box_description_defaults.h"
#include "physlib_box_description_export.h"
#include "physlib_capsule_type_create.h"
#include "physlib_capsule_type_defaults.h"
#include "physlib_capsule_type_get_description.h"
#include "physlib_capsule_type_set_description.h"
#include "physlib_sphere_type_create.h"
#include "physlib_sphere_type_defaults.h"
#include "physlib_sphere_export.h"
#include "physlib_transform_type_create.h"
#include "physlib_transform_type_get_description.h"
#include "physlib_joint_description_export.h"
#include "physlib_joint_factories.h"
#include "physlib_deactivator_construction.h"
#include "physlib_shared_deactivator_descriptor.h"
#include "physlib_joint_description_factories.h"
#include "physlib_ragdoll_constraint.h"
#include "physlib_limited_hinge_import.h"
#include "physlib_joint_and_deactivator_defaults.h"
#include "physlib_joint_and_deactivator_settings.h"
#include "physlib_deactivator_factory.h"
#include "physlib_prismatic_description_defaults.h"
#include "physlib_shared_deactivator_lifetime.h"
#include "physlib_shared_deactivator_defaults.h"
#include "physlib_world_object_descriptions.h"
#include "physlib_joint_types.h"
#include "physlib_motion_deactivator.h"

enum
{
	_physlib_type_member_word32 = 8,
	_physlib_type_member_transform = 16
};

enum
{
	k_physlib_property_member_count = 2,
	k_physlib_placed_shape_member_count = 1
};

// The descriptor of a property, a setting that a world object keeps under a key.
// The key and the value (s_physlib_description_property) are 32 bits each.
static char const property_class_name[] = "Property";

static s_physlib_type_member const property_members[k_physlib_property_member_count] =
{
	{ "key", 0, _physlib_type_member_word32, 0, 0, offsetof(s_physlib_description_property, key) },
	{ "value", 0, _physlib_type_member_word32, 0, 0, offsetof(s_physlib_description_property, value) }
};

c_physlib_type_descriptor g_physlib_property_type((long)property_class_name, 0, 0,
	sizeof(s_physlib_description_property), 0, 0, (long)property_members, k_physlib_property_member_count);

// Builds a descriptor with only the supplied callback table.
// It has no name, parent or members.
registered_descriptor::registered_descriptor(descriptor_callback const *operations)
	: descriptor(0, 0, operations, 0, 0, 0, 0, 0)
{
}

struct s_physlib_object_class_descriptor
{
	c_physlib_type_descriptor fields;
};
CHECK_SIZE(s_physlib_object_class_descriptor, 40);

static s_physlib_type_member const transform_members[k_physlib_placed_shape_member_count] =
{
	{ "transform", 0, _physlib_type_member_transform, 0, 0, offsetof(s_physlib_placed_shape_description, transform) }
};

s_physlib_object_class_descriptor g_physlib_world_object_type =
{
	c_physlib_type_descriptor(0, (long)&g_physlib_base_type_descriptor, 0,
		sizeof(s_physlib_world_object_description), 0, 0, 0, 0)
};

// The types of g_physlib_query_volume_type and g_physlib_constraint_type, two descriptors that are parents
// of descriptors below. physlib_world_object_dispatch.cpp defines the types and the two descriptors.
struct s_physlib_volume_class;
struct s_physlib_constraint_class;

s_physlib_object_class_descriptor g_physlib_placed_shape_type =
{
	c_physlib_type_descriptor(0, (long)&g_physlib_query_volume_type, 0, sizeof(s_physlib_placed_shape_description),
		0, 0, (long)transform_members, k_physlib_placed_shape_member_count)
};
s_physlib_object_class_descriptor g_physlib_entity_type =
{
	c_physlib_type_descriptor((long)"hkEntity", (long)&g_physlib_world_object_type.fields, 0,
		sizeof(s_physlib_entity_description), 0, 0, 0, 0)
};

// These descriptors serve only as parents of other descriptors.
// The first is for joints between two bodies. The other two are for deactivators,
// which test whether a body can go to sleep. Their description is an empty record.
c_physlib_type_descriptor g_physlib_joint_base_type(0, (long)&g_physlib_constraint_type, 0,
	sizeof(s_physlib_rigid_constraint_description), 0, 0, 0, 0);
c_physlib_type_descriptor g_physlib_deactivator_base_type(0, (long)&g_physlib_base_type_descriptor, 0,
	sizeof(s_physlib_shared_deactivator_description), 0, 0, 0, 0);
c_physlib_type_descriptor g_physlib_rigid_body_deactivator_type(0, (long)&g_physlib_deactivator_base_type, 0,
	sizeof(s_physlib_shared_deactivator_description), 0, 0, 0, 0);

// Returns the base class descriptor shared by entities and query volumes.
// @retail 0x315b40
s_physlib_object_class_descriptor *__cdecl physlib_world_object_get_class()
{
	return &g_physlib_world_object_type;
}

// Returns the base class descriptor for volumes that track overlaps.
// @retail 0x315b70
s_physlib_volume_class *__cdecl physlib_query_volume_get_class()
{
	return &g_physlib_query_volume_type;
}

// Returns the class descriptor of a placed shape, a query volume with a collision shape and a transform.
// The transform is the only field that the descriptor lists.
// @retail 0x315b90
s_physlib_object_class_descriptor *__cdecl physlib_placed_shape_get_class()
{
	return &g_physlib_placed_shape_type;
}

// Returns the type descriptor of an entity.
// @retail 0x315bd0
void *c_physlib_entity::get_type_descriptor()
{
	return &g_physlib_entity_type;
}

class c_physlib_child_shape_wrapper;
struct s_physlib_child_wrapper_info;
struct c_pair_shape;
typedef c_pair_shape s_physlib_paired_shape;
struct s_physlib_paired_shape_info;

c_physlib_child_shape_wrapper *__cdecl physlib_child_wrapper_create(s_physlib_child_wrapper_info const &);
s_physlib_paired_shape *__cdecl physlib_paired_shape_create(s_physlib_paired_shape_info const &);

// Each descriptor stores the callbacks as generic function pointers. Each slot has its own signature.
// The six callbacks of a type, in this order: create an object from a description, set a description to its
// defaults, release what a description holds, fill a description from an object, set an object from a
// description, and list the objects that an object refers to. callback_empty stands where nothing is to be
// done, and only the world has the last one. Most shapes take nothing but their user value from a description
// once they exist (physlib_shape_apply_user_value).

// The callbacks of g_physlib_descriptor_type, the type of the descriptors themselves.
extern descriptor_callback const g_physlib_type_descriptor_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_type_descriptor_create,
	(descriptor_callback)physlib_type_description_construct,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_type_descriptor_get_description,
	(descriptor_callback)callback_empty,
	0
};

extern descriptor_callback const g_physlib_swept_shape_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_swept_shape_create_from_settings,
	(descriptor_callback)physlib_sweep_settings_construct,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_swept_shape_export_settings,
	(descriptor_callback)physlib_swept_shape_apply_settings,
	0
};

// Applying a description to an existing capsule changes the radius stored in its end points
// but leaves the radius in the rounded shape base alone.
extern descriptor_callback const g_physlib_capsule_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_capsule_type_create,
	(descriptor_callback)physlib_capsule_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_capsule_type_get_description,
	(descriptor_callback)physlib_capsule_type_set_description,
	0
};

// The sphere is the shape with only a radius, around the origin.
extern descriptor_callback const g_physlib_sphere_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_sphere_type_create,
	(descriptor_callback)physlib_sphere_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_sphere_type_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

// This shape places another shape, its child, by a transform.
extern descriptor_callback const g_physlib_transform_shape_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_transform_type_create,
	(descriptor_callback)physlib_transform_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_transform_type_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_mask_filter_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_mask_filter_create,
	(descriptor_callback)physlib_mask_filter_init_settings,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_mask_filter_export_settings,
	(descriptor_callback)physlib_mask_filter_apply_settings,
	0
};

extern descriptor_callback const g_physlib_child_wrapper_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_child_wrapper_create,
	(descriptor_callback)physlib_child_wrapper_initialize_info,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_child_wrapper_export,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_multisphere_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_multisphere_type_create,
	(descriptor_callback)physlib_multisphere_type_init_description,
	(descriptor_callback)physlib_multisphere_type_release_description,
	(descriptor_callback)physlib_multisphere_type_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_triangle_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_triangle_type_create,
	(descriptor_callback)physlib_triangle_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_triangle_type_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_convex_hull_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_hull_type_create,
	(descriptor_callback)physlib_hull_type_init_description,
	(descriptor_callback)physlib_hull_type_release_description,
	(descriptor_callback)physlib_hull_type_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_shape_list_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_shape_list_create,
	(descriptor_callback)physlib_shape_list_init_description,
	(descriptor_callback)physlib_shape_list_release_description,
	(descriptor_callback)physlib_shape_list_export_description,
	(descriptor_callback)physlib_shape_list_apply_description,
	0
};

extern descriptor_callback const g_physlib_tree_shape_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_tree_type_create,
	(descriptor_callback)physlib_tree_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_tree_type_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_paired_shape_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_paired_shape_create,
	(descriptor_callback)physlib_paired_shape_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_paired_shape_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_box_shape_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_box_type_create,
	(descriptor_callback)physlib_box_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_box_type_get_description,
	(descriptor_callback)physlib_shape_apply_user_value,
	0
};

extern descriptor_callback const g_physlib_transform_volume_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_transform_volume_create,
	(descriptor_callback)physlib_transform_volume_info_construct,
	(descriptor_callback)physlib_description_release_properties,
	(descriptor_callback)physlib_placed_shape_get_description,
	(descriptor_callback)physlib_placed_shape_apply_description,
	0
};

extern descriptor_callback const g_physlib_world_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_world_create_from_description,
	(descriptor_callback)physlib_world_settings_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_world_export_settings,
	(descriptor_callback)physlib_world_apply_settings,
	(descriptor_callback)physlib_world_collect_references
};

extern descriptor_callback const g_physlib_rigid_body_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_rigid_body_create,
	(descriptor_callback)physlib_body_description_initialize,
	(descriptor_callback)physlib_description_release_properties,
	(descriptor_callback)physlib_body_export_description,
	(descriptor_callback)physlib_body_import_description,
	0
};

extern descriptor_callback const g_physlib_box_volume_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_box_volume_create,
	(descriptor_callback)physlib_box_volume_initialize_description,
	(descriptor_callback)physlib_description_release_properties,
	(descriptor_callback)physlib_box_volume_export,
	(descriptor_callback)physlib_box_volume_import,
	0
};

// Builds a type descriptor at start-up in storage that another file defines, and destroys it there at exit.
template<class Storage, Storage &storage>
class c_descriptor_registration
{
public:
	c_descriptor_registration(c_physlib_type_descriptor const &parent, descriptor_callback const *operations,
		long description_size)
	{
		::new (&storage) c_physlib_type_descriptor(0, (long)&parent, operations, description_size, 0, 0, 0, 0);
	}

	~c_descriptor_registration()
	{
		((c_physlib_type_descriptor *)&storage)->c_physlib_type_descriptor::~c_physlib_type_descriptor();
	}
};

extern descriptor_callback const g_physlib_ragdoll_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_ragdoll_create,
	(descriptor_callback)physlib_ragdoll_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_ragdoll_export_description,
	(descriptor_callback)physlib_import_ragdoll,
	0
};
static c_descriptor_registration<s_physlib_type_descriptor_storage, g_physlib_ragdoll_type>
	g_ragdoll_registration(g_physlib_joint_base_type, g_physlib_ragdoll_callback_table, sizeof(s_physlib_ragdoll_description));

extern descriptor_callback const g_physlib_limited_hinge_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_limited_hinge_create,
	(descriptor_callback)physlib_limited_hinge_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_limited_hinge_export,
	(descriptor_callback)physlib_import_limited_hinge,
	0
};
static c_descriptor_registration<s_physlib_type_descriptor_storage, g_physlib_limited_hinge_type>
	g_limited_hinge_registration(g_physlib_joint_base_type, g_physlib_limited_hinge_callback_table,
		sizeof(s_physlib_limited_hinge_description));

extern descriptor_callback const g_physlib_hinge_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_hinge_create,
	(descriptor_callback)physlib_hinge_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_hinge_export_description,
	(descriptor_callback)physlib_import_hinge,
	0
};
static c_descriptor_registration<s_physlib_type_descriptor_storage, g_physlib_hinge_type>
	g_hinge_registration(g_physlib_joint_base_type, g_physlib_hinge_callback_table,
		sizeof(s_physlib_hinge_description));

extern descriptor_callback const g_physlib_ball_socket_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_ball_socket_create,
	(descriptor_callback)physlib_ball_socket_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_ball_socket_export,
	(descriptor_callback)physlib_ball_socket_import,
	0
};
static c_descriptor_registration<s_physlib_type_descriptor_storage, g_physlib_ball_socket_type>
	g_ball_socket_registration(g_physlib_joint_base_type, g_physlib_ball_socket_callback_table,
		sizeof(s_physlib_ball_socket_description));

extern descriptor_callback const g_physlib_motion_deactivator_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_deactivator_create,
	(descriptor_callback)physlib_deactivator_settings_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_deactivator_export_settings,
	(descriptor_callback)physlib_deactivator_import_settings,
	0
};
static c_descriptor_registration<s_physlib_type_descriptor_storage, g_physlib_motion_deactivator_type>
	g_motion_deactivator_registration(g_physlib_rigid_body_deactivator_type,
		g_physlib_motion_deactivator_callback_table, sizeof(s_physlib_deactivation_settings));

extern descriptor_callback const g_physlib_spring_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_spring_create,
	(descriptor_callback)physlib_spring_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_spring_export_description,
	(descriptor_callback)physlib_spring_import_description,
	0
};
static c_descriptor_registration<s_physlib_type_descriptor_storage, g_physlib_spring_type>
	g_spring_registration(g_physlib_joint_base_type, g_physlib_spring_callback_table,
		sizeof(s_physlib_spring_description));

extern descriptor_callback const g_physlib_prismatic_joint_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_prismatic_joint_create,
	(descriptor_callback)physlib_prismatic_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)physlib_prismatic_export_description,
	(descriptor_callback)physlib_prismatic_import_description,
	0
};
static c_descriptor_registration<s_physlib_type_descriptor_storage, g_physlib_prismatic_type>
	g_prismatic_registration(g_physlib_joint_base_type, g_physlib_prismatic_joint_callback_table,
		sizeof(s_physlib_prismatic_description));

extern descriptor_callback const g_physlib_shared_deactivator_callback_table[k_physlib_descriptor_callback_count] =
{
	(descriptor_callback)physlib_deactivator_create_no_sleep,
	(descriptor_callback)physlib_shared_deactivator_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)callback_empty,
	(descriptor_callback)callback_empty,
	0
};
static c_descriptor_registration<unsigned char[sizeof(c_physlib_type_descriptor)], g_physlib_shared_deactivator_type>
	g_shared_deactivator_registration(g_physlib_rigid_body_deactivator_type,
		g_physlib_shared_deactivator_callback_table, sizeof(s_physlib_shared_deactivator_description));
