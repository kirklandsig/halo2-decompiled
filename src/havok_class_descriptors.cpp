// @flags /O2 /GL-
// Havok (third-party physics library): type descriptors of its classes, and the tables of callbacks that the
// descriptors use to make objects from descriptions and to write objects back into descriptions. The
// descriptors here are built at start-up and destroyed at exit.
#include "havok_tagged_objects.h"
#include "havok_paired_shape_export.h"
#include "descriptor_callbacks.h"
#include <new>
#include "layout_checks.h"

#include "havok_class_descriptors.h"
#include "havok_object_base.h"
#include "havok_world_object_dispatch.h"
#include "havok_contact_constraint_sizes.h"
#include "havok_multisphere_factory.h"
#include "havok_multisphere_defaults.h"
#include "havok_multisphere_description_cleanup.h"
#include "havok_multisphere_description_export.h"
#include "havok_shape_user_value_import.h"
#include "havok_convex_hull_factory.h"
#include "havok_hull_description_defaults.h"
#include "havok_hull_description_cleanup.h"
#include "havok_hull_export.h"
#include "havok_shape_list_factory.h"
#include "havok_shape_list_defaults.h"
#include "havok_shape_list_description_cleanup.h"
#include "havok_shape_list_export.h"
#include "havok_shape_list_import.h"
#include "havok_transform_volume_factory.h"
#include "havok_transform_volume_settings.h"
#include "havok_object_description_cleanup.h"
#include "havok_placed_shape_settings.h"
#include "havok_world_factory.h"
#include "havok_world_and_body_callbacks.h"
#include "game_subsystem_callbacks.h"
#include "havok_world_description_callbacks.h"
#include "havok_world_reference_collection.h"
#include "havok_body_descriptor_factory.h"
#include "havok_body_description_and_destruction.h"
#include "havok_box_volume_factory.h"
#include "havok_box_volume_defaults.h"
#include "havok_box_volume_callbacks.h"
#include "havok_type_descriptor_callbacks.h"
#include "havok_type_description_clear.h"
#include "havok_swept_shape_create.h"
#include "havok_swept_shape_defaults.h"
#include "havok_swept_shape_configure.h"
#include "havok_mask_filter_factory.h"
#include "havok_mask_filter_defaults.h"
#include "havok_mask_filter_callbacks.h"
#include "havok_child_wrapper_defaults.h"
#include "havok_child_wrapper_export.h"
#include "havok_triangle_creation.h"
#include "havok_triangle_export.h"
#include "havok_tree_shape_creation.h"
#include "havok_tree_shape_export.h"
#include "havok_paired_shape_description.h"
#include "havok_box_shape_factory.h"
#include "havok_box_description_defaults.h"
#include "havok_box_description_export.h"
#include "havok_capsule_type_create.h"
#include "havok_capsule_type_defaults.h"
#include "havok_capsule_type_get_description.h"
#include "havok_capsule_type_set_description.h"
#include "havok_sphere_type_create.h"
#include "havok_sphere_type_defaults.h"
#include "havok_sphere_export.h"
#include "havok_transform_type_create.h"
#include "havok_transform_type_get_description.h"
#include "havok_joint_description_export.h"
#include "havok_joint_factories.h"
#include "havok_deactivator_construction.h"
#include "havok_shared_deactivator_descriptor.h"
#include "havok_joint_description_factories.h"
#include "havok_ragdoll_constraint.h"
#include "havok_limited_hinge_import.h"
#include "havok_joint_and_deactivator_defaults.h"
#include "havok_joint_and_deactivator_settings.h"
#include "havok_deactivator_factory.h"
#include "havok_prismatic_description_defaults.h"
#include "havok_shared_deactivator_lifetime.h"
#include "havok_shared_deactivator_defaults.h"

enum
{
	k_havok_descriptor_callback_count = 6,
	k_havok_property_key_offset = 0,
	k_havok_property_value_offset = 4,
	k_havok_property_description_size = 8,
	k_havok_property_member_count = 2,
	k_havok_placed_shape_transform_offset = 0x20,
	k_havok_placed_shape_member_count = 1,
	k_havok_world_object_description_size = 0x18,
	k_havok_placed_shape_description_size = 0x60,
	k_havok_entity_description_size = 0x1c,
	k_havok_empty_description_size = 1,
	k_havok_ball_socket_description_size = 0x30,
	k_havok_deactivation_settings_size = 0x14,
	k_havok_spring_description_size = 0x40,
	k_havok_prismatic_description_size = 0xa0
};

// A property is a key and a 32-bit value, 8 bytes together.
static char const property_class_name[] = "Property";

static s_havok_type_member const property_members[k_havok_property_member_count] =
{
	{ "key", 0, 8, 0, 0, k_havok_property_key_offset },
	{ "value", 0, 8, 0, 0, k_havok_property_value_offset }
};

c_havok_type_descriptor g_havok_property_type((long)property_class_name, 0, 0,
	k_havok_property_description_size, 0, 0, (long)property_members, k_havok_property_member_count);

// Such a descriptor has no name, parent or members, only its table of callbacks.
registered_descriptor::registered_descriptor(descriptor_callback const *operations)
	: descriptor(0, 0, operations, 0, 0, 0, 0, 0)
{
}

struct s_havok_object_class_descriptor
{
	c_havok_type_descriptor fields;
};
CHECK_SIZE(s_havok_object_class_descriptor, 40);

static s_havok_type_member const transform_members[k_havok_placed_shape_member_count] =
{
	{ "transform", 0, 16, 0, 0, k_havok_placed_shape_transform_offset }
};

s_havok_object_class_descriptor g_havok_world_object_type =
{
	c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, 0, k_havok_world_object_description_size, 0, 0, 0, 0)
};

// These two descriptors are defined in havok_world_object_dispatch.cpp.
struct s_havok_volume_class;
struct s_havok_constraint_class;

s_havok_object_class_descriptor g_havok_placed_shape_type =
{
	c_havok_type_descriptor(0, (long)&g_havok_query_volume_type, 0, k_havok_placed_shape_description_size,
		0, 0, (long)transform_members, k_havok_placed_shape_member_count)
};
s_havok_object_class_descriptor g_havok_entity_type =
{
	c_havok_type_descriptor((long)"hkEntity", (long)&g_havok_world_object_type.fields, 0,
		k_havok_entity_description_size, 0, 0, 0, 0)
};

// Descriptors that serve only as parents of others: the first for the joints between two bodies, the other
// two for the deactivators.
c_havok_type_descriptor g_havok_joint_base_type(0, (long)&g_havok_constraint_type, 0,
	sizeof(s_havok_rigid_constraint_description), 0, 0, 0, 0);
c_havok_type_descriptor g_havok_deactivator_base_type(0, (long)&g_havok_base_type_descriptor, 0,
	k_havok_empty_description_size, 0, 0, 0, 0);
c_havok_type_descriptor g_havok_entity_deactivator_type(0, (long)&g_havok_deactivator_base_type, 0,
	k_havok_empty_description_size, 0, 0, 0, 0);

// Returns the base class descriptor shared by entities and query volumes.
// @retail 0x315b40
s_havok_object_class_descriptor *__cdecl havok_world_object_get_class()
{
	return &g_havok_world_object_type;
}

// Returns the base class descriptor for volumes that track overlaps.
// @retail 0x315b70
s_havok_volume_class *__cdecl havok_query_volume_get_class()
{
	return &g_havok_query_volume_type;
}

// Returns the query shape class descriptor that includes a transform field.
// @retail 0x315b90
s_havok_object_class_descriptor *__cdecl havok_placed_shape_get_class()
{
	return &g_havok_placed_shape_type;
}

// Returns the type descriptor of an entity.
// @retail 0x315bd0
void *c_havok_physics_entity::get_type_descriptor()
{
	return &g_havok_entity_type;
}

class c_havok_hull_description_source;
class c_havok_allocated_box;
class c_havok_swept_shape;
class c_havok_collision_group_filter;
class c_havok_world;
class c_havok_rigid_body;
struct c_contact_query_bounds_info;
class c_contact_query_bounds_volume;
struct c_contact_query_transform_info;
class c_contact_query_transform_volume;
struct c_havok_tree_shape;
class c_havok_child_shape_wrapper;
typedef c_havok_child_shape_wrapper c_havok_single_child_shape;
struct s_havok_tree_shape_description;
class c_havok_type_descriptor_values;
class c_havok_swept_shape_values_view;
struct c_havok_shape_user_value;
class c_havok_tree_shape_source_view;
class c_havok_mask_filter_view;
class c_havok_shape_list_filters;
class c_havok_shape_list_storage;
class c_havok_rounded_shape_view;
class c_havok_multisphere_array_owner;
class c_havok_multisphere_source;
class c_havok_paired_shape_source;
class c_havok_box_description_source;
class c_havok_bounds_volume_snapshot;
class c_havok_box_volume_writer;
class c_havok_world_settings_writer;
class c_havok_body_motion_view;
struct s_havok_convex_hull_description;
struct s_havok_bounds_volume_description;
struct s_havok_body_motion_description;
struct s_havok_placed_shape_description;
class c_havok_type_descriptor;
struct s_havok_swept_shape_description;
struct s_havok_child_wrapper_info;
struct s_havok_paired_shape_info;
struct s_havok_shape_list_info;
class c_havok_world_settings_reader;
struct s_havok_multisphere_description;
struct s_havok_world_reference_source;
struct c_pair_shape;
typedef c_pair_shape s_havok_paired_shape;
struct s_havok_mask_filter_description;
class c_havok_placed_query_shape;
struct s_havok_object_pointer_array;
class c_havok_allocated_sphere_set;
struct s_havok_sphere_set_info;
struct s_havok_rounded_primitive_settings;
struct s_havok_world_settings_snapshot;
class c_havok_referenced_object;
struct s_havok_body_property_storage;
struct s_havok_type_description;
struct s_havok_type_description_words;
struct s_havok_swept_shape_values;
struct s_havok_sweep_settings;
struct s_havok_tree_shape_values;
struct s_havok_mask_filter_settings;
struct s_havok_shape_list_settings;
struct s_havok_rounded_shape_values;
struct s_havok_triangle_description;
struct s_havok_paired_shape_description;
struct s_havok_box_description;
struct s_havok_world_settings;
struct s_havok_body_description;
class c_havok_allocated_triangle;
class c_havok_triangle_description_source;
struct s_havok_triangle_creation_info;
class c_havok_hull_description_storage;
class c_havok_list_description_storage;
struct s_havok_type_descriptor_settings;

c_havok_single_child_shape *__cdecl havok_child_wrapper_create(s_havok_child_wrapper_info const &);
s_havok_paired_shape *__cdecl havok_paired_shape_create(s_havok_paired_shape_info const &);

// The six callbacks of a type, in this order: create an object from a description, set a description to its
// defaults, release what a description holds, fill a description from an object, set an object from a
// description, and list the objects that an object refers to. callback_empty stands where nothing is to be
// done, and only the world has the last one. Most shapes take nothing but their user value from a description
// once they exist (havok_shape_apply_user_value).

// The callbacks of g_havok_descriptor_type, the type of the descriptors themselves.
extern descriptor_callback const g_havok_type_descriptor_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_type_descriptor_create,
	(descriptor_callback)havok_type_description_construct,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_type_descriptor_get_description,
	(descriptor_callback)callback_empty,
	0
};

extern descriptor_callback const g_havok_swept_shape_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_swept_shape_create_from_settings,
	(descriptor_callback)havok_sweep_settings_construct,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_swept_shape_export_settings,
	(descriptor_callback)havok_swept_shape_apply_settings,
	0
};

class c_havok_allocated_capsule;
class c_havok_capsule_source_view;
struct s_havok_capsule_values;
class c_havok_capsule_target_view;
struct s_havok_capsule_input;

// Applying a description to an existing capsule changes the radius stored in its end points
// but leaves the radius in the rounded shape base alone.
extern descriptor_callback const g_havok_capsule_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_capsule_type_create,
	(descriptor_callback)havok_capsule_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_capsule_type_get_description,
	(descriptor_callback)havok_capsule_type_set_description,
	0
};

class c_havok_allocated_sphere;
class c_havok_sphere_source_view;

// The sphere is the shape with only a radius, around the origin.
extern descriptor_callback const g_havok_sphere_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_sphere_type_create,
	(descriptor_callback)havok_sphere_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_sphere_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

class c_havok_transform_shape;
struct s_havok_transform_shape_input;
class c_havok_transform_shape_view;
struct s_havok_transform_shape_values;

// This shape places another shape, its child, by a transform.
extern descriptor_callback const g_havok_transform_shape_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_transform_type_create,
	(descriptor_callback)havok_transform_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_transform_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_mask_filter_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_mask_filter_create,
	(descriptor_callback)havok_mask_filter_init_settings,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_mask_filter_export_settings,
	(descriptor_callback)havok_mask_filter_apply_settings,
	0
};

extern descriptor_callback const g_havok_child_wrapper_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_child_wrapper_create,
	(descriptor_callback)havok_child_wrapper_initialize_info,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_child_wrapper_export,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_multisphere_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_multisphere_type_create,
	(descriptor_callback)havok_multisphere_type_init_description,
	(descriptor_callback)havok_multisphere_type_release_description,
	(descriptor_callback)havok_multisphere_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_triangle_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_triangle_type_create,
	(descriptor_callback)havok_triangle_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_triangle_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_convex_hull_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_hull_type_create,
	(descriptor_callback)havok_hull_type_init_description,
	(descriptor_callback)havok_hull_type_release_description,
	(descriptor_callback)havok_hull_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_shape_list_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_shape_list_create,
	(descriptor_callback)havok_shape_list_init_description,
	(descriptor_callback)havok_shape_list_release_description,
	(descriptor_callback)havok_shape_list_export_description,
	(descriptor_callback)havok_shape_list_apply_description,
	0
};

extern descriptor_callback const g_havok_tree_shape_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_tree_type_create,
	(descriptor_callback)havok_tree_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_tree_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_paired_shape_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_paired_shape_create,
	(descriptor_callback)havok_paired_shape_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_paired_shape_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_box_shape_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_box_type_create,
	(descriptor_callback)havok_box_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_box_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

extern descriptor_callback const g_havok_transform_volume_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_transform_volume_create,
	(descriptor_callback)havok_transform_volume_info_construct,
	(descriptor_callback)havok_description_release_properties,
	(descriptor_callback)havok_placed_shape_get_description,
	(descriptor_callback)havok_placed_shape_apply_description,
	0
};

extern descriptor_callback const g_havok_world_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_world_create_from_description,
	(descriptor_callback)havok_world_settings_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_world_export_settings,
	(descriptor_callback)havok_world_apply_settings,
	(descriptor_callback)havok_world_collect_references
};

extern descriptor_callback const g_havok_rigid_body_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_rigid_body_create,
	(descriptor_callback)havok_body_description_initialize,
	(descriptor_callback)havok_description_release_properties,
	(descriptor_callback)havok_body_export_description,
	(descriptor_callback)havok_body_import_description,
	0
};

extern descriptor_callback const g_havok_box_volume_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_box_volume_create,
	(descriptor_callback)havok_box_volume_initialize_description,
	(descriptor_callback)havok_description_release_properties,
	(descriptor_callback)havok_box_volume_export,
	(descriptor_callback)havok_box_volume_import,
	0
};

// Builds a type descriptor at start-up in storage that another file defines, and destroys it there at exit.
template<class Storage, Storage &storage>
class c_descriptor_registration
{
public:
	c_descriptor_registration(c_havok_type_descriptor const &parent, descriptor_callback const *operations,
		long description_size)
	{
		::new (&storage) c_havok_type_descriptor(0, (long)&parent, operations, description_size, 0, 0, 0, 0);
	}

	~c_descriptor_registration()
	{
		((c_havok_type_descriptor *)&storage)->c_havok_type_descriptor::~c_havok_type_descriptor();
	}
};

class c_havok_motion_deactivator;
class c_havok_ball_socket;
class c_havok_hinge;
class c_havok_limited_hinge;
class c_havok_prismatic;
class c_havok_ragdoll;
class c_havok_spring;
struct s_havok_spring_description;
struct s_havok_ball_socket_description;
struct s_havok_prismatic_description;
struct s_havok_joint_factory_descriptor;
struct s_havok_joint_class_record;
struct s_havok_hinge_description;
struct s_havok_limited_hinge_description;
struct s_havok_ragdoll_description;
struct s_havok_deactivator_class;
struct s_havok_deactivation_settings;

extern descriptor_callback const g_havok_ragdoll_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_ragdoll_create,
	(descriptor_callback)havok_ragdoll_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_ragdoll_export_description,
	(descriptor_callback)havok_import_ragdoll,
	0
};
static c_descriptor_registration<s_havok_joint_class_record, g_havok_ragdoll_type>
	g_ragdoll_registration(g_havok_joint_base_type, g_havok_ragdoll_callback_table, sizeof(s_havok_ragdoll_description));

extern descriptor_callback const g_havok_limited_hinge_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_limited_hinge_create,
	(descriptor_callback)havok_limited_hinge_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_limited_hinge_export,
	(descriptor_callback)havok_import_limited_hinge,
	0
};
static c_descriptor_registration<s_havok_joint_class_record, g_havok_limited_hinge_type>
	g_limited_hinge_registration(g_havok_joint_base_type, g_havok_limited_hinge_callback_table,
		sizeof(s_havok_limited_hinge_description));

extern descriptor_callback const g_havok_hinge_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_hinge_create,
	(descriptor_callback)havok_hinge_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_hinge_export_description,
	(descriptor_callback)havok_import_hinge,
	0
};
static c_descriptor_registration<s_havok_joint_class_record, g_havok_hinge_type>
	g_hinge_registration(g_havok_joint_base_type, g_havok_hinge_callback_table, sizeof(s_havok_hinge_description));

extern descriptor_callback const g_havok_ball_socket_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_ball_socket_create,
	(descriptor_callback)havok_ball_socket_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_ball_socket_export,
	(descriptor_callback)havok_ball_socket_import,
	0
};
static c_descriptor_registration<s_havok_joint_factory_descriptor, g_havok_ball_socket_type>
	g_ball_socket_registration(g_havok_joint_base_type, g_havok_ball_socket_callback_table, k_havok_ball_socket_description_size);

extern descriptor_callback const g_havok_motion_deactivator_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_deactivator_create,
	(descriptor_callback)havok_deactivator_settings_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_deactivator_export_settings,
	(descriptor_callback)havok_deactivator_import_settings,
	0
};
static c_descriptor_registration<s_havok_deactivator_class, g_havok_motion_deactivator_type>
	g_motion_limits_registration(g_havok_entity_deactivator_type, g_havok_motion_deactivator_callback_table,
		k_havok_deactivation_settings_size);

extern descriptor_callback const g_havok_spring_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_spring_create,
	(descriptor_callback)havok_spring_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_spring_export_description,
	(descriptor_callback)havok_spring_import_description,
	0
};
static c_descriptor_registration<s_havok_joint_factory_descriptor, g_havok_spring_type>
	g_spring_registration(g_havok_joint_base_type, g_havok_spring_callback_table, k_havok_spring_description_size);

extern descriptor_callback const g_havok_prismatic_joint_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_prismatic_joint_create,
	(descriptor_callback)havok_prismatic_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_prismatic_export_description,
	(descriptor_callback)havok_prismatic_import_description,
	0
};
static c_descriptor_registration<s_havok_joint_factory_descriptor, g_havok_prismatic_type>
	g_prismatic_registration(g_havok_joint_base_type, g_havok_prismatic_joint_callback_table, k_havok_prismatic_description_size);

extern descriptor_callback const g_havok_shared_deactivator_callback_table[k_havok_descriptor_callback_count] =
{
	(descriptor_callback)havok_deactivator_create_no_sleep,
	(descriptor_callback)havok_shared_deactivator_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)callback_empty,
	(descriptor_callback)callback_empty,
	0
};
static c_descriptor_registration<unsigned char[sizeof(c_havok_type_descriptor)], g_havok_shared_deactivator_type>
	g_constraint_aggregate_registration(g_havok_entity_deactivator_type, g_havok_shared_deactivator_callback_table,
		k_havok_empty_description_size);
