// stubs for lane C (0x1c0000..0x1cffff): callees outside the region that are
// not decompiled yet, and the library (Havok) functions the region calls
#include "base_definitions.h"
#include "havok_components.h"
#include "constraint_helpers_314090.h"
#include "joint_descriptions_312920.h"


class c_havok_component_removal_view
{
public:
 hkBool havok_world_remove_constraint(void *arg_0);
 void havok_body_remove_activation_listener(void *arg_0);
};

class c_2df9d0
{
public:
 virtual hkBool havok_mask_filter_test_bodies(void const *arg_0, void const *arg_1);
};

class c_2df8f0
{
public:
 virtual hkBool havok_filter_test_ray_child(void const *arg_0, void const *arg_1);
};

class c_2dfae0
{
public:
 virtual hkBool havok_mask_filter_test_ray(void const *arg_0, void const *arg_1);
};

class c_havok_collision_group_filter;

struct s_havok_world_settings
{
 s_havok_world_settings();
};

struct s_havok_world_option
{
 byte field_0;
};
class c_havok_island_listener;
class c_havok_world
{
public:
 c_havok_world(s_havok_world_settings const &arg_0, long arg_1);
 void havok_world_set_pair_filter(byte *arg_0);
 void havok_world_enable_contact_threshold(s_havok_world_option arg_0);
 void havok_world_disable_contact_threshold();
 void havok_world_set_collision_filter(c_havok_collision_group_filter *arg_0, s_havok_world_option arg_1);
 void havok_world_add_island_listener(c_havok_island_listener *arg_0);
};



struct s_havok_step_timing;
class c_havok_world_stepper
{
public:
 void havok_world_simulate_step(s_havok_step_timing const *arg_0);
};



class c_havok_world_listener_list
{
public:
	void detach(void *callback);
};



class c_havok_body_pair_filter;
struct s_havok_agent_dispatcher;
struct s_havok_pair_filter_view;
class c_havok_collision_world_view
{
public:
	c_havok_body_pair_filter *filter();
	byte unknown00[0xcc];
	s_havok_agent_dispatcher *dispatch;
	s_havok_pair_filter_view *filter_object;
};

#include "slot_owner.h"
#include "animation_playback_sampling.h"
#include "actor_shared_records.h"
#include "effect_new_from_impact.h"




/* slot handler callbacks of the region not decompiled yet (their handler
   structs hold their addresses) */

/* game functions outside the region called by the ai lifecycle callbacks */





/* the animation graph lookups (0x1d9000..0x1de000) */


/* the physics callees of the havok components */
struct s_havok_component;


/* callees of the slot handler callbacks (actor_shared_records.h) */






/* callees of the physics code (havok_world.cpp, havok_components.cpp) */









/* in the region, not decompiled yet */







/* the rigid body accessors of the havok components (havok_components.cpp) */




/* callees of ai.cpp's 0x1caa40 */



struct real_quaternion_transform;










class c_component_rotation
{
public:
	hkVector4 value;
	void set(hkRotation const &rotation);
};



#include "pair_filter_class.h"


#include <xmmintrin.h>
class c_world_callback_registration
{
public:
    void remove(void *callback);
};


struct c_contact_query_bounds_info { c_contact_query_bounds_info(); };
struct c_contact_query_transform_info { c_contact_query_transform_info(); };
class c_contact_query_bounds_volume
{
public:
    c_contact_query_bounds_volume(c_contact_query_bounds_info const *info);
};
#include "contact_volume_30bb50.h"
class c_contact_query_world
{
public:
    void *add(void *volume);
    void remove(void *volume);
};


class c_havok_abstract_allocator;
struct s_fixed_memory_statistics_16;
struct s_physics_pool_statistics;




struct s_physics_mass_array;
struct s_physics_mass;

class c_havok_reference_counted;


struct s_havok_sweep_settings
{
    byte field_0[8];
    long field_8;
    real field_c;
    real field_10;
    s_havok_sweep_settings();
};

class c_havok_swept_shape
{
public:
    byte field_0[4];
    word field_4;
    byte field_6[0x3a];
    c_havok_swept_shape(long arg_0, void *arg_1, real arg_2);
    void havok_swept_shape_set_settings(s_havok_sweep_settings const *arg_0);
};


struct c_shape_library_base_a
{
 c_shape_library_base_a(c_havok_reference_counted *arg_0, long arg_1);
};

#include "agent_table_2e5d50.h"












struct s_havok_body_description { s_havok_body_description(); };
class c_havok_rigid_body { public: c_havok_rigid_body(const s_havok_body_description *arg_0); };

struct s_havok_rotation_matrix
{
 void havok_rotation_multiply(hkRotation const *arg_0, hkRotation const *arg_1);
};



struct s_havok_body_contact_listeners { void havok_body_add_activation_listener(void *arg_0); };
struct s_havok_world_constraint_view { void *havok_world_add_constraint(void *arg_0); };
