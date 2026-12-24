// @flags /O2 /GL-
// Runtime class-descriptor getters. The three newly defined objects have
// 40-byte extents, as used by the startup calls at 0x3793f0..0x37950e.
#include "havok_tagged_objects.h"
#include "descriptor_callbacks.h"
#include <new>

// The property array stores one key and one 32-bit value in each eight-byte element.
static char const property_class_name[] = "Property";

static s_havok_type_member const property_members[] = {
	{ "key", 0, 8, 0, 0, 0 },
	{ "value", 0, 8, 0, 0, 4 }
};

c_havok_type_descriptor g_havok_property_type((long)property_class_name, 0, 0, 8, 0, 0, (long)property_members, 2);

// Install the descriptor's virtual table, reference count and callback table
// through the same constructor as the retail startup registration.
registered_descriptor::registered_descriptor(descriptor_callback const *operations)
	: descriptor(0, 0, operations, 0, 0, 0, 0, 0)
{
}

extern c_havok_type_descriptor g_havok_base_type_descriptor;

struct s_havok_object_class_descriptor
{
	c_havok_type_descriptor fields;
};
typedef char assert_descriptor_size[sizeof(s_havok_object_class_descriptor) == 40 ? 1 : -1];

static s_havok_type_member const transform_members[] = {
	{ "transform", 0, 16, 0, 0, 0x20 }
};

s_havok_object_class_descriptor g_havok_world_object_type = {
	c_havok_type_descriptor(0, (long)&g_havok_base_type_descriptor, 0, 0x18, 0, 0, 0, 0)
};
// These singleton types and definitions already belong to havok_world_object_dispatch.cpp.
struct s_havok_volume_class;
extern s_havok_volume_class g_havok_query_volume_type;
struct s_havok_constraint_class;
extern s_havok_constraint_class g_havok_constraint_type;

s_havok_object_class_descriptor g_havok_placed_shape_type = {
	c_havok_type_descriptor(0, (long)&g_havok_query_volume_type, 0, 0x60, 0, 0, (long)transform_members, 1) // verified at 0x379450
};
s_havok_object_class_descriptor g_havok_entity_type = {
	c_havok_type_descriptor((long)"hkEntity", (long)&g_havok_world_object_type.fields, 0, 0x1c, 0, 0, 0, 0)
};
// Three parents that only other descriptors name: the joints' between two bodies, then the deactivators' two.
c_havok_type_descriptor g_havok_joint_base_type(0, (long)&g_havok_constraint_type, 0, 0xc, 0, 0, 0, 0); // verified at 0x379540
c_havok_type_descriptor g_havok_deactivator_base_type(0, (long)&g_havok_base_type_descriptor, 0, 1, 0, 0, 0, 0); // verified at 0x3795a0
c_havok_type_descriptor g_havok_entity_deactivator_type(0, (long)&g_havok_deactivator_base_type, 0, 1, 0, 0, 0, 0); // verified at 0x379570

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
// @retail 0x315bd0
void *c_havok_physics_entity::v3()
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
struct c_shape_library_base_a;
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

c_havok_allocated_sphere_set *__cdecl havok_multisphere_type_create(s_havok_sphere_set_info const &);
void __cdecl havok_multisphere_type_init_description(void *);
void __cdecl havok_multisphere_type_release_description(c_havok_multisphere_array_owner *);
void __cdecl havok_multisphere_type_get_description(c_havok_multisphere_source const *, s_havok_multisphere_description *);
void __cdecl havok_shape_apply_user_value(c_havok_shape_user_value *, long const *);
s_havok_convex_hull_shape *__cdecl havok_hull_type_create(void const *);
void __cdecl havok_hull_type_init_description(void *);
void __cdecl havok_hull_type_release_description(c_havok_hull_description_storage *);
void __cdecl havok_hull_type_get_description(c_havok_hull_description_source const *, s_havok_convex_hull_description *);
c_havok_referenced_object *__cdecl havok_shape_list_create(s_havok_shape_list_info const *);
void __cdecl havok_shape_list_init_description(void *);
void __cdecl havok_shape_list_release_description(c_havok_list_description_storage *);
void __cdecl havok_shape_list_export_description(c_havok_shape_list_storage const *, s_havok_shape_list_info *);
void __cdecl havok_shape_list_apply_description(c_havok_shape_list_filters *, s_havok_shape_list_settings const *);
c_contact_query_transform_volume *__cdecl havok_transform_volume_create(c_contact_query_transform_info const *);
void __cdecl havok_transform_volume_info_construct(void *);
void __cdecl havok_description_release_properties(s_havok_body_property_storage *);
void __cdecl havok_placed_shape_get_description(c_havok_placed_query_shape const *, s_havok_placed_shape_description *);
void __cdecl havok_placed_shape_apply_description(c_havok_placed_query_shape *, s_havok_placed_shape_description const *);
c_havok_world *__cdecl havok_world_create_from_description(s_havok_world_settings const &);
void __cdecl havok_world_settings_initialize(void *);
void callback_empty();
void __cdecl havok_world_export_settings(c_havok_world_settings_reader const *, s_havok_world_settings_snapshot *);
void __cdecl havok_world_apply_settings(c_havok_world_settings_writer *, void const *);
void __cdecl havok_world_collect_references(s_havok_world_reference_source const *, s_havok_object_pointer_array *);
c_havok_rigid_body *__cdecl havok_rigid_body_create(const s_havok_body_description *);
void __cdecl havok_body_description_initialize(void *);
void __cdecl havok_body_export_description(c_havok_body_motion_view const *, s_havok_body_motion_description *);
void __cdecl havok_body_import_description(c_havok_body_motion_view *, s_havok_body_motion_description const *);
c_contact_query_bounds_volume *__cdecl havok_box_volume_create(c_contact_query_bounds_info const *);
void __cdecl havok_box_description_initialize(void *);
void __cdecl havok_box_volume_export(c_havok_bounds_volume_snapshot const *, s_havok_bounds_volume_description *);
void __cdecl havok_box_volume_import(c_havok_box_volume_writer *, void const *);
c_havok_type_descriptor *__cdecl havok_type_descriptor_create(s_havok_type_descriptor_settings const &);
void __cdecl havok_type_description_construct(s_havok_type_description_words *);
void __cdecl havok_type_descriptor_get_description(c_havok_type_descriptor_values const *, s_havok_type_description *);
c_havok_swept_shape *__cdecl havok_swept_shape_create_from_settings(s_havok_swept_shape_description const &);
void __cdecl havok_sweep_settings_construct(void *);
void __cdecl havok_swept_shape_export_settings(c_havok_swept_shape_values_view const *, s_havok_swept_shape_values *);
void __cdecl havok_swept_shape_apply_settings(c_havok_swept_shape *, s_havok_sweep_settings const *);
c_havok_collision_group_filter *__cdecl havok_mask_filter_create(s_havok_mask_filter_description const &);
void __cdecl havok_mask_filter_init_settings(void *);
void __cdecl havok_mask_filter_export_settings(c_havok_mask_filter_view const *, s_havok_mask_filter_settings *);
void __cdecl havok_mask_filter_apply_settings(c_havok_mask_filter_view *, const s_havok_mask_filter_settings *);
c_havok_single_child_shape *__cdecl havok_child_wrapper_create(s_havok_child_wrapper_info const &);
void __cdecl havok_child_wrapper_initialize_info(void *);
void __cdecl havok_child_wrapper_export(c_havok_rounded_shape_view const *, s_havok_rounded_shape_values *);
c_havok_allocated_triangle *__cdecl havok_triangle_type_create(s_havok_triangle_creation_info const &);
void __cdecl havok_triangle_type_init_description(void *);
void __cdecl havok_triangle_type_get_description(c_havok_triangle_description_source const *, s_havok_triangle_description *);
c_shape_library_base_a *__cdecl havok_tree_type_create(s_havok_tree_shape_description const &);
void __cdecl havok_tree_type_init_description(void *);
void __cdecl havok_tree_type_get_description(c_havok_tree_shape_source_view const *, s_havok_tree_shape_values *);
s_havok_paired_shape *__cdecl havok_paired_shape_create(s_havok_paired_shape_info const &);
void __cdecl havok_paired_shape_init_description(void *);
void __cdecl havok_paired_shape_get_description(c_havok_paired_shape_source const *, s_havok_paired_shape_description *);
c_havok_allocated_box *__cdecl havok_box_type_create(s_havok_rounded_primitive_settings const &);
void __cdecl havok_box_type_init_description(void *);
void __cdecl havok_box_type_get_description(c_havok_box_description_source const *, s_havok_box_description *);

// Retail startup 0x378b60 passes these operations to the descriptor at g_havok_descriptor_type.
extern descriptor_callback const g_havok_type_descriptor_callback_table[6] =
{
	(descriptor_callback)havok_type_descriptor_create,
	(descriptor_callback)havok_type_description_construct,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_type_descriptor_get_description,
	(descriptor_callback)callback_empty,
	0
};

// Retail startup 0x378bc0 passes these operations to the descriptor at g_havok_swept_shape_type.
extern descriptor_callback const g_havok_swept_shape_callback_table[6] =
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

c_havok_allocated_capsule *__cdecl havok_capsule_type_create(s_havok_rounded_primitive_settings const &);
void __cdecl havok_capsule_type_init_description(void *);
void __cdecl havok_capsule_type_get_description(c_havok_capsule_source_view const *, s_havok_capsule_values *);
void __cdecl havok_capsule_type_set_description(c_havok_capsule_target_view *, s_havok_capsule_input const *);

// Retail startup at 0x378cb0 uses these operations for the two-point shape.
extern descriptor_callback const g_havok_capsule_callback_table[6] =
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

c_havok_allocated_sphere *__cdecl havok_sphere_type_create(s_havok_rounded_primitive_settings const &);
void __cdecl havok_sphere_type_init_description(void *);
void __cdecl havok_sphere_type_get_description(c_havok_sphere_source_view const *, s_havok_rounded_shape_values *);

// Retail startup at 0x378cf0 uses these operations for the radius-only shape.
extern descriptor_callback const g_havok_sphere_callback_table[6] =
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

c_havok_transform_shape *__cdecl havok_transform_type_create(s_havok_transform_shape_input const &);
void __cdecl havok_transform_type_init_description(void *);
void __cdecl havok_transform_type_get_description(c_havok_transform_shape_view const *, s_havok_transform_shape_values *);

// Retail startup at 0x378d20 uses these operations for the transformed child shape.
extern descriptor_callback const g_havok_transform_shape_callback_table[6] =
{
	(descriptor_callback)havok_transform_type_create,
	(descriptor_callback)havok_transform_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_transform_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x378d60 passes these operations to the descriptor at g_havok_mask_filter_type.
extern descriptor_callback const g_havok_mask_filter_callback_table[6] =
{
	(descriptor_callback)havok_mask_filter_create,
	(descriptor_callback)havok_mask_filter_init_settings,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_mask_filter_export_settings,
	(descriptor_callback)havok_mask_filter_apply_settings,
	0
};

// Retail startup 0x378dd0 passes these operations to the descriptor at g_havok_child_wrapper_type.
extern descriptor_callback const g_havok_child_wrapper_callback_table[6] =
{
	(descriptor_callback)havok_child_wrapper_create,
	(descriptor_callback)havok_child_wrapper_initialize_info,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_child_wrapper_export,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x378e40 passes these operations to the descriptor at g_havok_multisphere_type.
extern descriptor_callback const g_havok_multisphere_callback_table[6] =
{
	(descriptor_callback)havok_multisphere_type_create,
	(descriptor_callback)havok_multisphere_type_init_description,
	(descriptor_callback)havok_multisphere_type_release_description,
	(descriptor_callback)havok_multisphere_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x378e80 passes these operations to the descriptor at g_havok_triangle_type.
extern descriptor_callback const g_havok_triangle_callback_table[6] =
{
	(descriptor_callback)havok_triangle_type_create,
	(descriptor_callback)havok_triangle_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_triangle_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x378ec0 passes these operations to the descriptor at g_havok_convex_hull_type.
extern descriptor_callback const g_havok_convex_hull_callback_table[6] =
{
	(descriptor_callback)havok_hull_type_create,
	(descriptor_callback)havok_hull_type_init_description,
	(descriptor_callback)havok_hull_type_release_description,
	(descriptor_callback)havok_hull_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x378f00 passes these operations to the descriptor at g_havok_shape_list_type.
extern descriptor_callback const g_havok_shape_list_callback_table[6] =
{
	(descriptor_callback)havok_shape_list_create,
	(descriptor_callback)havok_shape_list_init_description,
	(descriptor_callback)havok_shape_list_release_description,
	(descriptor_callback)havok_shape_list_export_description,
	(descriptor_callback)havok_shape_list_apply_description,
	0
};

// Retail startup 0x378f70 passes these operations to the descriptor at g_havok_tree_shape_type.
extern descriptor_callback const g_havok_tree_shape_callback_table[6] =
{
	(descriptor_callback)havok_tree_type_create,
	(descriptor_callback)havok_tree_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_tree_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x378fb0 passes these operations to the descriptor at g_havok_paired_shape_type.
extern descriptor_callback const g_havok_paired_shape_callback_table[6] =
{
	(descriptor_callback)havok_paired_shape_create,
	(descriptor_callback)havok_paired_shape_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_paired_shape_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x378ff0 passes these operations to the descriptor at g_havok_box_shape_type.
extern descriptor_callback const g_havok_box_shape_callback_table[6] =
{
	(descriptor_callback)havok_box_type_create,
	(descriptor_callback)havok_box_type_init_description,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_box_type_get_description,
	(descriptor_callback)havok_shape_apply_user_value,
	0
};

// Retail startup 0x3790a0 passes these operations to the descriptor at g_havok_transform_volume_type.
extern descriptor_callback const g_havok_transform_volume_callback_table[6] =
{
	(descriptor_callback)havok_transform_volume_create,
	(descriptor_callback)havok_transform_volume_info_construct,
	(descriptor_callback)havok_description_release_properties,
	(descriptor_callback)havok_placed_shape_get_description,
	(descriptor_callback)havok_placed_shape_apply_description,
	0
};

// Retail startup 0x3790d0 passes these operations to the descriptor at g_havok_world_type.
extern descriptor_callback const g_havok_world_callback_table[6] =
{
	(descriptor_callback)havok_world_create_from_description,
	(descriptor_callback)havok_world_settings_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_world_export_settings,
	(descriptor_callback)havok_world_apply_settings,
	(descriptor_callback)havok_world_collect_references
};

// Retail startup 0x379110 passes these operations to the descriptor at g_havok_rigid_body_type.
extern descriptor_callback const g_havok_rigid_body_callback_table[6] =
{
	(descriptor_callback)havok_rigid_body_create,
	(descriptor_callback)havok_body_description_initialize,
	(descriptor_callback)havok_description_release_properties,
	(descriptor_callback)havok_body_export_description,
	(descriptor_callback)havok_body_import_description,
	0
};

// Retail startup 0x379150 passes these operations to the descriptor at g_havok_box_volume_type.
extern descriptor_callback const g_havok_box_volume_callback_table[6] =
{
	(descriptor_callback)havok_box_volume_create,
	(descriptor_callback)havok_box_description_initialize,
	(descriptor_callback)havok_description_release_properties,
	(descriptor_callback)havok_box_volume_export,
	(descriptor_callback)havok_box_volume_import,
	0
};

// These descriptors have static storage supplied by their getters. Construct
// the descriptor there and run its destructor on the same storage at exit.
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
struct c_component_joint_snapshot_3;
struct c_component_joint_snapshot_4;
struct c_component_joint_snapshot_5;
struct s_havok_joint_factory_descriptor;
struct s_havok_joint_class_record;
struct s_havok_hinge_description;
struct s_havok_limited_hinge_description;
struct s_havok_ragdoll_description;
struct s_havok_deactivator_class;
struct s_havok_deactivation_settings;

extern s_havok_joint_class_record g_havok_ragdoll_type;
extern s_havok_joint_class_record g_havok_limited_hinge_type;
extern s_havok_joint_class_record g_havok_hinge_type;
extern s_havok_joint_factory_descriptor g_havok_ball_socket_type;
extern s_havok_deactivator_class g_havok_motion_deactivator_type;
extern s_havok_joint_factory_descriptor g_havok_spring_type;
extern s_havok_joint_factory_descriptor g_havok_prismatic_type;
extern unsigned char g_havok_shared_deactivator_type[40];

c_havok_ragdoll *__cdecl havok_ragdoll_create(s_havok_ragdoll_description const *);
void __cdecl havok_ragdoll_description_initialize(void *);
void __cdecl havok_ragdoll_export_description(c_havok_ragdoll const *, s_havok_ragdoll_description *);
void __cdecl havok_import_ragdoll(c_havok_ragdoll *, s_havok_ragdoll_description const *);
c_havok_limited_hinge *__cdecl havok_limited_hinge_create(s_havok_limited_hinge_description const *);
void __cdecl havok_limited_hinge_description_initialize(void *);
void __cdecl havok_limited_hinge_export(c_havok_limited_hinge const *, s_havok_limited_hinge_description *);
void __cdecl havok_import_limited_hinge(c_havok_limited_hinge *, s_havok_limited_hinge_description const *);
c_havok_hinge *__cdecl havok_hinge_create(s_havok_hinge_description const *);
void __cdecl havok_hinge_description_initialize(void *);
void __cdecl havok_hinge_export_description(c_havok_hinge const *, s_havok_hinge_description *);
void __cdecl havok_import_hinge(c_havok_hinge *, s_havok_hinge_description const *);
c_havok_ball_socket *__cdecl havok_ball_socket_create(c_component_joint_snapshot_4 const *);
void __cdecl havok_ball_socket_description_initialize(void *);
void __cdecl havok_ball_socket_export(c_havok_ball_socket *, c_component_joint_snapshot_4 *);
void __cdecl havok_ball_socket_import(c_havok_ball_socket *, c_component_joint_snapshot_4 const *);
c_havok_motion_deactivator *__cdecl havok_deactivator_create(s_havok_deactivation_settings const *);
void __cdecl havok_deactivator_settings_initialize(void *);
void __cdecl havok_deactivator_export_settings(c_havok_motion_deactivator *, s_havok_deactivation_settings *);
void __cdecl havok_deactivator_import_settings(c_havok_motion_deactivator *, s_havok_deactivation_settings const *);
c_havok_spring *__cdecl havok_spring_create(c_component_joint_snapshot_3 const *);
void __cdecl havok_spring_description_initialize(void *);
void __cdecl havok_spring_export_description(c_havok_spring *, c_component_joint_snapshot_3 *);
void __cdecl havok_spring_import_description(c_havok_spring *, c_component_joint_snapshot_3 const *);
c_havok_prismatic *__cdecl havok_prismatic_joint_create(c_component_joint_snapshot_5 const *);
void __cdecl havok_prismatic_description_initialize(void *);
void __cdecl havok_prismatic_export_description(c_havok_prismatic *, c_component_joint_snapshot_5 *);
void __cdecl havok_prismatic_import_description(c_havok_prismatic *, c_component_joint_snapshot_5 const *);
c_havok_shared_deactivator *__cdecl havok_deactivator_create_no_sleep();
void __cdecl havok_construct_constraint_aggregate(void *);

// Startup at 0x379190 installs the operations in the descriptor at g_havok_ragdoll_type.
extern descriptor_callback const g_havok_ragdoll_callback_table[6] =
{
	(descriptor_callback)havok_ragdoll_create,
	(descriptor_callback)havok_ragdoll_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_ragdoll_export_description,
	(descriptor_callback)havok_import_ragdoll,
	0
};
static c_descriptor_registration<s_havok_joint_class_record, g_havok_ragdoll_type>
	g_ragdoll_registration(g_havok_joint_base_type, g_havok_ragdoll_callback_table, 0x90);

// Startup at 0x3791d0 installs the operations in the descriptor at g_havok_limited_hinge_type.
extern descriptor_callback const g_havok_limited_hinge_callback_table[6] =
{
	(descriptor_callback)havok_limited_hinge_create,
	(descriptor_callback)havok_limited_hinge_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_limited_hinge_export,
	(descriptor_callback)havok_import_limited_hinge,
	0
};
static c_descriptor_registration<s_havok_joint_class_record, g_havok_limited_hinge_type>
	g_limited_hinge_registration(g_havok_joint_base_type, g_havok_limited_hinge_callback_table, 0x90);

// Startup at 0x379210 installs the operations in the descriptor at g_havok_hinge_type.
extern descriptor_callback const g_havok_hinge_callback_table[6] =
{
	(descriptor_callback)havok_hinge_create,
	(descriptor_callback)havok_hinge_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_hinge_export_description,
	(descriptor_callback)havok_import_hinge,
	0
};
static c_descriptor_registration<s_havok_joint_class_record, g_havok_hinge_type>
	g_hinge_registration(g_havok_joint_base_type, g_havok_hinge_callback_table, 0x60);

// Startup at 0x379250 installs the operations in the descriptor at g_havok_ball_socket_type.
extern descriptor_callback const g_havok_ball_socket_callback_table[6] =
{
	(descriptor_callback)havok_ball_socket_create,
	(descriptor_callback)havok_ball_socket_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_ball_socket_export,
	(descriptor_callback)havok_ball_socket_import,
	0
};
static c_descriptor_registration<s_havok_joint_factory_descriptor, g_havok_ball_socket_type>
	g_ball_socket_registration(g_havok_joint_base_type, g_havok_ball_socket_callback_table, 0x30);

// Startup at 0x379290 installs the operations in the descriptor at g_havok_motion_deactivator_type.
extern descriptor_callback const g_havok_motion_deactivator_callback_table[6] =
{
	(descriptor_callback)havok_deactivator_create,
	(descriptor_callback)havok_deactivator_settings_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_deactivator_export_settings,
	(descriptor_callback)havok_deactivator_import_settings,
	0
};
static c_descriptor_registration<s_havok_deactivator_class, g_havok_motion_deactivator_type>
	g_motion_limits_registration(g_havok_entity_deactivator_type, g_havok_motion_deactivator_callback_table, 0x14);

// Startup at 0x3792d0 installs the operations in the descriptor at g_havok_spring_type.
extern descriptor_callback const g_havok_spring_callback_table[6] =
{
	(descriptor_callback)havok_spring_create,
	(descriptor_callback)havok_spring_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_spring_export_description,
	(descriptor_callback)havok_spring_import_description,
	0
};
static c_descriptor_registration<s_havok_joint_factory_descriptor, g_havok_spring_type>
	g_spring_registration(g_havok_joint_base_type, g_havok_spring_callback_table, 0x40);

// Startup at 0x379310 installs the operations in the descriptor at g_havok_prismatic_type.
extern descriptor_callback const g_havok_prismatic_joint_callback_table[6] =
{
	(descriptor_callback)havok_prismatic_joint_create,
	(descriptor_callback)havok_prismatic_description_initialize,
	(descriptor_callback)callback_empty,
	(descriptor_callback)havok_prismatic_export_description,
	(descriptor_callback)havok_prismatic_import_description,
	0
};
static c_descriptor_registration<s_havok_joint_factory_descriptor, g_havok_prismatic_type>
	g_prismatic_registration(g_havok_joint_base_type, g_havok_prismatic_joint_callback_table, 0xa0);

// Startup at 0x3795d0 installs the operations in the descriptor at g_havok_shared_deactivator_type.
extern descriptor_callback const g_havok_shared_deactivator_callback_table[6] =
{
	(descriptor_callback)havok_deactivator_create_no_sleep,
	(descriptor_callback)havok_construct_constraint_aggregate,
	(descriptor_callback)callback_empty,
	(descriptor_callback)callback_empty,
	(descriptor_callback)callback_empty,
	0
};
static c_descriptor_registration<unsigned char[40], g_havok_shared_deactivator_type>
	g_constraint_aggregate_registration(g_havok_entity_deactivator_type, g_havok_shared_deactivator_callback_table, 0x1);
