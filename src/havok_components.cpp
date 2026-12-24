// @flags /O2 /Ob1 /arch:SSE /Gr
// The game's havok components, one for each object that has rigid bodies in Havok (a third-party physics
// library): how they are made and freed, how the game reads, moves and pushes their bodies, and how it keeps
// their joints, contacts and phantom overlaps.
#include "orientations_storage.h"
#include "slot_handler.h"
static __forceinline long real_to_long(real value);
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "havok_components.h"
#include <string.h>
#include <math.h>
#include <new>
#include <float.h>
#include "havok_reference.h"
#include "map_tags_and_load_progress.h"
#include "normalize3d.h"
#include "vector_products.h"
#include "havok_joint_types.h"
#include "havok_joint_descriptions.h"

void __cdecl havok_array_double_capacity(void *array, long element_size);

// Adds a joint to the component, without an impact. a is the type of the joint and b its index among the
// physics model's joints of that type. Both are read through their addresses to match the original's code.
// @retail 0x1d0150
void havok_component_add_constraint(s_havok_component *component, s_havok_contact_entities *contact, short a, short b)
{
	short const *a_reference = &a;
	short const *b_reference = &b;
	s_havok_component_element0c entry;
	entry.constraint_type = *a_reference;
	entry.definition_index = *b_reference;
	entry.impact_index = NONE;
	entry.contact = contact;
	s_havok_array0c *array = &component->constraints;
	if (array->size == (array->capacity_and_flags & 0x7fffffff))
		havok_array_double_capacity(array, sizeof(entry));
	s_havok_component_element0c *destination = &array->data[array->size++];
	*destination = entry;
}

struct s_component_object_transform_view
{
	long definition_index;
};

struct s_component_transform_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_component_object_transform_view *object;
};

struct s_component_transform_definition
{
	byte unknown00[0x38];
	long model_index;
};

struct s_component_transform_model
{
	byte unknown00[4];
	long render_model_index;
};

struct s_component_transform_node
{
	byte unknown00[0x28];
	transform4x3f transform;
	byte unknown5c[4];
};

struct s_component_transform_render_model
{
	byte unknown00[0x4c];
	s_component_transform_node *nodes;
};

bool __stdcall biped_get_lunge_height_offset(long object_index, real *offset);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);
transform4x3f *object_compute_world_transform(long object_index, transform4x3f *matrix);
void havok_component_body_to_object(s_havok_component *component, transform4x3f const *matrix, transform4x3f *result);

// Gives the matrix of the object as its main rigid body has it, or its current matrix when it has no main
// body.
// @retail 0x1d4360
void havok_component_object_matrix_get(s_havok_component *component, transform4x3f *result)
{
	transform4x3f matrix;
	short index = havok_component_main_rigid_body_index_get(component);
	if (index != NONE)
	{
		component->rigid_body_matrix_get(index, &matrix);
	}
	else
	{
		object_compute_world_transform(component->object_index, &matrix);
	}
	havok_component_body_to_object(component, &matrix, result);
}

// Turns the matrix of the main body into that of the object. A biped with a single body is raised by its
// lunge height offset; an object whose main body drives a node of the model gets the transform of that node
// applied.
// @retail 0x1d43d0
void havok_component_body_to_object(s_havok_component *component, transform4x3f const *matrix, transform4x3f *result)
{
	transform4x3f *const *result_reference = &result;
	result = *result_reference;
	if (TEST_FIELD_BIT(component->is_single_root_body))
	{
		*result = *matrix;
		long object_index = component->object_index;
		if ((1 << ((s_component_transform_header *)g_object_headers->data)[object_index & 0xffff].type) & 1)
		{
			real offset;
			if (biped_get_lunge_height_offset(object_index, &offset))
				result->position.z += offset;
		}
	}
	else if (havok_component_main_rigid_body_index_get(component) != NONE)
	{
		*result = *matrix;
		if (component->main_body_node_index != NONE)
		{
			s_component_object_transform_view *object = ((s_component_transform_header *)g_object_headers->data)[component->object_index & 0xffff].object;
			s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
			s_component_transform_model *model = (s_component_transform_model *)g_tag_instances[definition->model_index & 0xffff].bytes;
			s_component_transform_render_model *render_model = (s_component_transform_render_model *)g_tag_instances[model->render_model_index & 0xffff].bytes;
			matrix4x3_concatenate(result, &render_model->nodes[component->main_body_node_index].transform, result);
		}
	}
	else
	{
		*result = *matrix;
	}
}

struct s_component_constraint_view
{
	short index;
	byte unknown02[2];
	long key;
	long impact_index;
	long surface_index;
	short material_a;
	short material_b;
	long component_b;
	long object_index;
	byte unknown1c[0x38 - 0x1c];
	real impulse;
	real friction;
	real restitution;
	char surface_flags;
	char rigid_body_index_a;
	char rigid_body_index_b;
	byte unknown47;
};

extern long *g_havok_scenery_map;

// Fills in a new contact of entity_a with entity_b, without an impact or impulse. index is the contact's id
// in the physics library, value0c the surface index, value44 the surface flags, value3c the friction and
// value40 the restitution. key names the part of the level that was hit, NONE for an object. Its top three
// bits are the kind of that part, and 3 and 4 are scenery, whose object g_havok_scenery_map gives.
// @retail 0x1cf400
void havok_component_contact_initialize(s_component_constraint_view *entry, short index, long value0c, long key,
	hkEntity *entity_a, hkEntity *entity_b, long object_index, char value44, real value3c, real value40,
	short material_a, short material_b)
{
	entry->index = index;
	entry->key = key;
	entry->impact_index = NONE;
	entry->surface_index = value0c;
	entry->material_a = material_a;
	entry->material_b = material_b;
	entry->component_b = havok_entity_property_get(entity_b, HAVOK_PROPERTY_COMPONENT_INDEX);
	long owner_index;
	if (key != NONE)
	{
		long mapped_index = NONE;
		long key_index = key & 0xffff;
		long type = (dword)key >> 29;
		if (type == 3 || type == 4)
			mapped_index = g_havok_scenery_map[key_index];
		owner_index = mapped_index;
	}
	else
		owner_index = object_index;
	entry->object_index = owner_index;
	entry->impulse = 0.0f;
	entry->friction = value3c;
	entry->restitution = value40;
	entry->surface_flags = value44;
	entry->rigid_body_index_a = (char)havok_entity_property_get(entity_a, HAVOK_PROPERTY_2002);
	entry->rigid_body_index_b = (char)havok_entity_property_get(entity_b, HAVOK_PROPERTY_2002);
}

struct s_component_property_view
{
	byte unknown00[4];
	dword flags;
	byte unknown08[0x1a - 8];
	byte phantom_activity;
	byte phantom_speed_ratio;
	bool havok_component_query_phantom_activity(long key, bool *positive, real *value) const;
};

// Gives a value of the component's phantoms by its key: whether they are switched on (flag 0x2000), or the
// speed ratio or the activity, both from 0 to 1. Returns false for any other key. positive tells if the value
// is above 0.
// @retail 0x1d3550
bool s_component_property_view::havok_component_query_phantom_activity(long key, bool *positive, real *value) const
{
	bool found = true;
	real result;
	switch (key)
	{
	case 0xa000693:
		result = (flags & 0x2000) ? 1.0f : 0.0f;
		*value = result;
		break;
	case 0xd000691:
		result = phantom_speed_ratio * (1.0f / 255.0f);
		*value = result;
		break;
	case 0xd000692:
		result = phantom_activity * (1.0f / 255.0f);
		*value = result;
		break;
	default:
		found = false;
		break;
	}
	if (found)
	{
		*positive = *value > 0.0f;
	}
	return found;
}

// Returns the bytes that the component's arrays take, and the share of each. constraints gets the share of
// the contacts, counted by size and not by capacity, and contacts that of the joints. A list of more than
// four model bodies is added to the share of the rigid bodies, rounded up to a multiple of four bytes.
// @retail 0x1d3880
long havok_component_memory_usage_get(s_havok_component const *component, long *constraints, long *bodies, long *contacts, long *other)
{
	*constraints = component->contacts.size * sizeof(s_havok_component_element48);
	*contacts = (component->constraints.capacity_and_flags & 0x7fffffff) * sizeof(s_havok_component_element0c);
	s_havok_array08 *overlaps = component->phantom_overlaps;
	long capacity = (long)overlaps;
	if (overlaps)
		capacity = overlaps->capacity_and_flags & 0x7fffffff;
	*other = capacity * sizeof(s_havok_component_element08);
	*bodies = (component->rigid_bodies.capacity_and_flags & 0x7fffffff) * sizeof(s_havok_component_rigid_body);
	for (long i = 0; i < component->rigid_bodies.size; i++)
	{
		long count = component->rigid_bodies.data[i].node_count;
		if (count > 4)
			*bodies += ((count + 3) >> 2) * 4;
	}
	long constraints_size = *constraints;
	long bodies_size = *bodies;
	long contacts_size = *contacts;
	long other_size = *other;
	return constraints_size + bodies_size + contacts_size + other_size;
}

inline bool havok_entity_property_exists(hkEntity const *entity, dword key)
{
	long i;

	for (i = 0; i < entity->m_property_count; i++)
	{
		if (entity->m_properties[i].m_key == key)
		{
			return true;
		}
	}
	return false;
}

// Makes the array of the components, with room for 0x200.
// @retail 0x1cec30
void havok_components_initialize(void)
{
	g_havok_components = data_new_inlined("havok components", 0x200, sizeof(s_havok_component), 4, g_memory_virtual_allocator);
}

// @retail 0x1cf280
long havok_entity_component_index_get(hkEntity const *entity)
{
	return havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
}

// @retail 0x1cf2b0
void havok_entity_component_index_set(hkEntity *entity, long component_index)
{
	if (havok_entity_property_exists(entity, HAVOK_PROPERTY_COMPONENT_INDEX))
	{
		entity->entity_property_erase(HAVOK_PROPERTY_COMPONENT_INDEX);
	}
	entity->entity_property_put(HAVOK_PROPERTY_COMPONENT_INDEX, *(s_havok_property_word const *)&component_index);
}

// The index of a body in its component.
// @retail 0x1cf300
long havok_entity_property_2002_get(hkEntity const *entity)
{
	return havok_entity_property_get(entity, HAVOK_PROPERTY_2002);
}

// @retail 0x1cf330
void havok_entity_property_2002_set(hkEntity *entity, s_havok_property_word value)
{
	if (havok_entity_property_exists(entity, HAVOK_PROPERTY_2002))
	{
		entity->entity_property_erase(HAVOK_PROPERTY_2002);
	}
	entity->entity_property_put(HAVOK_PROPERTY_2002, value);
}

// The address of the velocity that a moving surface gives a body, 0 for none.
// @retail 0x1cf380
long __cdecl havok_entity_property_2003_get(hkEntity const *entity)
{
	return havok_entity_property_get(entity, HAVOK_PROPERTY_2003);
}

// @retail 0x1cf3b0
void havok_entity_property_2003_set(hkEntity *entity, long value)
{
	if (havok_entity_property_exists(entity, HAVOK_PROPERTY_2003))
	{
		entity->entity_property_erase(HAVOK_PROPERTY_2003);
	}
	entity->entity_property_put(HAVOK_PROPERTY_2003, *(s_havok_property_word const *)&value);
}

// Sets up an empty component. The last impact lies 0.35 seconds before the start of the game, so that it does
// not count as a recent one.
// @retail 0x1cf950
void s_havok_component::initialize(long object_index)
{
	s_havok_component *component = this;

	component->flags = 0;
	component->object_index = object_index;
	component->unknown0c = NONE;
	component->last_impact_time = -real_to_long(g_game_time_globals->ticks_per_second * 0.35f);
	component->main_rigid_body_index = NONE;
	component->main_body_node_index = NONE;
	component->impact_list_index = NONE;
	component->recent_impact_speed = 0.0f;
	component->phantom_activity = false;
	component->phantom_speed_ratio = false;
	component->maximum_body_level = false;
	s_havok_array60 *bodies = &component->rigid_bodies;
	bodies->data = NULL;
	bodies->size = 0;
	bodies->capacity_and_flags = 0x80000000;
	s_havok_array0c *contacts = &component->constraints;
	contacts->data = NULL;
	contacts->size = 0;
	contacts->capacity_and_flags = 0x80000000;
	s_havok_array48 *constraints = &component->contacts;
	constraints->data = NULL;
	constraints->size = 0;
	constraints->capacity_and_flags = 0x80000000;
	component->phantom_overlaps = NULL;
	component->rigid_body = NULL;
	component->query_bounds_volume = 0;
}

// Moves the time of the last impact back so that it counts as recent (within 0.35 seconds) only in this tick.
// @retail 0x1cfe30
void havok_component_unknown10_expire(s_havok_component *component)
{
	long game_time = g_game_time_globals->game_time;
	long ticks = real_to_long(g_game_time_globals->ticks_per_second * 0.35f);
	component->last_impact_time = game_time - ticks + 1;
}

// Makes the component of an object, still without bodies, and counts the object in g_havok_object_count.
// @retail 0x1cf0b0
long havok_component_new(long object_index)
{
	s_record_pool *components = g_havok_components;
	long component_index = record_pool_allocate(components);
	s_havok_component *component = &((s_havok_component *)components->data)[component_index & 0xffff];
	if (component)
	{
		component->initialize(object_index);
	}
	s_havok_object *havok_object = havok_object_get(object_index);
	if (!TEST_FIELD_BIT(havok_object->havok_flag))
	{
		havok_object->havok_flag = 1;
		(*g_havok_object_count)++;
	}
	return component_index;
}

/* the object, its header and definition as havok_component_friction_get reads them */
struct s_havok_vehicle_definition
{
	byte unknown000[0x1ec];
	dword unknown1ec_0 : 19;
	dword disables_friction_when_driven : 1;
	dword unknown1ec_20 : 12;
};

struct s_havok_vehicle
{
	long definition_index;
	byte unknown004[0x134 - 0x4];
	dword unknown134_0 : 1;
	dword is_directly_controlled : 1;
	dword unknown134_2 : 30;
	byte unknown138[0x248 - 0x138];
	long driver_index;
};

struct s_havok_component_object_header
{
	short identifier;
	byte flags;
	byte type;
	byte unknown04[4];
	s_havok_vehicle *object;
};

struct s_havok_friction
{
	byte unknown00[8];
	real friction;
	long restitution;
};

struct s_havok_material
{
	byte unknown00[0x3c];
	real friction;
	long restitution;
};

// Gives a contact of the component the friction and restitution of a material. A vehicle whose definition
// says so has no friction while it has a driver or is directly controlled.
// @retail 0x1cf8b0
void havok_component_friction_get(s_havok_friction *result, long component_index, s_havok_material const *material)
{
	s_havok_component *component = &((s_havok_component *)g_havok_components->data)[component_index & 0xffff];
	s_havok_component_object_header *header = &((s_havok_component_object_header *)g_object_headers->data)[component->object_index & 0xffff];
	real friction;

	if (((1 << header->type) & 2) && TEST_FIELD_BIT(((s_havok_vehicle_definition *)g_tag_instances[header->object->definition_index & 0xffff].bytes)->disables_friction_when_driven) &&
		(header->object->driver_index != NONE || TEST_FIELD_BIT(header->object->is_directly_controlled)))
	{
		friction = 0.0f;
	}
	else
	{
		friction = material->friction;
	}
	result->friction = friction;
	result->restitution = material->restitution;
}

void havok_component_remove_from_world(s_havok_component *component);
void __stdcall havok_component_release_bodies(s_havok_component *component);

// Takes the component out of the world and releases its bodies and phantom overlaps.
// @retail 0x1cf9f0
s_havok_component::~s_havok_component()
{
	if (flags & 0x20)
	{
		havok_component_remove_from_world(this);
	}
	havok_component_release_bodies(this);
	if (phantom_overlaps)
	{
		delete phantom_overlaps;
		phantom_overlaps = NULL;
	}
}

// @retail 0x1cec80
void havok_components_dispose(void)
{
	s_record_pool_iterator iterator;

	iterator.data = g_havok_components;
	iterator.index = NONE;
	iterator.datum_index = NONE;
	while (data_iterator_next_inlined(&iterator))
	{
		havok_component_get(iterator.datum_index)->~s_havok_component();
	}
	g_havok_components->valid = false;
}

// Frees a component and takes its object out of g_havok_object_count.
// @retail 0x1cf220
void havok_component_delete(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	long object_index = component->object_index;
	s_havok_object *object;

	component->~s_havok_component();
	record_pool_release(g_havok_components, component_index);
	object = havok_object_get(object_index);
	if (TEST_FIELD_BIT(object->havok_flag))
	{
		object->havok_flag = 0;
		(*g_havok_object_count)--;
	}
}

// Moves the query volume that has the vehicle's shape (the component's rigid_body), if there is one, to a
// matrix.
// @retail 0x1cfac0
void havok_component_transform_set(s_havok_component *component, transform4x3f const *matrix)
{
	hkRigidBody *rigid_body = component->rigid_body;

	if (rigid_body)
	{
		hkTransform transform;
		hkVector4 translation;

		transform.m_rotation.m_col0.set(matrix->forward.i, matrix->forward.j, matrix->forward.k);
		transform.m_rotation.m_col1.set(matrix->left.i, matrix->left.j, matrix->left.k);
		transform.m_rotation.m_col2.set(matrix->up.i, matrix->up.j, matrix->up.k);
		translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
		transform.m_translation = translation;
		rigid_body->pose_write(transform);
	}
}

/* the object as havok_component_build_for_object reads it: its type, and what it passes to
   havok_object_set_velocity */
struct s_havok_component_owner
{
	byte unknown000[0x88];
	byte linear_velocity[0x94 - 0x88];
	byte angular_velocity[0xaa - 0x94];
	char type;
};

struct s_havok_component_owner_header
{
	short identifier;
	byte is_in_active_set : 1;
	byte flags1 : 7;
	byte type;
	byte unknown04[4];
	s_havok_component_owner *object;
};

void havok_component_build_crate_bodies(s_havok_component *component);
void havok_component_build_vehicle_bodies(s_havok_component *component);
long __stdcall havok_component_build_from_model(s_havok_component *component, bool a, bool b, bool c);
void havok_component_build_biped_bodies(s_havok_component *component);
void havok_component_build_creature_body(s_havok_component *component);
void havok_object_set_velocity(long object_index, void *a, void *b, bool c);

// Builds the bodies that the type of the object asks for (0 biped, 1 vehicle, 7 machine, 11 crate, 12
// creature) and gives them the object's velocities. The component keeps contacts from now on (flag 1); flag
// 0x80 marks a machine and flag 0x20000 an object in the active set.
// @retail 0x1cf120
void havok_component_build_for_object(long component_index)
{
	s_havok_component *component = havok_component_get(component_index);
	s_havok_component_owner_header *header = &((s_havok_component_owner_header *)g_object_headers->data)[component->object_index & 0xffff];
	s_havok_component_owner *object = header->object;
	bool flag = TEST_FIELD_BIT(header->is_in_active_set);

	long object_type = object->type;
	switch (object_type)
	{
	case 11:
		havok_component_build_crate_bodies(component);
		break;
	case 0:
		havok_component_build_biped_bodies(component);
		break;
	case 12:
		havok_component_build_creature_body(component);
		break;
	case 7:
		component->flags |= 0x80;
		component->maximum_body_level = havok_component_build_from_model(component, 0, 1, 0);
		break;
	case 1:
		havok_component_build_vehicle_bodies(component);
		break;
	default:
		__assume(0);
	}
	havok_object_set_velocity(component->object_index, object->linear_velocity, object->angular_velocity, 0);
	component->flags |= 1;
	if (flag)
	{
		component->flags |= 0x20000;
	}
	else
	{
		component->flags &= ~0x20000;
	}
}

static inline void make_vector3f(vector3f *vector, real i, real j, real k)
{
	vector->i = i;
	vector->j = j;
	vector->k = k;
}

static inline void vector3d_from_havok(vector3f *vector, hkVector4 const *havok)
{
	make_vector3f(vector, (*havok)(0), (*havok)(1), (*havok)(2));
}

static inline void havok_from_vector3d(hkVector4 *havok, vector3f const *vector)
{
	havok->set(vector->i, vector->j, vector->k);
}

static inline void havok_rigid_body_activate(hkRigidBody *rigid_body)
{
	if (!rigid_body->body_is_simulating().m_bool && rigid_body->m_simulation_island)
	{
		rigid_body->activate();
	}
}

// The matrix of a body in the world, with the component's own transform applied and a scale of 1.
// @retail 0x1d08e0
void s_havok_component::rigid_body_matrix_get(long rigid_body_index, transform4x3f *matrix)
{
	hkTransform transform;

	transform.set(havok_component_rigid_body_get(rigid_body_index, this)->m_motion->m_transform);

	if (TEST_FIELD_BIT(transformed))
	{
		transform.transform_compose_in_place(this->transform);
	}
	matrix->scale = 1.0f;
	vector3d_from_havok(&matrix->forward, &transform.m_rotation.m_col0);
	vector3d_from_havok(&matrix->left, &transform.m_rotation.m_col1);
	vector3d_from_havok(&matrix->up, &transform.m_rotation.m_col2);
	vector3d_from_havok((vector3f *)&matrix->position, &transform.m_translation);
}

// @retail 0x1d0870
void havok_component_rigid_body_position_get(long rigid_body_index, s_havok_component *component, point3f *position)
{
	if (TEST_FIELD_BIT(component->transformed))
	{
		transform4x3f matrix;

		component->rigid_body_matrix_get(rigid_body_index, &matrix);
		*position = matrix.position;
	}
	else
	{
		vector3d_from_havok((vector3f *)position, &havok_component_rigid_body_get(rigid_body_index, component)->m_motion->m_transform.m_translation);
	}
}

/* The inline forms of the two velocity functions below. The velocity of a fixed body is the zero vector. */
static inline void rigid_body_linear_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

static inline void rigid_body_angular_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

/* both velocities of one rigid body (the zero vector for a fixed one) */
static __forceinline void rigid_body_velocities_get(hkRigidBody *rigid_body, vector3f *linear_velocity, vector3f *angular_velocity)
{
	if (!rigid_body->m_fixed)
		vector3d_from_havok(linear_velocity, &rigid_body->m_motion->m_linear_velocity);
	else
		*linear_velocity = *g_real_math_zero_vector3d;
	if (!rigid_body->m_fixed)
		vector3d_from_havok(angular_velocity, &rigid_body->m_motion->m_angular_velocity);
	else
		*angular_velocity = *g_real_math_zero_vector3d;
}

// @retail 0x1d09d0
void havok_component_rigid_body_linear_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	/* The body is read through a pointer to the array at each use to match the original's code. */
	s_havok_array60 const *rigid_bodies = &component->rigid_bodies;

	if (!rigid_bodies->data[rigid_body_index].rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_bodies->data[rigid_body_index].rigid_body->m_motion->m_linear_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// @retail 0x1d0ad0
void havok_component_rigid_body_angular_velocity_get(s_havok_component *component, long rigid_body_index, vector3f *velocity)
{
	/* The body is read through a pointer to the array at each use to match the original's code. */
	s_havok_array60 const *rigid_bodies = &component->rigid_bodies;

	if (!rigid_bodies->data[rigid_body_index].rigid_body->m_fixed)
	{
		vector3d_from_havok(velocity, &rigid_bodies->data[rigid_body_index].rigid_body->m_motion->m_angular_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// The velocity of a body at a point of the world, zero for a fixed body.
// @retail 0x1d0a20
void havok_component_rigid_body_point_velocity_get(vector3f *velocity, long rigid_body_index, s_havok_component *component, point3f const *point)
{
    s_havok_component *const *component_reference = &component;
    s_havok_component *loaded_component = *component_reference;
	if (!havok_component_rigid_body_get(rigid_body_index, loaded_component)->m_fixed)
	{
		hkVector4 havok_point;
		hkVector4 havok_velocity;

		havok_from_vector3d(&havok_point, (vector3f const *)point);
		havok_component_rigid_body_get(rigid_body_index, loaded_component)->m_motion->getPointVelocity(havok_point, havok_velocity);
		vector3d_from_havok(velocity, &havok_velocity);
	}
	else
	{
		*velocity = *g_real_math_zero_vector3d;
	}
}

// The inertia of a body about the axes of the world.
// @retail 0x1d0b20
void s_havok_component::rigid_body_inertia_get(long rigid_body_index, matrix3x3 *inertia)
{
	hkRotation havok_inertia;

	havok_component_rigid_body_get(rigid_body_index, this)->m_motion->getInertiaWorld(havok_inertia);
	vector3d_from_havok(&inertia->forward, &havok_inertia.m_col0);
	vector3d_from_havok(&inertia->left, &havok_inertia.m_col1);
	vector3d_from_havok(&inertia->up, &havok_inertia.m_col2);
}

#define MAX(a, b) ((a) > (b) ? (a) : (b))

// The mass of a body, at least 1. A body whose inverse mass is 0 gets 1 too.
// @retail 0x1d0bb0
real s_havok_component::rigid_body_mass_get(long rigid_body_index)
{
	return MAX(1.0f, havok_component_rigid_body_get(rigid_body_index, this)->m_motion->getMass());
}

// @retail 0x1d0c00
inline bool s_havok_component::rigid_body_keyframed(long rigid_body_index)
{
	return havok_component_rigid_body_get(rigid_body_index, this)->m_motion->kind_code() == 6;
}

// Wakes a body and sets its velocity. A fixed body is left alone.
// @retail 0x1d0dd0
void havok_component_rigid_body_linear_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);

	if (!rigid_body->m_fixed)
	{
		hkVector4 havok_velocity;

		havok_from_vector3d(&havok_velocity, velocity);
		havok_rigid_body_activate(rigid_body);
		rigid_body->m_motion->setLinearVelocity(havok_velocity);
	}
}

// The same for the angular velocity. A component whose bodies cannot turn is left alone too. The body is read
// through pointers and references to match the original's code.
// @retail 0x1d0e50
void havok_component_rigid_body_angular_velocity_set(long rigid_body_index, s_havok_component *component, vector3f const *velocity)
{
	s_havok_component *const *component_reference = &component;
	component = *component_reference;
	if (!TEST_FIELD_BIT(component->is_rotation_locked))
	{
		hkRigidBody *const *rigid_body_slot = &component->rigid_bodies.data[rigid_body_index].rigid_body;
		hkRigidBody *const *const &kept_slot = rigid_body_slot;
		bool fixed = (*kept_slot)->m_fixed;
		bool const &kept_fixed = fixed;
		if (!kept_fixed)
		{
			hkVector4 havok_velocity;
			hkRigidBody *rigid_body;

			havok_from_vector3d(&havok_velocity, velocity);
			rigid_body = *kept_slot;
			havok_rigid_body_activate(rigid_body);
			rigid_body->m_motion->setAngularVelocity(havok_velocity);
		}
	}
}

/* Adds a velocity to that of a body, by an impulse of the velocity times the mass. A member function to match
   the original's code. */
// @retail 0x1d10b0
void s_havok_component::rigid_body_linear_velocity_add(long rigid_body_index, vector3f const *velocity)
{
	hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, this);
	hkVector4 impulse;
	real mass;

	havok_from_vector3d(&impulse, velocity);
	mass = rigid_body->m_motion->getMass();
	__m128 mass4 = _mm_set_ss(mass);
	impulse.m_quad = _mm_mul_ps(_mm_shuffle_ps(mass4, mass4, 0), impulse.m_quad);
	havok_rigid_body_activate(rigid_body);
	rigid_body->m_motion->applyLinearImpulse(impulse);
}

// @retail 0x1d1c10
bool havok_component_any_rigid_body_active(s_havok_component *component)
{
	bool result = false;
	long rigid_body_index;

	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		if (havok_component_rigid_body_get(rigid_body_index, component)->body_is_simulating().m_bool)
		{
			result = true;
			break;
		}
	}
	return result;
}

// Wakes all bodies of a component that is in the world.
// @retail 0x1d1c60
void havok_component_rigid_bodies_activate(s_havok_component *component)
{
	if (TEST_FIELD_BIT(component->is_in_world))
	{
		long rigid_body_index;

		for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
		{
			havok_component_rigid_body_get(rigid_body_index, component)->activate();
		}
	}
}

// Tells whether the component has a main body that is neither keyframed (motion kind 6) nor fixed.
// @retail 0x1d1ca0
bool havok_component_main_rigid_body_movable(s_havok_component *component)
{
	long rigid_body_index = havok_component_main_rigid_body_index_get(component);
	bool result = false;

	if (rigid_body_index != NONE)
	{
		result = havok_component_rigid_body_get(rigid_body_index, component)->m_motion->kind_code() != 6 &&
			!havok_component_rigid_body_get(rigid_body_index, component)->m_fixed;
	}
	return result;
}

/* wakes the body, and moves it unless it is fixed and in a world */
// @retail 0x1d8e80
void hkRigidBody::motion_transform_set(hkTransform const &transform)
{
	havok_rigid_body_activate(this);
	if (!m_fixed || !m_world)
	{
		m_motion->pose_write(transform);
	}
}

void havok_component_remove_from_world(s_havok_component *component);
void havok_component_add_to_world(s_havok_component *component);

/* Moves a body so that it has the given transform once the component's own is applied. To move a fixed body,
   the component leaves the world and enters it again. The callers use the member form in
   include/havok_components.h to match the original's code. */
// @retail 0x1d0cf0
void havok_component_rigid_body_transform_set(long rigid_body_index, s_havok_component *component, hkTransform const *transform)
{
	hkTransform local;

	local.set(*transform);
	if (TEST_FIELD_BIT(component->transformed))
	{
		hkTransform inverse;

		inverse.transform_set_to_inverse(component->transform);
		local.transform_compose_in_place(inverse);
	}
	hkRigidBody *body = component->rigid_bodies[rigid_body_index].rigid_body;
	if (body->m_fixed && TEST_FIELD_BIT(component->is_in_world))
	{
		havok_component_remove_from_world(component);
		havok_component_rigid_body_get(rigid_body_index, component)->motion_transform_set(local);
		havok_component_add_to_world(component);
	}
	else
	{
		body->motion_transform_set(local);
	}
}

/* a matrix of the game as a transform of the physics library, without its scale */
PRIVATE inline void component_matrix_frame(transform4x3f const *matrix, hkTransform *frame)
{
	havok_from_vector3d(&frame->m_rotation.m_col0, &matrix->forward);
	havok_from_vector3d(&frame->m_rotation.m_col1, &matrix->left);
	havok_from_vector3d(&frame->m_rotation.m_col2, &matrix->up);
	hkVector4 position;
	havok_from_vector3d(&position, (vector3f const *)&matrix->position);
	frame->m_translation = position;
}

// @retail 0x1d0c20
void havok_component_rigid_body_matrix_set(long rigid_body_index, s_havok_component *component, transform4x3f const *matrix)
{
	hkTransform transform;
	/* The component is read through its address to match the original's code. */
	s_havok_component *const *home = &component;

	component_matrix_frame(matrix, &transform);
	(*home)->rigid_body_transform_set(rigid_body_index, &transform);
}

/* Adds a velocity to that of a body by setting the sum. A member function to match the original's code. */
// @retail 0x1d1010
void s_havok_component::rigid_body_linear_velocity_change(long rigid_body_index, vector3f const *change)
{
	vector3f velocity;

	rigid_body_linear_velocity_get(this, rigid_body_index, &velocity);
	velocity.i += change->i;
	velocity.j += change->j;
	velocity.k += change->k;
	havok_component_rigid_body_linear_velocity_set(rigid_body_index, this, &velocity);
}

// Pushes a body at a point of the world, with an impulse of the given velocity times the mass. Where the
// bodies cannot turn, the body just gets the velocity added.
// @retail 0x1d1160
void havok_component_rigid_body_point_impulse_apply(long rigid_body_index, s_havok_component *component, point3f const *point, vector3f const *velocity)
{
	if (TEST_FIELD_BIT(component->is_rotation_locked))
	{
		component->rigid_body_linear_velocity_change(rigid_body_index, velocity);
	}
	else
	{
		hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, component);
		hkVector4 havok_point;
		hkVector4 impulse;
		real mass;
		__m128 mass4;

		havok_from_vector3d(&havok_point, (vector3f const *)point);
		/* The reference is there to match the original's code. */
		vector3f const &change = *velocity;
		havok_from_vector3d(&impulse, &change);
		mass = rigid_body->m_motion->getMass();
		mass4 = _mm_set_ss(mass);
		impulse.m_quad = _mm_mul_ps(_mm_shuffle_ps(mass4, mass4, 0), impulse.m_quad);
		rigid_body->m_motion->applyPointImpulse(impulse, havok_point);
	}
}

/* The places and velocities of an object's rigid bodies, which src/damage.cpp keeps while it rebuilds the
   bodies and hands on to the pieces that come off. An entry stands for the body whose list of model bodies
   starts with its index; valid has a bit for each entry that is filled in. */
#define MAXIMUM_HAVOK_NODES 64

struct s_havok_node_states
{
	dword valid[MAXIMUM_HAVOK_NODES / 32];
	transform4x3f matrices[MAXIMUM_HAVOK_NODES];
	vector3f linear_velocities[MAXIMUM_HAVOK_NODES];
	vector3f angular_velocities[MAXIMUM_HAVOK_NODES];
};

// @retail 0x1d1a20
void havok_component_node_states_get(s_havok_component *component, s_havok_node_states *states)
{
	long rigid_body_index;

	memset(states->valid, 0, sizeof(states->valid));
	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		if (component->rigid_bodies.data[rigid_body_index].node_count > 0)
		{
			long node_index = component->rigid_bodies.data[rigid_body_index].nodes[0];

			if (node_index >= 0 && node_index < MAXIMUM_HAVOK_NODES)
			{
				states->valid[node_index >> 5] |= 1 << (node_index & 0x1f);
				component->rigid_body_matrix_get(rigid_body_index, &states->matrices[node_index]);
				rigid_body_linear_velocity_get(component, rigid_body_index, &states->linear_velocities[node_index]);
				rigid_body_angular_velocity_get(component, rigid_body_index, &states->angular_velocities[node_index]);
			}
		}
	}
}

// Applies the states whose valid bit is set to the bodies they stand for.
// @retail 0x1d1b60
void havok_component_node_states_set(s_havok_component *component, s_havok_node_states const *states)
{
	long rigid_body_index;
	s_havok_component_rigid_body *bodies;

	for (rigid_body_index = 0; rigid_body_index < component->rigid_bodies.size; rigid_body_index++)
	{
		bodies = component->rigid_bodies.data;
		/* The pointer serves this test only; the array is read again below to match the original's code. */
		if (bodies[rigid_body_index].node_count > 0)
		{
			long node_index = component->rigid_bodies.data[rigid_body_index].nodes[0];

			if (node_index >= 0 && node_index < MAXIMUM_HAVOK_NODES &&
				(states->valid[node_index >> 5] & (1 << (node_index & 0x1f))))
			{
				havok_component_rigid_body_matrix_set(rigid_body_index, component, &states->matrices[node_index]);
				havok_component_rigid_body_linear_velocity_set(rigid_body_index, component, &states->linear_velocities[node_index]);
				havok_component_rigid_body_angular_velocity_set(rigid_body_index, component, &states->angular_velocities[node_index]);
			}
		}
	}
}

// Copies the place and the velocities of a body into the component's own record of it.
// @retail 0x1cefb0
void havok_component_rigid_body_state_update(long rigid_body_index, s_havok_component *component)
{
	s_havok_component_rigid_body *rigid_body = &component->rigid_bodies.data[rigid_body_index];
	point3f position;
	vector3f linear_velocity;
	vector3f angular_velocity;

	havok_component_rigid_body_position_get(rigid_body_index, component, &position);
	rigid_body_velocities_get(havok_component_rigid_body_get(rigid_body_index, component), &linear_velocity, &angular_velocity);
	rigid_body->position = position;
	rigid_body->linear_velocity = linear_velocity;
	rigid_body->angular_velocity = angular_velocity;
}

void __stdcall havok_object_rebuild_component(long object_index, dword flags);

/* Rebuilds the object's bodies when its phantoms (flag 0x4000) have been switched on or off since they were
   built. Some bodies of the physics model have a replacement that is used while the phantoms are off (flag
   0x2000 clear): flag 0x80000 says that there is one, 0x100000 that one is in use. */
// @retail 0x1d2460
void havok_component_refresh_phantom_bodies(s_havok_component *component)
{
	dword flags = component->flags;

	if (flags & 0x104000)
	{
		if (!(flags & 0x2000))
		{
			if ((flags & 0x80000) && !(flags & 0x100000))
			{
				havok_object_rebuild_component(component->object_index, 0);
			}
		}
		else if (flags & 0x100000)
		{
			havok_object_rebuild_component(component->object_index, 0x2000);
		}
	}
}

class c_material_shape;
void havok_get_contact_material(c_material_shape *shape, hkEntity const *entity,
	real *friction, real *restitution, short *material);

struct s_component_contact_body
{
	c_material_shape *shape;
	long key;
	long unknown08;
	s_component_contact_body *parent;
	byte unknown10[8];
	long type;
	long unknown1c;
	hkEntity *entity;
};

struct s_component_contact_pair
{
	byte unknown00[8];
	s_component_contact_body *bodies[2];
};

// Notes an impact of the component. scale is its speed, which is multiplied by the geometric mean of the two
// restitutions (the array friction holds them). While impacts follow each other within 0.35 seconds the
// largest speed is kept; the time of the last impact is always set.
// @retail 0x1cfd10
void havok_component_record_impact_speed(s_component_contact_pair const *contact, s_havok_component *component, real scale)
{
	real friction[2];
	short material;
	real restitution;
	for (long i = 0; i < 2; ++i)
	{
		s_component_contact_body *body = i == 0 ? contact->bodies[0] : contact->bodies[1];
		s_component_contact_body *root = body;
		while (root->parent)
			root = root->parent;
		hkEntity *entity = root->type == 1 ? root->entity : NULL;
		havok_get_contact_material(body->shape, entity, &restitution, &friction[i], &material);
	}
	scale *= (real)sqrt(friction[1] * friction[0]);
	s_game_time_globals *time = g_game_time_globals;
	if (!(scale > component->recent_impact_speed))
	{
		long current_time = time->game_time;
		long ticks = real_to_long(time->ticks_per_second * 0.35f);
		if (current_time - component->last_impact_time < ticks)
			goto done;
	}
	component->recent_impact_speed = scale;
done:
	component->last_impact_time = time->game_time;
}

struct s_component_collision_rule
{
	dword flags;
	char lower;
	char upper;
	byte unknown06[0x68 - 6];
};

struct s_component_collision_shape
{
	byte unknown00[8];
	short rule_index;
	byte unknown0a[2];
};

struct s_component_collision_model
{
	byte unknown00[0x2c];
	s_component_collision_rule *rules;
	byte unknown30[0x14];
	s_component_collision_shape *shapes;
};

struct s_component_collision_model_link
{
	byte unknown00[0x24];
	long physics_model_index;
};

struct s_component_collision_object
{
	long definition_index;
	byte unknown04[0x10a - 4];
	word flags10a_0 : 2;
	word is_body_depleted : 1;
	word flags10a_3 : 13;
	byte unknown10c[0x13c - 0x10c];
	long attached_index;
};

struct s_component_collision_header
{
	short identifier;
	byte flags;
	byte type;
	long unknown04;
	s_component_collision_object *object;
};

// Tells whether a phantom shape of component_index acts on the object of the other component. The rule of the
// shape gives a range of body levels (level 0 always passes) and flags for what it leaves out: 8 bipeds and
// vehicles that a player controls (attached_index is the player), 0x10 everything else, 0x08000000 bipeds
// whose body is depleted, and from 0x20 on one flag for each object type.
// @retail 0x1d1d00
bool havok_phantom_can_accept_object(long other_component_index, long shape_index, long component_index)
{
	bool result = false;
	if (other_component_index != NONE)
	{
		s_havok_component *component = havok_component_get(component_index);
		s_component_collision_object *object = ((s_component_collision_header *)g_object_headers->data)[component->object_index & 0xffff].object;
		s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
		s_component_collision_model_link *model = (s_component_collision_model_link *)g_tag_instances[definition->model_index & 0xffff].bytes;
		s_component_collision_model *physics = (s_component_collision_model *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
		s_component_collision_rule *rule = &physics->rules[physics->shapes[shape_index].rule_index];
		s_havok_component *other = havok_component_get(other_component_index);
		s_component_collision_header *header = &((s_component_collision_header *)g_object_headers->data)[other->object_index & 0xffff];
		s_component_collision_object *other_object = header->object;
		long mode = *(char *)&other->maximum_body_level;
		long type = header->type;
		long type_mask = 1 << type;
		bool attached = (type_mask & 3) && ((s_component_collision_object *)havok_object_get(other->object_index))->attached_index != NONE;
		bool flagged = (type_mask & 1) && TEST_FIELD_BIT(other_object->is_body_depleted);
		if (mode)
		{
			long lower = rule->lower;
			long pinned = mode < lower ? lower : rule->upper < mode ? rule->upper : mode;
			if (pinned != mode)
				goto done;
		}
		dword flags = rule->flags;
		if (attached)
		{
			if (flags & 8)
				goto done;
		}
		else if (flags & 16)
			goto done;
		if ((flagged && (flags & 0x08000000)) || (flags & (1 << (type + 5))))
			goto done;
		result = true;
	}
done:
	return result;
}

void __cdecl havok_array_set_capacity(void *array, long capacity, long element_size);

struct s_component_small_bytes
{
	byte *data;
	long size;
	dword capacity_and_flags;
	byte embedded[4];

	s_component_small_bytes()
	{
		data = embedded;
		size = 0;
		capacity_and_flags = 0x80000004;
	}
	void resize(long count)
	{
		long capacity = capacity_and_flags & 0x7fffffff;
		if (capacity < count)
		{
			capacity *= 2;
			havok_array_set_capacity(this, count >= capacity ? count : capacity, 1);
		}
		size = count;
	}
};

class c_component_body_state
{
public:
	c_component_body_state(hkEntity *body, byte const *values, long count, bool enabled);
	point3f position;
	vector3f velocity;
	vector3f angular_velocity;
	hkVector4 vector;
	hkEntity *body;
	byte active;
	byte flags;
	s_component_small_bytes values;
};

// Starts the record of a body with no velocity, no place and no moving surface. values are the indices of the
// model bodies that it is made of; enabled says whether its contacts make impacts (flag 1).
// @retail 0x1d86d0
c_component_body_state::c_component_body_state(hkEntity *body, byte const *values, long count, bool enabled)
	: body(body), active(0), flags(0)
{
	velocity = *g_real_math_zero_vector3d;
	angular_velocity = *g_real_math_zero_vector3d;
	position = *g_real_math_origin3d;
	vector.m_quad = _mm_setzero_ps();
	havok_entity_property_2003_set(body, 0);
	this->values.resize(count);
	if (enabled)
		flags |= 1;
	else
		flags &= ~1;
	for (long i = 0; i < count; ++i)
		this->values.data[i] = values[i];
}

// Adds a rigid body to the component, with the list of the model bodies that it is made of, and notes on the
// body its component and its index there. Flag 0x8000 of the component says that at least one body can move,
// which is one that is neither keyframed nor fixed (motion kinds 6 and 7).
// @retail 0x1d0080
void havok_component_rigid_body_add(hkRigidBody *body, s_havok_component *component, byte const *values, long count, bool enabled)
{
	s_havok_object *object = havok_object_get(component->object_index);
	long body_index = component->rigid_bodies.size;
	s_havok_array60 *array = &component->rigid_bodies;
	if (array->size == (array->capacity_and_flags & 0x7fffffff))
		havok_array_double_capacity(array, sizeof(s_havok_component_rigid_body));
	new (&array->data[array->size++]) c_component_body_state((hkEntity *)body, values, count, enabled);
	havok_component_rigid_body_state_update(body_index, component);
	havok_entity_component_index_set((hkEntity *)body, object->havok_component_index);
	havok_entity_property_2002_set((hkEntity *)body, *(s_havok_property_word const *)&body_index);
	if (body->m_motion->kind_code() != 7 && body->m_motion->kind_code() != 6)
		component->flags |= 0x8000;
}

class c_component_rotation
{
public:
	hkVector4 value;
	void set(hkRotation const &rotation);
};

void __cdecl havok_body_set_velocities_to_reach(hkVector4 const *position, c_component_rotation const *rotation, real frequency, hkRigidBody *body);

// Sets linear and angular velocities to reach the target body transform in one tick.
// @retail 0x1d0ee0
void havok_component_keyframe_body(long rigid_body_index, s_havok_component *component, transform4x3f const *matrix)
{
	hkTransform transform;
	hkVector4 translation;
	real frequency = (real)g_game_time_globals->ticks_per_second;
	transform.m_rotation.m_col0.set(matrix->forward.i, matrix->forward.j, matrix->forward.k);
	transform.m_rotation.m_col1.set(matrix->left.i, matrix->left.j, matrix->left.k);
	transform.m_rotation.m_col2.set(matrix->up.i, matrix->up.j, matrix->up.k);
	translation.set(matrix->position.x, matrix->position.y, matrix->position.z);
	transform.m_translation = translation;
	if (TEST_FIELD_BIT(component->transformed))
	{
		hkTransform inverse;
		inverse.transform_set_to_inverse(component->transform);
		transform.transform_compose_in_place(inverse);
	}
	c_component_rotation rotation;
	rotation.set(transform.m_rotation);
	havok_body_set_velocities_to_reach(&transform.m_translation, &rotation, frequency,
		havok_component_rigid_body_get(rigid_body_index, component));
}

PRIVATE __forceinline real component_scalar_magnitude(real value)
{
	return value >= 0.0f ? value : 0.0f - value;
}

#define COMPONENT_SCALAR_PIN(value, lower, upper) ((value) < (lower) ? (lower) : (value) > (upper) ? (upper) : (value))

PRIVATE __forceinline real component_acceleration_scale(real target, real acceleration, real exponent)
{
	real result;
	if (exponent > 0.001f)
		result = (real)pow(component_scalar_magnitude(target), exponent) * acceleration;
	else
		result = acceleration;
	return result;
}

/* One tick of the speed that a phantom gives a body along a line. target is the distance on it and position
   the part of that distance to leave over. The acceleration, scaled by a power of the distance and, when
   asked, divided by the mass, is applied until the stopping distance is reached; after that the speed follows
   sqrt(2 a d). force_acceleration leaves out the stopping, and without allow_reverse the speed never changes
   against the acceleration. Returns the change in speed, at most one tick's acceleration, and stores
   |velocity / limit| in ratio. The length of a tick is read at each use to match the original's code. */
// @retail 0x1d2280
real havok_phantom_compute_velocity_change(bool allow_reverse, bool scale_by_mass, real mass, real target, real acceleration,
	real velocity, real limit, real position, real exponent, bool force_acceleration, real *ratio)
{
	real scaled_acceleration = component_acceleration_scale(target, acceleration, exponent);
	real step;
	if (scale_by_mass && mass > 0.001f)
		step = scaled_acceleration / mass * component_time_step();
	else
		step = scaled_acceleration * component_time_step();
	real magnitude = component_scalar_magnitude(step);
	target -= position;
	real next_velocity;
	if (step > 0.001f)
	{
		if (force_acceleration)
			next_velocity = velocity + step;
		else
		{
			real stop_distance = (velocity / step + 1.0f) * (velocity * component_time_step()) * 0.5f;
			if (target > stop_distance && target > step)
				next_velocity = velocity + step;
			else if (target < 0.0f)
				next_velocity = velocity;
			else
				next_velocity = (real)sqrt(2.0f * (step * target));
		}
		next_velocity = COMPONENT_SCALAR_PIN(next_velocity, allow_reverse ? -FLT_MAX : velocity, limit);
	}
	else
		next_velocity = COMPONENT_SCALAR_PIN(velocity + step, 0.0f - limit, allow_reverse ? FLT_MAX : velocity);
	real fraction = component_scalar_magnitude(limit) > 0.001f ? component_scalar_magnitude(velocity / limit) : 0.0f;
	*ratio = fraction;
	return COMPONENT_SCALAR_PIN(next_velocity - velocity, 0.0f - magnitude, magnitude);
}

#undef COMPONENT_SCALAR_PIN

struct s_component_contact_link
{
	char shape_index;
	char body_index;
	byte count;
	char kind;
	long object_index;
};

struct s_component_linked_object
{
	byte unknown00[0x3e4];
	long linked_object;
};

// Notes that one contact of a body with a phantom shape of the component has ended. With the last one the
// overlap goes away. A biped that has this component's object as its linked_object, which rules with flag
// 0x01000000 set, then loses it. kind is the index of the component's own body and shape_index that of the
// phantom shape.
// @retail 0x1d2070
void havok_component_remove_phantom_overlap(hkEntity const *entity, s_havok_component *component, long component_index, long kind, long shape_index)
{
	long other_component = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	long body_index = havok_entity_property_get(entity, HAVOK_PROPERTY_2002);
	if (other_component != NONE && other_component != component_index && component->phantom_overlaps)
	{
		s_havok_array08 *array = component->phantom_overlaps;
		long other_object_index = havok_component_get(other_component)->object_index;
		for (long i = 0; i < array->size; ++i)
		{
			s_component_contact_link *link = (s_component_contact_link *)&array->data[i];
			if (link->object_index == other_object_index && link->kind == kind &&
				link->body_index == body_index && link->shape_index == shape_index)
			{
				if (--link->count == 0)
				{
					s_component_collision_object *object = ((s_component_collision_header *)g_object_headers->data)[component->object_index & 0xffff].object;
					s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
					s_component_collision_model_link *model = (s_component_collision_model_link *)g_tag_instances[definition->model_index & 0xffff].bytes;
					s_component_collision_model *physics = (s_component_collision_model *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
					s_component_collision_rule *rule = &physics->rules[physics->shapes[shape_index].rule_index];
					array->remove_at(i);
					if (rule->flags & 0x01000000)
					{
						s_component_collision_header *header = &((s_component_collision_header *)g_object_headers->data)[other_object_index & 0xffff];
						if ((1 << header->type) & 1)
						{
							s_component_linked_object *other_object = (s_component_linked_object *)header->object;
							if (other_object->linked_object == component->object_index)
								other_object->linked_object = NONE;
						}
					}
				}
				break;
			}
		}
		if (array->size == 0)
		{
			delete component->phantom_overlaps;
			component->phantom_overlaps = NULL;
		}
	}
}

class c_contact_link_allocator
{
public:
	virtual void slot0() = 0;
	virtual void slot1() = 0;
	virtual void slot2() = 0;
	virtual void slot3() = 0;
	virtual void *allocate(long size, long category) = 0;
};

struct s_contact_link_array : s_havok_array08
{
 s_contact_link_array()
 {
  data = NULL;
  size = 0;
  capacity_and_flags = 0x80000000;
 }
 static void *operator new(size_t size)
 {
  return ((c_contact_link_allocator *)g_havok_memory_allocator)->allocate(size, 0x12);
 }
};

// Notes one more contact of a body with a phantom shape of the component, if the shape acts on the body's
// object. The first one makes the overlap, and with a rule that has flag 0x01000000 a biped without a
// linked_object gets this component's object as such.
// @retail 0x1d1e40
void havok_component_add_phantom_overlap(long component_index, s_havok_component *component, hkEntity const *entity, long kind, long shape_index)
{
	long other_component = havok_entity_property_get(entity, HAVOK_PROPERTY_COMPONENT_INDEX);
	long body_index = havok_entity_property_get(entity, HAVOK_PROPERTY_2002);
	if (other_component != NONE && other_component != component_index &&
		havok_phantom_can_accept_object(other_component, shape_index, component_index))
	{
		long other_object_index = havok_component_get(other_component)->object_index;
		if (!component->phantom_overlaps)
		{
			component->phantom_overlaps = new s_contact_link_array;
		}
		s_havok_array08 *array = component->phantom_overlaps;
		s_component_contact_link *link;
		for (long i = 0; i < array->size; ++i)
		{
			link = (s_component_contact_link *)&array->data[i];
			if (link->object_index == other_object_index && link->kind == kind &&
				link->body_index == body_index && link->shape_index == shape_index)
				goto found;
		}
		{
			s_component_collision_object *object = ((s_component_collision_header *)g_object_headers->data)[component->object_index & 0xffff].object;
			s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
			s_component_collision_model_link *model = (s_component_collision_model_link *)g_tag_instances[definition->model_index & 0xffff].bytes;
			s_component_collision_model *physics = (s_component_collision_model *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
			s_component_collision_rule *rule = &physics->rules[physics->shapes[shape_index].rule_index];
			if (array->size == (array->capacity_and_flags & 0x7fffffff))
				havok_array_double_capacity(array, 8);
			link = (s_component_contact_link *)&array->data[array->size++];
			link->kind = (char)kind;
			link->shape_index = (char)shape_index;
			link->body_index = (char)body_index;
			link->count = 0;
			link->object_index = other_object_index;
			if (rule->flags & 0x01000000)
			{
				s_component_collision_header *header = &((s_component_collision_header *)g_object_headers->data)[other_object_index & 0xffff];
				if ((1 << header->type) & 1)
				{
					s_component_linked_object *other_object = (s_component_linked_object *)header->object;
					if (other_object->linked_object == NONE)
						other_object->linked_object = component->object_index;
				}
			}
		}
found:
		++link->count;
	}
}

PRIVATE inline void component_property_replace(hkEntity *entity, dword key, s_havok_property_word value)
{
 if (havok_entity_property_exists(entity, key))
  entity->entity_property_erase(key);
 entity->entity_property_put(key, value);
}

/* the size of the tags of the loaded map in memory, 0 when no map is loaded */
PRIVATE inline long havok_component_cache_file_size()
{
 if (cache_file_globals.loaded)
  return cache_file_globals.header.tag_memory_size;
 return 0;
}

/* Drops a reference to a body and frees it when none is left. A body in the memory of the loaded map's tags,
   which starts at 0x80061000, is never freed; it gets one reference back. The size is asked for twice to
   match the original's code. */
PRIVATE inline void component_body_release(c_havok_reference_counted *body)
{
 --body->reference_count;
 if (body->reference_count == 0)
 {
  long value = (long)body;
  if ((value < (long)0x80061000 ? (long)0x80061000 : value > (long)0x80061000 + havok_component_cache_file_size() ? (long)0x80061000 + havok_component_cache_file_size() : value) == value)
   body->reference_count = 1;
  else
   delete body;
 }
}

/* frees the storage of a body's list of model bodies, unless the list does not own it */
PRIVATE inline void havok_component_free_body_nodes(s_havok_array *array)
{
 if (!(array->capacity_and_flags & 0x80000000))
  g_havok_memory_allocator->allocate((long)array->data, array->capacity_and_flags & 0x7fffffff, 0x12);
}

// Lets go of the joints, the rigid bodies with their lists and a vehicle's query volumes, and clears all
// flags of the component. The bodies lose their component and body indices.
// @retail 0x1d01c0
void __stdcall havok_component_release_bodies(s_havok_component *component)
{
 for (long i = 0; i < component->constraints.size; ++i)
 {
  s_havok_component_element0c *entry = &component->constraints.data[i];
  havok_reference_remove((c_havok_reference_counted *)entry->contact);
  entry->contact = NULL;
 }
 for (long i = 0; i < component->rigid_bodies.size; ++i)
 {
  s_havok_component_rigid_body *entry = &component->rigid_bodies.data[i];
  hkRigidBody *body = entry->rigid_body;
  component_property_replace((hkEntity *)body, HAVOK_PROPERTY_COMPONENT_INDEX, NONE);
  component_property_replace((hkEntity *)body, HAVOK_PROPERTY_2002, NONE);
  component_body_release((c_havok_reference_counted *)body);
  entry->rigid_body = NULL;
  havok_component_free_body_nodes((s_havok_array *)&entry->nodes);
 }
 component->flags = 0;
 component->maximum_body_level = false;
 component->main_rigid_body_index = (char)0xff;
 component->main_body_node_index = (char)0xff;
 component->rigid_bodies.size = 0;
 component->constraints.size = 0;
 if (component->rigid_body)
 {
  havok_reference_remove((c_havok_reference_counted *)component->rigid_body);
  component->rigid_body = NULL;
 }
 if (component->query_bounds_volume)
 {
  havok_reference_remove((c_havok_reference_counted *)component->query_bounds_volume);
  component->query_bounds_volume = 0;
 }
}

struct s_component_node_object
{
 long definition_index;
 byte unknown04[0x116 - 4];
 short matrices_offset;
};

struct s_component_node_link
{
 byte unknown00[6];
 short parent;
 short sibling;
 short child;
};

struct s_component_node_physics
{
 byte unknown00[0xcc];
 s_component_node_link *nodes;
};

struct s_component_node_default
{
 byte unknown00[0xc];
 point3f position;
 quaternionf rotation;
 byte unknown28[0x60 - 0x28];
};

struct s_component_node_render_model
{
 byte unknown00[0x4c];
 s_component_node_default *nodes;
};

void matrix4x3_invert(transform4x3f const *in, transform4x3f *out);
matrix3x3 *matrix3x3_from_quaternion(matrix3x3 *out, quaternionf const *rotation);
void orientation_from_matrix4x3(transform4x3f const *matrix, rigid_transform_scaled *out);

PRIVATE inline transform4x3f *component_node_matrices(long object_index)
{
 s_component_node_object *object = (s_component_node_object *)havok_object_get(object_index);
 return (transform4x3f *)((byte *)object + object->matrices_offset);
}

// Walks the nodes from node_index down. For a node in updated, whose matrix is new, the pose relative to its
// parent is worked out again. A node in restore is put in its default pose from the render model on its
// parent, and is marked in updated. orientations can be null, and unknown is only passed on.
// @retail 0x1d3d20 standard
void s_havok_component::havok_component_rebuild_node_subtree(long node_index, dword *updated, dword const *restore,
 rigid_transform_scaled *orientations, long unknown)
{
 s_havok_component *component = this;
 s_component_node_object *object = (s_component_node_object *)havok_object_get(component->object_index);
 s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
 s_component_transform_model *model = (s_component_transform_model *)g_tag_instances[definition->model_index & 0xffff].bytes;
 long physics_index = ((s_component_collision_model_link *)model)->physics_model_index;
 s_component_node_physics *physics = (s_component_node_physics *)g_tag_instances[physics_index & 0xffff].bytes;
 s_component_node_link *node = &physics->nodes[node_index];
 short parent = node->parent;
 s_component_node_render_model *render_model = (s_component_node_render_model *)g_tag_instances[model->render_model_index & 0xffff].bytes;
 if (parent != NONE)
 {
  dword mask = 1 << (node_index & 31);
  if (updated[node_index >> 5] & mask)
  {
   if (orientations)
   {
    transform4x3f *matrices = component_node_matrices(component->object_index);
    s_slot_object_view *anchor_object = object_get(component->object_index);
    transform4x3f *parent_matrix = (transform4x3f *)((byte *)anchor_object + parent * sizeof(transform4x3f) + anchor_object->node_matrices_offset);
    transform4x3f inverse;
    transform4x3f relative;
    matrix4x3_invert(parent_matrix, &inverse);
    matrix4x3_concatenate(&inverse, &matrices[(short)node_index], &relative);
    orientation_from_matrix4x3(&relative, &orientations[node_index]);
   }
  }
  else if (restore[node_index >> 5] & mask)
  {
   s_component_node_default *initial = &render_model->nodes[node_index];
   transform4x3f *matrices = component_node_matrices(component->object_index);
   transform4x3f *matrix = object_node_matrix(object_get(component->object_index), (short)node_index);
   matrix3x3_from_quaternion(&matrix->rotation, &initial->rotation);
   matrix->position.x = 0.0f;
   matrix->position.y = 0.0f;
   matrix->position.z = 0.0f;
   matrix->scale = 1.0f;
   matrix->position = initial->position;
   matrix4x3_concatenate(&matrices[parent], matrix, matrix);
   updated[node_index >> 5] |= mask;
   if (orientations)
   {
    orientations[node_index].rotation = initial->rotation;
    orientations[node_index].position = initial->position;
    orientations[node_index].scale = 1.0f;
   }
  }
 }
 long child = node->child;
 while (child != NONE)
 {
  s_component_node_link *next = &physics->nodes[child];
  component->havok_component_rebuild_node_subtree(child, updated, restore, orientations, unknown);
  child = next->sibling;
 }
}

class c_extent_shape;
real __stdcall havok_shape_get_dimensions(c_extent_shape *shape, real *minimum, real *maximum);

// The estimated radius of the collision shape of a rigid body.
// @retail 0x1d1230
real s_havok_component::havok_component_body_radius_get(long rigid_body_index)
{
    real minimum, maximum;
    hkRigidBody *body = rigid_bodies[rigid_body_index].rigid_body;
    return havok_shape_get_dimensions(*(c_extent_shape **)((byte *)body + 0xc), &minimum, &maximum);
}

struct s_component_joint_override
{
    short type;
    short index;
    long unknown04;
    real strength;
};

struct s_component_joint_override_group
{
    byte unknown00[8];
    long count;
    s_component_joint_override *entries;
    byte unknown10[8];
};

struct s_component_joint_angles
{
    byte unknown00[0x78];
    real twist_minimum, twist_maximum;
    real cone_minimum, cone_maximum;
    real plane_minimum, plane_maximum;
    real strength;
};

struct s_component_joint_hinge
{
    byte unknown00[0x78];
    real strength;
    real minimum, maximum;
};

struct s_component_joint_model
{
    byte unknown00[0x30];
    long override_count;
    s_component_joint_override_group *overrides;
    byte unknown38[0xbc - 0x38];
    s_component_joint_angles *angles;
    byte unknownc0[0xec - 0xc0];
    s_component_joint_hinge *hinges;
};

// Sets the limits and the strength of a ragdoll joint (2) or a hinge with limits (1) to those of the model
// times scale. The model has the angles in degrees; the ragdoll joint holds the cosine of its cone, the sines
// of its plane limits and its twist in radians. An override of the model's strength counts unless it is 0. A
// pair of limits may stand in either order, and the limits of a hinge change their sign.
// @retail 0x1d35d0
void havok_component_scale_joint_limits(s_havok_component *component, long constraint_index, real scale)
{
    s_havok_component_element0c *constraint = &component->constraints.data[constraint_index];
    s_component_object_transform_view *object = (s_component_object_transform_view *)havok_object_get(component->object_index);
    s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
    s_component_collision_model_link *model = (s_component_collision_model_link *)g_tag_instances[definition->model_index & 0xffff].bytes;
    s_component_joint_model *physics = (s_component_joint_model *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
    real override_strength = 0.0f;
    for (long i = 0; i < physics->override_count; ++i)
    {
        s_component_joint_override_group *group = &physics->overrides[i];
        for (long j = 0; j < group->count; ++j)
        {
            s_component_joint_override *entry = &group->entries[j];
            if (entry->type == constraint->constraint_type && entry->index == constraint->definition_index)
            {
                override_strength = entry->strength;
                break;
            }
        }
    }
    switch (constraint->constraint_type)
    {
    case 2:
        {
            s_component_joint_angles *angles = &physics->angles[constraint->definition_index];
            real *joint = (real *)constraint->contact;
            joint[0x8c / 4] = (angles->twist_minimum > angles->twist_maximum ? angles->twist_maximum : angles->twist_minimum) * scale * 0.01745329238474369f;
            joint[0x90 / 4] = (angles->twist_minimum > angles->twist_maximum ? angles->twist_minimum : angles->twist_maximum) * scale * 0.01745329238474369f;
            joint[0x84 / 4] = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_maximum : angles->plane_minimum) * scale * 0.01745329238474369f);
            joint[0x88 / 4] = (real)sin((angles->plane_minimum > angles->plane_maximum ? angles->plane_minimum : angles->plane_maximum) * scale * 0.01745329238474369f);
            joint[0x80 / 4] = (real)cos((angles->cone_minimum > angles->cone_maximum ? angles->cone_minimum : angles->cone_maximum) * scale * 0.01745329238474369f);
            ((c_havok_ragdoll *)joint)->set_strength((override_strength != 0.0f ? override_strength : angles->strength) * scale);
        }
        break;
    case 1:
        {
            s_component_joint_hinge *hinge = &physics->hinges[constraint->definition_index];
            real *joint = (real *)constraint->contact;
            real strength = override_strength;
            if (strength == 0.0f)
                strength = hinge->strength;
            joint[0xd0 / 4] = strength * scale;
            real lower = 0.0f - hinge->minimum;
            real upper = 0.0f - hinge->maximum;
            joint[0xc8 / 4] = (lower > upper ? upper : lower) * scale * 0.01745329238474369f;
            lower = 0.0f - hinge->minimum;
            upper = 0.0f - hinge->maximum;
            joint[0xcc / 4] = (lower > upper ? lower : upper) * scale * 0.01745329238474369f;
        }
        break;
    }
}

// Gives the pivot of a joint in the space of its first body, in both outputs; pivot_b does not get the second
// pivot. Joints of the types 3 and 5, a spring and a slider, give the origin.
// @retail 0x1cff80
void havok_constraint_pivots_get(s_havok_component_element0c const *constraint, point3f *pivot_a, point3f *pivot_b)
{
    switch (constraint->constraint_type)
    {
    case 2:
        {
            c_havok_ragdoll *joint = (c_havok_ragdoll *)constraint->contact;
            c_component_joint_snapshot_2 snapshot;
            joint->export_description(&snapshot);
            real x = snapshot.pivot_a.m128_f32[0];
            real y = snapshot.pivot_a.m128_f32[1];
            real z = snapshot.pivot_a.m128_f32[2];
            pivot_a->x = x;
            pivot_a->y = y;
            pivot_a->z = z;
            pivot_b->x = x;
            pivot_b->y = y;
            pivot_b->z = z;
        }
        break;
    case 1:
        {
            c_havok_limited_hinge *joint = (c_havok_limited_hinge *)constraint->contact;
            c_component_joint_snapshot_1 snapshot;
            joint->export_description(&snapshot);
            real x = snapshot.pivot_a.m128_f32[0];
            real y = snapshot.pivot_a.m128_f32[1];
            real z = snapshot.pivot_a.m128_f32[2];
            pivot_a->x = x;
            pivot_a->y = y;
            pivot_a->z = z;
            pivot_b->x = x;
            pivot_b->y = y;
            pivot_b->z = z;
        }
        break;
    case 0:
        {
            c_havok_hinge *joint = (c_havok_hinge *)constraint->contact;
            c_component_joint_snapshot_0 snapshot;
            joint->export_description(&snapshot);
            real x = snapshot.pivot_a.m128_f32[0];
            real y = snapshot.pivot_a.m128_f32[1];
            real z = snapshot.pivot_a.m128_f32[2];
            pivot_a->x = x;
            pivot_a->y = y;
            pivot_a->z = z;
            pivot_b->x = x;
            pivot_b->y = y;
            pivot_b->z = z;
        }
        break;
    case 4:
        {
            c_havok_ball_socket *joint = (c_havok_ball_socket *)constraint->contact;
            c_component_joint_snapshot_4 snapshot;
            joint->export_description(&snapshot);
            real x = snapshot.pivot_a.m128_f32[0];
            real y = snapshot.pivot_a.m128_f32[1];
            real z = snapshot.pivot_a.m128_f32[2];
            pivot_a->x = x;
            pivot_a->y = y;
            pivot_a->z = z;
            pivot_b->x = x;
            pivot_b->y = y;
            pivot_b->z = z;
        }
        break;
    default:
        *pivot_a = *g_real_math_origin3d;
        *pivot_b = *g_real_math_origin3d;
        break;
    }
}

struct s_component_bounds
{
    __m128 lower;
    __m128 upper;
};

class c_component_bounds_lookup
{
public:
    virtual void slot0() = 0;
    virtual void slot1() = 0;
    virtual void slot2() = 0;
    virtual void slot3() = 0;
    virtual void slot4() = 0;
    virtual void slot5() = 0;
    virtual void slot6() = 0;
    virtual void slot7() = 0;
    virtual void bounds(void *handle, s_component_bounds *output) = 0;
};

struct s_component_bounds_world
{
    byte unknown00[0xc4];
    c_component_bounds_lookup *lookup;
};

struct s_component_bounds_body
{
    byte unknown00[0x80];
    real padding;
    byte unknown84[0xc];
};

struct s_component_bounds_model
{
    byte unknown00[0x3c];
    s_component_bounds_body *bodies;
};

extern hkWorld *g_physics_simulation_world;

// a vector of four copies of a real
PRIVATE inline __m128 component_bounds_splat(real value)
{
    __m128 const single = _mm_set_ss(value);
    return _mm_shuffle_ps(single, single, 0);
}

// Gives a sphere around the boxes of all rigid bodies, each box grown by the largest padding of its model
// bodies. Returns false for a component that is not in the world or not built from a physics model, or when
// flag 2 is set in the byte at 0x1c of the object's definition.
// @retail 0x1d44f0
bool __stdcall havok_component_bounding_sphere_get(s_havok_component *component, point3f *center, real *radius)
{
    bool result = false;
    if (component->rigid_bodies.size > 0 && TEST_FIELD_BIT(component->is_in_world) && TEST_FIELD_BIT(component->uses_physics_model))
    {
        s_component_object_transform_view *object = (s_component_object_transform_view *)havok_object_get(component->object_index);
        byte *definition_bytes = g_tag_instances[object->definition_index & 0xffff].bytes;
        if (!(definition_bytes[0x1c] & 2))
        {
            s_component_transform_definition *definition = (s_component_transform_definition *)definition_bytes;
            s_component_collision_model_link *model = (s_component_collision_model_link *)g_tag_instances[definition->model_index & 0xffff].bytes;
            s_component_bounds_model *physics = (s_component_bounds_model *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
            s_component_bounds combined;
            for (long i = 0; i < component->rigid_bodies.size; i++)
            {
                long node_count = component->rigid_bodies.data[i].node_count;
                s_havok_component_rigid_body *body = &component->rigid_bodies.data[i];
                void *shape = (byte *)body->rigid_body + 0xc;
                real padding = 0.0f;
                for (long j = 0; j < node_count; j++)
                {
                    s_component_bounds_body *node_body = &physics->bodies[body->nodes[j]];
                    padding = padding > node_body->padding ? padding : node_body->padding;
                }
                s_component_bounds bounds;
                ((s_component_bounds_world *)g_physics_simulation_world)->lookup->bounds(shape ? (byte *)shape + 0x10 : NULL, &bounds);
                if (padding != 0.0f)
                {
                    bounds.lower.m128_f32[0] -= padding;
                    bounds.upper.m128_f32[0] += padding;
                    bounds.lower.m128_f32[1] -= padding;
                    bounds.upper.m128_f32[1] += padding;
                    bounds.lower.m128_f32[2] -= padding;
                    bounds.upper.m128_f32[2] += padding;
                }
                if (i == 0)
                {
                    combined.lower = bounds.lower;
                    combined.upper = bounds.upper;
                }
                else
                {
                    combined.lower = _mm_min_ps(combined.lower, bounds.lower);
                    combined.upper = _mm_max_ps(combined.upper, bounds.upper);
                }
            }
            __m128 middle = _mm_mul_ps(component_bounds_splat(0.5f), _mm_add_ps(combined.lower, combined.upper));
            __m128 extent = _mm_mul_ps(component_bounds_splat(0.5f), _mm_sub_ps(combined.upper, combined.lower));
            center->x = middle.m128_f32[0];
            center->y = middle.m128_f32[1];
            center->z = middle.m128_f32[2];
            __m128 square = _mm_mul_ps(extent, extent);
            __m128 sum = _mm_add_ss(_mm_shuffle_ps(square, square, 0xaa), _mm_add_ss(_mm_shuffle_ps(square, square, 0x55), square));
            __m128 length = _mm_sqrt_ss(sum);
            real value;
            _mm_store_ss(&value, length);
            *radius = value + 0.001f;
            result = true;
        }
    }
    return result;
}

struct s_component_surface
{
    byte unknown00[6];
    short material;
};

struct s_component_surface_mesh
{
    byte unknown00[0x2c];
    s_component_surface *surfaces;
};

struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
bool structure_get_surface_velocity(long index, vector3f *result);

PRIVATE __forceinline real component_surface_length(vector3f const *v)
{
    return (real)sqrt(v->i * v->i + v->j * v->j + v->k * v->k);
}

/* The word is copied first to match the original's code. */
PRIVATE __forceinline void component_surface_property_set(hkEntity *entity, s_havok_property_word property)
{
    s_havok_property_word word = property;
    if (havok_entity_property_exists(entity, HAVOK_PROPERTY_2003))
        entity->entity_property_erase(HAVOK_PROPERTY_2003);
    entity->entity_property_put(HAVOK_PROPERTY_2003, word);
}

/* Clears a vector. A function of its own to match the original's code. */
PRIVATE __forceinline void component_surface_vector_clear(hkVector4 *vector)
{
    vector->m_quad = _mm_setzero_ps();
}

// Works out how the moving surfaces under a body (contacts with flag 0x20) carry it. The velocities of up to
// three different materials are added up for the direction, and the speed is the mean of theirs times 2.5, or
// times 1 when the component ignores moving surfaces (flag 0x40000). Any other contact within about 75
// degrees of the surfaces' mean normal counts as support. Without support (mode 1) the velocity goes to the
// physics library through the property 0x2003 of the body, if the component does not ignore it; with support
// (mode 2) havok_component_update_contact pushes the body.
// @retail 0x1d87b0
void __stdcall havok_body_update_surface_velocity(s_havok_component_rigid_body *body, long body_index, s_havok_component *component)
{
    long material_count = 0;
    long other_contacts = 0;
    vector3f normal = *g_real_math_zero_vector3d;
    long materials[3];
    long contact_count = component->contacts.size;
    for (long i = 0; i < contact_count; ++i)
    {
        s_havok_component_element48 *contact = &component->contacts.data[i];
        if (contact->rigid_body_index_a == body_index && (((byte *)contact)[0x44] & 0x20) && material_count < 3)
        {
            s_component_surface *surface = &((s_component_surface_mesh *)g_structure_collision_bsp)->surfaces[*(long *)((byte *)contact + 0xc)];
            bool found = false;
            for (long j = 0; j < material_count; ++j)
            {
                if (surface->material == materials[j])
                {
                    found = true;
                    break;
                }
            }
            if (!found)
            {
                vector3f_add(&contact->normal, &normal, &normal);
                materials[material_count++] = surface->material;
            }
        }
    }
    if (material_count == 0)
    {
        havok_entity_property_2003_set((hkEntity *)body->rigid_body, 0);
        component_surface_vector_clear(&body->conveyor_motion);
        body->surface_velocity_mode = 0;
        return;
    }
#if GAME_BUILD
    /* The console tests the length against 0.0001 before it rounds it to a real, and divides by the rounded
       one. */
    double unrounded_length = sqrt((double)normal.k * normal.k + (double)normal.j * normal.j +
                                   (double)normal.i * normal.i);
    real length = (real)unrounded_length;
    if (!(fabs(unrounded_length) < 0.0001f))
#else
    real length = component_surface_length(&normal);
    if (!(fabs(length) < 0.0001f))
#endif
    {
        vector3f_scale(&normal, 1.0f / length, &normal);
    }
    else
        normal = *g_real_math_up3d;
    for (long i = 0; i < contact_count; ++i)
    {
        s_havok_component_element48 *contact = &component->contacts.data[i];
        if (contact->rigid_body_index_a == body_index && !(((byte *)contact)[0x44] & 0x20) &&
            dot3f(&contact->normal, &normal) > 0.25f)
            ++other_contacts;
    }
    real speed_sum = 0.0f;
    vector3f velocity = *g_real_math_zero_vector3d;
    for (long i = 0; i < material_count; ++i)
    {
        vector3f material_velocity;
        if (!structure_get_surface_velocity(materials[i], &material_velocity))
            material_velocity = *g_real_math_zero_vector3d;
        vector3f_add(&velocity, &material_velocity, &velocity);
#if GAME_BUILD
        /* The console adds the unrounded length to the sum and rounds once. */
        speed_sum = (real)(sqrt((double)material_velocity.k * material_velocity.k + (double)material_velocity.j * material_velocity.j +
                                (double)material_velocity.i * material_velocity.i) + speed_sum);
#else
        speed_sum += component_surface_length(&material_velocity);
#endif
    }
#if GAME_BUILD
    {
        /* Here too the console tests the length before it rounds it. */
        double unrounded_speed = sqrt((double)velocity.k * velocity.k + (double)velocity.j * velocity.j +
                                      (double)velocity.i * velocity.i);
        if (!(fabs(unrounded_speed) < 0.0001f))
            vector3f_scale(&velocity, 1.f / (real)unrounded_speed, &velocity);
    }
#else
    normalize3d(&velocity);
#endif
    vector3f const *scaled = vector3f_scale(&velocity,
        ((bool)((component->flags >> 18) & 1) ? 1.0f : 2.5f) * speed_sum / material_count,
        &velocity);
    hkVector4 *result = &body->conveyor_motion;
    result->set(scaled->i, scaled->j, scaled->k);
    if (other_contacts == 0)
    {
        body->surface_velocity_mode = 1;
        if ((bool)((component->flags >> 18) & 1))
            component_surface_property_set((hkEntity *)body->rigid_body, s_havok_property_word(0));
        else
            component_surface_property_set((hkEntity *)body->rigid_body, s_havok_property_word((long)result));
    }
    else
    {
        body->surface_velocity_mode = 2;
        component_surface_property_set((hkEntity *)body->rigid_body, s_havok_property_word(0));
    }
}

struct s_impact;
extern s_record_pool *g_impacts;
void impact_release(long impact_index, s_impact *impact);

/* moves the last element into the removed one's place */
static inline void havok_component_contact_swap_remove(s_havok_array48 *array, long index)
{
    array->size--;
    array->data[index] = array->data[array->size];
}

// Removes a contact and lets go of its impact. If its surface was a moving one, the surface velocity of the
// body is worked out again.
// @retail 0x1d06c0
void __stdcall havok_contact_remove_by_index(s_havok_component *component, long contact_index)
{
    // The arguments' addresses are taken, and contact_index is used again for the index of the body, to match
    // the original's code.
    s_havok_component *const *component_reference = &component;
    long const *index_reference = &contact_index;
    long removed_index = contact_index;
    s_havok_component_element48 *contact = &component->contacts.data[contact_index];
    bool update_surface = (bool)((((byte *)contact)[0x44] >> 5) & 1);
    contact_index = contact->rigid_body_index_a;
    long impact_index = contact->impact_index;
    if (impact_index != NONE)
    {
        impact_release(impact_index, (s_impact *)(g_impacts->data + (impact_index & 0xffff) * 0xa0));
        contact->impact_index = NONE;
    }
    havok_component_contact_swap_remove(&component->contacts, removed_index);
    if (update_surface)
        havok_body_update_surface_velocity(&component->rigid_bodies.data[contact_index], contact_index, component);
}

// Finds and removes one contact by its id and the rigid bodies on both sides.
// @retail 0x1d05d0
void havok_contact_remove_by_id(hkEntity const *entity_a, hkEntity const *entity_b,
    s_havok_component *component, short const *contact_id)
{
    long component_b = havok_entity_property_get(entity_b, HAVOK_PROPERTY_COMPONENT_INDEX);
    long body_a = havok_entity_property_get(entity_a, HAVOK_PROPERTY_2002);
    long body_b = havok_entity_property_get(entity_b, HAVOK_PROPERTY_2002);
    for (long i = 0; i < component->contacts.size; i++)
    {
        s_havok_component_element48 *contact = &component->contacts.data[i];
        if (*(short *)contact == *contact_id && contact->component_b == component_b &&
            body_a == contact->rigid_body_index_a && body_b == contact->rigid_body_index_b)
        {
            havok_contact_remove_by_index(component, i);
            return;
        }
    }
}

// Adds a contact and returns its index. A component keeps at most 28 contacts and gives NONE for more, but a
// biped drops the contact whose normal points up the least to make room. contact_data is not used. For the
// other parameters see havok_component_contact_initialize.
// @retail 0x1d0400
long __stdcall havok_component_contact_add(s_havok_component *component, short index,
    void const *contact_data, long key, long value0c, long object_index, char flags,
    hkEntity *entity_a, hkEntity *entity_b, real value3c, real value40,
    short material_a, short material_b)
{
    void const *const *contact_data_reference = &contact_data;
    bool room = component->contacts.size < 28;
    long result = NONE;
    if (!room && ((1 << ((s_component_transform_header *)g_object_headers->data)[component->object_index & 0xffff].type) & 1))
    {
        real minimum = 3.402823466e+38f;
        long remove_index = NONE;
        for (long i = 0; i < component->contacts.size; i++)
        {
            s_havok_component_element48 *contact = &component->contacts.data[i];

            if (contact->normal.k < minimum)
            {
                minimum = contact->normal.k;
                remove_index = i;
            }
        }
        if (remove_index != NONE)
        {
            havok_contact_remove_by_index(component, remove_index);
            room = true;
        }
    }
    if (room)
    {
        result = component->contacts.size;
        s_havok_array48 *array = &component->contacts;
        long old_size = array->size;
        long new_size = old_size + 1;
        long capacity = array->capacity_and_flags & 0x7fffffff;
        if (capacity < new_size)
        {
            capacity *= 2;
            havok_array_set_capacity(array, new_size >= capacity ? new_size : capacity, 0x48);
        }
        s_component_constraint_view *entry = (s_component_constraint_view *)&array->data[old_size];
        array->size = new_size;
        if (entry)
            havok_component_contact_initialize(entry, index, value0c, key, entity_a, entity_b, object_index,
                flags, value3c, value40, material_a, material_b);
        if (((byte *)array->data)[result * 0x48 + 0x44] & 0x20)
        {
            long body_index = havok_entity_property_get(entity_a, HAVOK_PROPERTY_2002);
            havok_body_update_surface_velocity(&component->rigid_bodies.data[body_index], body_index, component);
        }
    }
    return result;
}

struct s_component_node_body_link
{
    short node;
    byte unknown02[0x90 - 2];
};

struct s_component_node_parent
{
    byte unknown00[6];
    short parent;
    byte unknown08[4];
};

struct s_component_node_body_model
{
    byte unknown00[0x38];
    long body_count;
    s_component_node_body_link *bodies;
    byte unknown40[0xc8 - 0x40];
    long node_count;
    s_component_node_parent *nodes;
};

// Returns the index of the last rigid body that has model bodies, NONE without any. The original first looks
// for the model body of the node or of its nearest parent, but does not use what it finds.
// @retail 0x1cfe70
long havok_component_last_mapped_body(s_havok_component *component, long node_index)
{
    s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[
        ((s_component_transform_header *)g_object_headers->data)[component->object_index & 0xffff].object->definition_index & 0xffff].bytes;
    s_component_collision_model_link *model = (s_component_collision_model_link *)g_tag_instances[definition->model_index & 0xffff].bytes;
    s_component_node_body_model *physics = (s_component_node_body_model *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
    long body = NONE;
    if (node_index < physics->node_count)
    {
        long current = node_index;
        s_component_node_parent *node = &physics->nodes[current];
        do
        {
            for (long i = 0; i < physics->body_count; i++)
            {
                if (physics->bodies[i].node == current)
                {
                    body = i;
                    break;
                }
            }
            current = node->parent;
        } while (node->parent != NONE && body == NONE);
    }
    if (body == NONE)
    {
        for (long i = 0; i < physics->body_count; i++)
        {
            if (physics->bodies[i].node == NONE)
                break;
        }
    }
    long result = NONE;
    for (long i = 0; i < component->rigid_bodies.size; i++)
    {
        if (component->rigid_bodies.data[i].node_count > 0)
            result = i;
    }
    return result;
}

struct s_component_child_frame
{
    byte unknown00[0x10];
    hkTransform transform;
};

class c_component_child_frames
{
public:
    virtual void slot00() {}
    virtual void slot01() {}
    virtual void slot02() {}
    virtual void slot03() {}
    virtual void slot04() {}
    virtual void slot05() {}
    virtual void slot06() {}
    virtual void slot07() {}
    virtual void slot08() {}
    virtual void slot09() {}
    virtual void slot0a() {}
    virtual void slot0b() {}
    virtual void slot0c() {}
    virtual s_component_child_frame *get_frame(long index, void *buffer) { return NULL; }
};

#include "havok_shape_extents.h"

PRIVATE inline void component_frame_matrix(hkTransform const *frame, transform4x3f *matrix)
{
    matrix->scale = 1.0f;
    vector3d_from_havok(&matrix->forward, &frame->m_rotation.m_col0);
    vector3d_from_havok(&matrix->left, &frame->m_rotation.m_col1);
    vector3d_from_havok(&matrix->up, &frame->m_rotation.m_col2);
    vector3d_from_havok((vector3f *)&matrix->position, &frame->m_translation);
}

/* the matrix of one child frame of a list shape (the shape builds the frame in the buffer when it keeps
   none) */
PRIVATE __forceinline void component_child_frame_matrix(c_component_child_frames *shape, long index, transform4x3f *matrix)
{
    hkVector4 buffer[16];
    s_component_child_frame *frame = shape->get_frame(index, buffer);
    component_frame_matrix(&frame->transform, matrix);
}

/* s_component_node_object and s_component_node_render_model again, with the other fields that
   havok_component_update_node_matrices reads */
struct s_havok_object_pose_view
{
    long definition_index;
    byte unknown04[0x110 - 4];
    short orientations_size;
    short orientations_offset;
    byte unknown114[2];
    short matrices_offset;
};

struct s_havok_render_node_table
{
    byte unknown00[0x48];
    long node_count;
    s_component_node_default *nodes;
};

/* Moves the nodes that rigid bodies drive onto their bodies, raised by offset, marks them in updated, and
   works out their poses again. A parent of such a node that no body drives gets its default pose. Nodes that
   are marked already and nodes of keyframed bodies stay as they are, and so does everything in an object with
   a single main body. The buffer for the child frame is in component_child_frame_matrix to match the
   original's code. */
// @retail 0x1d3920
void __stdcall havok_component_update_node_matrices(byte *component_bytes, dword *updated, real offset)
{
    /* The arguments are read through their addresses to match the original's code. */
    byte *const *component_reference = &component_bytes;
    dword *const *updated_reference = &updated;
    real const *offset_reference = &offset;
    s_havok_component *component = (s_havok_component *)*component_reference;
    if (TEST_FIELD_BIT(component->is_single_root_body) || component->rigid_bodies.size <= 0)
        return;
    long object_index = component->object_index;
    s_havok_object_pose_view *object = (s_havok_object_pose_view *)havok_object_get(object_index);
    s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[object->definition_index & 0xffff].bytes;
    s_component_transform_model *model = (s_component_transform_model *)g_tag_instances[definition->model_index & 0xffff].bytes;
    s_component_node_body_model *physics = (s_component_node_body_model *)g_tag_instances[
        ((s_component_collision_model_link *)model)->physics_model_index & 0xffff].bytes;
    s_havok_render_node_table *render_model = (s_havok_render_node_table *)g_tag_instances[model->render_model_index & 0xffff].bytes;
    long unknown = 0;
    rigid_transform_scaled *orientations = NULL;
    bool changed = false;
    dword moved[8] = {};
    if (((s_havok_object_pose_view *)havok_object_get(object_index))->orientations_offset != NONE)
    {
        unknown = (dword)object->orientations_size >> 5;
        orientations = (rigid_transform_scaled *)((byte *)object + object->orientations_offset);
    }
    for (long i = 0; i < component->rigid_bodies.size; i++)
    {
        s_component_node_body_link *first = &physics->bodies[component->rigid_bodies.data[i].nodes[0]];
        if (component->rigid_bodies.data[i].node_count > 0)
        {
            for (long j = 0; j < component->rigid_bodies.data[i].node_count; j++)
            {
                s_component_node_body_link *link = &physics->bodies[component->rigid_bodies.data[i].nodes[j]];
                if (link->node == NONE || havok_component_rigid_body_get(i, component)->m_motion->kind_code() == 6)
                    continue;
                long node = link->node;
                if ((*updated_reference)[node >> 5] & (1 << (node & 31)))
                    continue;
                /* a node below the body's first node follows that node */
                long ancestor = link->node;
                bool below = false;
                for (; ancestor != NONE; ancestor = physics->nodes[ancestor].parent)
                {
                    if (ancestor == first->node)
                    {
                        below = true;
                        break;
                    }
                }
                if (below && link->node != first->node)
                    continue;
                long parent = physics->nodes[node].parent;
                transform4x3f *matrix = &component_node_matrices(component->object_index)[node];
                component->rigid_body_matrix_get(i, matrix);
                matrix->position.z += *offset_reference;
                if (link->node != first->node)
                {
                    transform4x3f frame_matrix;
                    c_component_child_frames *shape = *(c_component_child_frames **)((byte *)component->rigid_bodies.data[i].rigid_body + 0xc);
                    component_child_frame_matrix(shape, j, &frame_matrix);
                    matrix4x3_concatenate(matrix, &frame_matrix, matrix);
                }
                (*updated_reference)[link->node >> 5] |= 1 << (link->node & 31);
                changed = true;
                moved[link->node >> 5] |= 1 << (link->node & 31);
                while (parent != NONE)
                {
                    s_component_node_parent *above = &physics->nodes[parent];
                    moved[parent >> 5] |= 1 << (parent & 31);
                    parent = above->parent;
                }
            }
        }
    }
    if (changed && render_model->node_count > 0)
        component->havok_component_rebuild_node_subtree(0, *updated_reference, moved, orientations, unknown);
}

// Gives the place of node_b relative to node_a, for two nodes that the same rigid body drives. The shape of
// the body is then a list with a child for each of its model bodies, and child 0 stands in the frame of the
// body itself. The body is read through the component at each use to match the original's code.
// @retail 0x1d83e0
void havok_body_relative_node_transform(s_havok_component *component, long body_index, long node_a, long node_b,
    transform4x3f *matrix)
{
    s_component_transform_definition *definition = (s_component_transform_definition *)g_tag_instances[
        ((s_component_transform_header *)g_object_headers->data)[component->object_index & 0xffff].object->definition_index & 0xffff].bytes;
    s_component_collision_model_link *model = (s_component_collision_model_link *)g_tag_instances[definition->model_index & 0xffff].bytes;
    s_component_node_body_model *physics = (s_component_node_body_model *)g_tag_instances[model->physics_model_index & 0xffff].bytes;
    long child_a = NONE;
    long child_b = NONE;
    for (long i = 0; i < component->rigid_bodies.data[body_index].node_count && (child_a == NONE || child_b == NONE); i++)
    {
        s_component_node_body_link *link = &physics->bodies[component->rigid_bodies.data[body_index].nodes[i]];
        if (link->node == node_a && child_a == NONE)
            child_a = i;
        if (link->node == node_b && child_b == NONE)
            child_b = i;
    }
    c_component_child_frames *shape = *(c_component_child_frames **)((byte *)component->rigid_bodies.data[body_index].rigid_body + 0xc);
    hkVector4 buffer_a[16];
    hkVector4 buffer_b[16];
    if (child_a == 0)
    {
        s_component_child_frame *frame = shape->get_frame(child_b, buffer_a);
        component_frame_matrix(&frame->transform, matrix);
    }
    else if (child_b == 0)
    {
        s_component_child_frame *frame = shape->get_frame(child_a, buffer_a);
        component_frame_matrix(&frame->transform, matrix);
        matrix4x3_invert(matrix, matrix);
    }
    else
    {
        s_component_child_frame *frame_a = shape->get_frame(child_a, buffer_a);
        s_component_child_frame *frame_b = shape->get_frame(child_b, buffer_b);
        hkTransform inverse;
        s_extent_transform relative;
        inverse.transform_set_to_inverse(frame_a->transform);
        relative.compose((s_extent_transform const *)&frame_b->transform, (s_extent_transform const *)&inverse);
        component_frame_matrix((hkTransform const *)&relative, matrix);
    }
}

#include "physics_globals.h"
#include "vector_products.h"

void object_request_late_update(long object_index);
void vehicle_scale_impulse(long vehicle_index, vector3f *impulse);

/* caps a vector's length at maximum; true when it was longer */
PRIVATE __forceinline bool velocity_limit_length(vector3f *v, real maximum)
{
    real length_squared = v->k * v->k;
    length_squared += v->j * v->j;
    length_squared += v->i * v->i;
    bool limited = length_squared > maximum * maximum;
    if (limited)
        scale_vector_by_double(v, maximum / sqrt(length_squared), v);
    return limited;
}

/* Limits the speed of each rigid body to 100 units and its turning to 50 radians per second, copies its state
   into the component, and adds one tick of gravity to a body that is awake and neither keyframed nor fixed. A
   vehicle can change its gravity. Nothing happens while all bodies sleep. */
// @retail 0x1ced00
void havok_component_step_velocities(s_havok_component *component)
{
    if (TEST_FIELD_BIT(component->is_in_world) && havok_component_any_rigid_body_active(component))
    {
        vector3f change;
        real dt = g_game_time_globals->rate;
        real gravity = g_physics_globals->gravity;
        change.i = 0.0f;
        change.j = 0.0f;
        change.k = 0.0f - dt * gravity;
        object_request_late_update(component->object_index);
        if (!TEST_FIELD_BIT(component->ignores_gravity) &&
            ((1 << ((s_component_transform_header *)g_object_headers->data)[component->object_index & 0xffff].type) & 2))
            vehicle_scale_impulse(component->object_index, &change);
        for (long i = 0; i < component->rigid_bodies.size; i++)
        {
            if (havok_component_rigid_body_get(i, component)->m_motion->kind_code() != 6)
            {
                vector3f linear, angular;
                rigid_body_velocities_get(havok_component_rigid_body_get(i, component), &linear, &angular);
                if (velocity_limit_length(&linear, 100.0f))
                    havok_component_rigid_body_linear_velocity_set(i, component, &linear);
                if (velocity_limit_length(&angular, 50.0f))
                    havok_component_rigid_body_angular_velocity_set(i, component, &angular);
            }
            havok_component_rigid_body_state_update(i, component);
            if (havok_component_rigid_body_get(i, component)->body_is_simulating().m_bool &&
                !TEST_FIELD_BIT(component->ignores_gravity) &&
                havok_component_rigid_body_get(i, component)->m_motion->kind_code() != 6 &&
                !havok_component_rigid_body_get(i, component)->m_fixed)
                component->rigid_body_linear_velocity_change(i, &change);
        }
    }
}

struct s_component_frame_pair
{
    long unknown00;
    short node_a;
    short node_b;
    transform4x3f frame_a;
    transform4x3f frame_b;
};

struct s_component_frame_owner
{
    byte unknown00[0x48];
    s_component_node_body_model *physics;
};

struct s_component_frame_map
{
    long unknown00;
    char bodies[256];
    char fallback;
};

byte *__fastcall havok_world_get_fixed_body(hkWorld *world);

// Finds the two bodies of a joint and its frame in each. The frame of a node that is not the first of its
// body is moved into the frame of the body. Without a body for the second node the joint holds to the fixed
// body of the world, in the place where the first frame is now. The two searches for a child have no effect.
// @retail 0x1d7ef0
void havok_constraint_resolve_body_frames(hkTransform *frame_a, s_havok_component *component,
    s_component_frame_owner *owner, s_component_frame_map const *mapping, hkTransform *frame_b,
    hkRigidBody **body_a, hkRigidBody **body_b, s_component_frame_pair const *pair)
{
    long node_a = pair->node_a;
    long index_a = node_a == NONE ? mapping->fallback : mapping->bodies[node_a];
    long node_count = component->rigid_bodies.data[index_a].node_count;
    s_component_node_body_link *first = &owner->physics->bodies[component->rigid_bodies.data[index_a].nodes[0]];
    long child = 0;
    for (; child < node_count; child++)
    {
        if (owner->physics->bodies[component->rigid_bodies.data[index_a].nodes[child]].node == pair->node_a)
            break;
    }
    if (first->node != pair->node_a)
    {
        transform4x3f relative, matrix;
        havok_body_relative_node_transform(component, index_a, first->node, node_a, &relative);
        matrix4x3_concatenate(&relative, &pair->frame_a, &matrix);
        component_matrix_frame(&matrix, frame_a);
    }
    else
        component_matrix_frame(&pair->frame_a, frame_a);
    *body_a = component->rigid_bodies.data[index_a].rigid_body;
    long node_b = NONE;
    long index_b = NONE;
    if (pair->node_b != NONE)
    {
        node_b = pair->node_b;
        index_b = node_b == NONE ? mapping->fallback : mapping->bodies[node_b];
    }
    if (index_b != NONE)
    {
        long other_node_count = component->rigid_bodies.data[index_b].node_count;
        s_component_node_body_link *other_first = &owner->physics->bodies[component->rigid_bodies.data[index_b].nodes[0]];
        long other_child = 0;
        for (; other_child < other_node_count; other_child++)
        {
            if (owner->physics->bodies[component->rigid_bodies.data[index_b].nodes[other_child]].node == pair->node_b)
                break;
        }
        if (other_first->node != pair->node_b)
        {
            transform4x3f relative, matrix;
            havok_body_relative_node_transform(component, index_b, other_first->node, node_b, &relative);
            matrix4x3_concatenate(&relative, &pair->frame_b, &matrix);
            component_matrix_frame(&matrix, frame_b);
        }
        else
            component_matrix_frame(&pair->frame_b, frame_b);
        *body_b = component->rigid_bodies.data[index_b].rigid_body;
    }
    else
    {
        ((s_extent_transform *)frame_b)->compose(
            (s_extent_transform const *)&(*body_a)->m_motion->m_transform,
            (s_extent_transform const *)frame_a);
        *body_b = (hkRigidBody *)havok_world_get_fixed_body(g_physics_simulation_world);
    }
}

/* s_havok_component_element48 as havok_component_update_contact fills it in */
struct s_havok_component_contact_view
{
 word contact_id;
 byte field_2[0x1a];
 point3f position;
 vector3f normal;
 real separation;
 real impulse;
 byte field_3c[8];
 byte surface_flags;
 signed char rigid_body_index_a;
};
struct s_havok_contact_geometry
{
 hkVector4 position;
 hkVector4 normal;
};

/* The library's manager of the contact points between two bodies. havok_contact_get_properties gives the properties of a
   point by its id, which start with its impulse, and havok_contact_get_geometry its place and normal. */
class c_havok_contact_manager_view
{
public:
 virtual void havok_component_update_contact() = 0;
 virtual void havok_contact_manager_add_point() = 0;
 virtual void havok_contact_manager_remove_point() = 0;
 virtual void havok_contact_manager_refresh_points() = 0;
 virtual void havok_contact_manager_cleanup() = 0;
 virtual s_havok_friction *havok_contact_get_properties(word contact_id) = 0;
 virtual s_havok_contact_geometry *havok_contact_get_geometry(word contact_id) = 0;
};
struct s_scale_definition
{
 byte unknown00[0x2c];
 real scale;
};
struct s_scale_owner
{
 byte unknown00[0x3c];
 s_scale_definition *definition;
 real get_inverse_scale() const;
};
struct s_havok_body_motion_control : hkRigidBody
{
 void havok_body_set_linear_velocity(hkVector4 const &velocity);
 void havok_body_apply_point_impulse(hkVector4 const &impulse, hkVector4 const &point);
};

PRIVATE __forceinline __m128 havok_vector_sum_xyz(__m128 vector)
{
 __m128 sum_xy = _mm_add_ss(_mm_shuffle_ps(vector, vector, 0x55), vector);
 return _mm_add_ss(_mm_shuffle_ps(vector, vector, 0xaa), sum_xy);
}

PRIVATE __forceinline bool havok_component_has_recent_impact(s_havok_component const *component)
{
 long current_time = g_game_time_globals->game_time;
 return current_time - component->last_impact_time < real_to_long(g_game_time_globals->ticks_per_second * 0.35f);
}

PRIVATE __forceinline void havok_vector_copy_xyz(hkVector4 const *source, real *destination)
{
 real x = (*source)(0), z = (*source)(2), y = (*source)(1);
 destination[0] = x;
 destination[1] = y;
 destination[2] = z;
}

struct s_havok_collision_damage_flags
{
 word field_0 : 11;
 word needs_collision_damage_check : 1;
 word field_2 : 4;
};

// Refreshes a contact from the physics library: its place, its normal, turned round for the second body of
// the pair, and its impulse for each unit of the body's mass. The first body also gives the contact its
// friction. An impulse above 0.4, a surface with flag 8 or a recent impact has the object checked for
// collision damage. A known contact with a moving surface pushes a body that also rests on something else
// (mode 2): it gets a fifth of the momentum that the touching point lacks to 0.6 of the surface's velocity.
// @retail 0x1cf520
void havok_component_update_contact(s_havok_component_contact_view *contact, c_havok_contact_manager_view *contact_manager, bool is_new_contact, bool is_second_body, long component_index, long rigid_body_index)
{
 s_havok_contact_geometry *geometry = contact_manager->havok_contact_get_geometry(contact->contact_id);
 s_havok_friction *contact_properties = contact_manager->havok_contact_get_properties(contact->contact_id);
 s_havok_component *component = havok_component_get(component_index);
 contact->separation = geometry->position(3);
 havok_vector_copy_xyz(&geometry->position, (real *)&contact->position);
 havok_vector_copy_xyz(&geometry->normal, (real *)&contact->normal);
 // The result of this call is not used.
 component->rigid_bodies.data[rigid_body_index].rigid_body->m_motion->kind_code();
 hkRigidBody *body = component->rigid_bodies.data[rigid_body_index].rigid_body;
 real mass = MAX(1.0f, body->m_motion->getMass());
 real impulse_magnitude = *(real *)contact_properties >= 0.0f ? *(real *)contact_properties : 0.0f - *(real *)contact_properties;
 if (!real_value_is_finite(impulse_magnitude)) impulse_magnitude = 0.0f;
 contact->impulse = impulse_magnitude / mass;
 if (is_second_body)
  vector3f_scale(&contact->normal, -1.0f, &contact->normal);
 else havok_component_friction_get(contact_properties, component_index, (s_havok_material *)contact);
 if (contact->impulse > 0.4f || (contact->surface_flags & 8) || havok_component_has_recent_impact(component))
 {
  byte *object = *(byte **)(g_object_headers->data + (component->object_index & 0xffff) * 12 + 8);
  s_havok_collision_damage_flags *object_flags = (s_havok_collision_damage_flags *)(object + 0xc0);
  object_flags->needs_collision_damage_check = true;
 }
 if (!is_new_contact && (contact->surface_flags & 0x20))
 {
  if (component->rigid_bodies.data[contact->rigid_body_index_a].surface_velocity_mode == 2 && !TEST_FIELD_BIT(component->ignores_surface_velocity))
  {
   s_havok_component_rigid_body *body_entry = &component->rigid_bodies.data[contact->rigid_body_index_a];
   hkVector4 push_velocity;
   vector3f surface;
 vector3d_from_havok(&surface, &body_entry->conveyor_motion);
 havok_from_vector3d(&push_velocity, &surface);
   hkRigidBody *pushed_body = body_entry->rigid_body;
   __m128 scale = _mm_set_ss(0.6f);
   push_velocity.m_quad = _mm_mul_ps(_mm_shuffle_ps(scale, scale, 0), push_velocity.m_quad);
   __m128 velocity_squares = _mm_mul_ps(push_velocity.m_quad, push_velocity.m_quad);
   real speed_squared;
   _mm_store_ss(&speed_squared, havok_vector_sum_xyz(_mm_mul_ps(push_velocity.m_quad, push_velocity.m_quad)));
   if (speed_squared > 0.0000010000001f)
   {
    hkVector4 push_impulse, point_velocity;
    push_impulse.m_quad = push_velocity.m_quad;
    pushed_body->m_motion->getPointVelocity(geometry->position, point_velocity);
    __m128 length_squared = havok_vector_sum_xyz(velocity_squares);
    __m128 inverse_length_estimate = _mm_rsqrt_ss(length_squared);
    __m128 inverse_length = _mm_sub_ss(_mm_set_ss(3.0f), _mm_mul_ss(_mm_mul_ss(length_squared, inverse_length_estimate), inverse_length_estimate));
    inverse_length = _mm_mul_ss(_mm_mul_ss(_mm_set_ss(0.5f), inverse_length_estimate), inverse_length);
    __m128 push_direction = _mm_mul_ps(_mm_shuffle_ps(inverse_length, inverse_length, 0), push_velocity.m_quad);
    __m128 direction_products = _mm_mul_ps(point_velocity.m_quad, push_direction);
    real speed;
    _mm_store_ss(&speed, havok_vector_sum_xyz(direction_products));
    __m128 along = _mm_set_ss(speed);
    push_impulse.m_quad = _mm_sub_ps(push_impulse.m_quad, _mm_mul_ps(_mm_shuffle_ps(along, along, 0), push_direction));
    real impulse_scale = ((s_scale_owner *)pushed_body)->get_inverse_scale() * 0.2f;
    __m128 factor = _mm_set_ss(impulse_scale);
    push_impulse.m_quad = _mm_mul_ps(_mm_shuffle_ps(factor, factor, 0), push_impulse.m_quad);
    ((s_havok_body_motion_control *)pushed_body)->havok_body_apply_point_impulse(push_impulse, geometry->position);
   }
  }
 }
}

struct s_havok_contact_point_entry
{
 byte field_0[0x20];
 word contact_id;
 byte field_22[0xe];
};
struct s_havok_contact_point_list
{
 s_havok_contact_point_entry *points;
 long point_count;
};
struct s_havok_contact_body_view
{
 void *collision_shape;
 byte field_4[0x14];
 long collidable_kind;
 long field_1c;
 void *entity;
};
struct s_havok_contact_update_event
{
 c_havok_contact_manager_view *contact_manager;
 s_havok_contact_body_view *body_a;
 void **body_b;
 s_havok_contact_point_list **contact_points;
 void *receiving_entity;
};

// Refreshes the stored contacts between two bodies, one of them of this component, when the physics library
// has updated its contact points. The points are found by their ids.
// @retail 0x1d0770
void havok_component_refresh_pair_contacts(s_havok_contact_update_event *event, s_havok_component *component, long component_index,
 long other_component_index, long rigid_body_index, long other_rigid_body_index)
{
 for (long point_index = 0; point_index < (*event->contact_points)->point_count; ++point_index)
 {
  s_havok_contact_point_entry *point = &(*event->contact_points)->points[point_index];
  for (long contact_index = 0; contact_index < component->contacts.size; ++contact_index)
  {
   byte *contact = (byte *)&component->contacts.data[contact_index];
   if (*(word *)contact == point->contact_id && *(long *)(contact + 0x14) == other_component_index &&
    rigid_body_index == *(signed char *)(contact + 0x45) && other_rigid_body_index == *(signed char *)(contact + 0x46) &&
    event->body_a->collidable_kind == 1 && event->body_a->entity)
   {
    // motion_sample is never read. It is written this way to match the original's code.
    struct { void *volatile motion_sample; bool pool_iterator; } side;
    side.pool_iterator = event->body_a->entity != event->receiving_entity;
    if (side.pool_iterator) side.motion_sample = event->body_a->collision_shape;
    else side.motion_sample = *event->body_b;
    havok_component_update_contact((s_havok_component_contact_view *)contact, event->contact_manager, false, side.pool_iterator, component_index, rigid_body_index);
   }
  }
 }
}

struct s_havok_setup_object_header
{
 byte field_0[8];
 byte *instance;
};

// Builds the bodies of a crate. Bit 0 at +0x12c of the crate says that its highest body level is 0 or 1.
// @retail 0x1d56a0
void havok_component_build_crate_bodies(s_havok_component *component)
{
 byte *object = ((s_havok_setup_object_header *)g_object_headers->data)[component->object_index & 0xffff].instance;
 component->maximum_body_level = havok_component_build_from_model(component, 0, 0, 1);
 if (component->maximum_body_level <= 1)
  *(dword *)(object + 0x12c) |= 1;
 else
  *(dword *)(object + 0x12c) &= ~1;
}

void __stdcall havok_component_add_character_body(s_havok_component *component, void *character_physics, byte *physics_state,
 long living_layer, long fallen_layer, bool is_crouched, bool is_fallen);

// Builds the body of a creature from the character physics in its definition (+0xd4) and its physics state
// (+0x17c). In physics mode 3 it counts as fallen.
// @retail 0x1d6ca0
void havok_component_build_creature_body(s_havok_component *component)
{
 byte *object = ((s_havok_setup_object_header *)g_object_headers->data)[component->object_index & 0xffff].instance;
 havok_component_add_character_body(component, g_tag_instances[*(long *)object & 0xffff].bytes + 0xd4,
  object + 0x17c, 0xf, 0xf, 0, object[0x17c] == 3);
}

#include "havok_component_query_volumes.h"
#include "object_queries.h"
#include "vector_magnitudes.h"

extern hkWorld *g_physics_simulation_world;
struct s_vehicle_ray;
bool __stdcall collision_point_is_inside_solid(long flags, s_vehicle_ray const *ray, long ignore_object_index, long ignore_unit_index);
class c_bounded_query_world
{
public:
	bool havok_bounded_ray_find_nearest(s_vehicle_ray *ray, long excluded_component);
};
void havok_component_body_to_object(s_havok_component *component, transform4x3f const *matrix, transform4x3f *result);
void location_find_for_position(s_location *location, point3f const *point);

class c_contact_shape_view
{
public:
 virtual void slot0() = 0;
 virtual void slot1() = 0;
 virtual void slot2() = 0;
 virtual void slot3() = 0;
 virtual void slot4() = 0;
 virtual long type() = 0;
 long unknown04;
 long metadata;
};
struct s_havok_placement_ray
{
 point3f origin;
 vector3f displacement;
 real field_18;
 vector3f field_1c;
};

/* 27 directions as the bits of their reals, three for each: no direction, the axes and their diagonals. The
   last 9 point down. */
const dword g_havok_component_placement_direction_table[81] = {
 0x0, 0x0, 0x0, 0x3f800000, 0x0, 0x0, 0x0, 0x0, 0x3f800000,
 0x3f3504f3, 0x0, 0x3f3504f3, 0x3f13cd3a, 0x3f13cd3a, 0x3f13cd3a, 0x3f13cd3a, 0xbf13cd3a, 0x3f13cd3a,
 0x3f3504f3, 0x3f3504f3, 0x0, 0x3f3504f3, 0xbf3504f3, 0x0, 0x0, 0x3f3504f3, 0x3f3504f3,
 0x0, 0xbf3504f3, 0x3f3504f3, 0xbf800000, 0x0, 0x0, 0x0, 0x3f800000, 0x0,
 0x0, 0xbf800000, 0x0, 0xbf3504f3, 0xbf3504f3, 0x0, 0xbf3504f3, 0x3f3504f3, 0x0,
 0xbf3504f3, 0x0, 0x3f3504f3, 0xbf13cd3a, 0xbf13cd3a, 0x3f13cd3a, 0xbf13cd3a, 0x3f13cd3a, 0x3f13cd3a,
 0x0, 0x0, 0xbf800000, 0x3f3504f3, 0x0, 0xbf3504f3, 0xbf3504f3, 0x0, 0xbf3504f3,
 0x0, 0x3f3504f3, 0xbf3504f3, 0x0, 0xbf3504f3, 0xbf3504f3, 0x3f13cd3a, 0x3f13cd3a, 0xbf13cd3a,
 0x3f13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0xbf13cd3a, 0x3f13cd3a, 0xbf13cd3a
};

/* Looks for a free spot for a body's shape around target, at radius in one direction of the table after the
   other; the 9 directions that point down are tried only with allow_downward. With a minimum_radius the
   direction is shortened and pushed outward on the ground plane, and one that has no part on that plane is
   skipped. A spot is good when the shape touches nothing there, the point at offset from it is not inside
   something solid, it lies in a cluster of the level and, when there is a root_point, nothing but
   root_object_index is on the straight line from there to the point at offset. clear_position then gets the
   place of the object, and location its cluster. */
// @retail 0x1d48f0
bool s_havok_component::havok_component_find_clear_position(point3f *clear_position, long rigid_body_index, long collision_layer, point3f const *target,
 vector3f const *offset, s_location *location, real minimum_radius, real radius, bool allow_downward,
 point3f const *root_point, long root_object_index)
{
 c_contact_query_bounds_volume *reach_volume = NULL;
 long root_component_index = NONE;
 // No floating-point exceptions during the queries.
 _control87(0x9001f, 0x8001f);
 _mm_setcsr(_mm_getcsr() | 0x1f80);
 if (root_point)
 {
  // A box around the target that also holds the root point, for the rays from there.
  c_contact_query_bounds_info reach_info;
  real half_extent = radius + 0.001f;
  reach_info.lower.set(target->x - half_extent, target->y - half_extent, target->z - half_extent);
  reach_info.upper.set(target->x + half_extent, target->y + half_extent, target->z + half_extent);
  if (reach_info.lower(0) + 0.001f > root_point->x) reach_info.lower(0) = root_point->x - 0.001f;
  if (root_point->x > reach_info.upper(0) - 0.001f) reach_info.upper(0) = root_point->x + 0.001f;
  if (reach_info.lower(1) + 0.001f > root_point->y) reach_info.lower(1) = root_point->y - 0.001f;
  if (root_point->y > reach_info.upper(1) - 0.001f) reach_info.upper(1) = root_point->y + 0.001f;
  if (reach_info.lower(2) + 0.001f > root_point->z) reach_info.lower(2) = root_point->z - 0.001f;
  if (root_point->z > reach_info.upper(2) - 0.001f) reach_info.upper(2) = root_point->z + 0.001f;
  reach_info.filter = ((object_index + 1) << 16) | collision_layer;
  reach_volume = new c_contact_query_bounds_volume(&reach_info);
  ((c_contact_query_world *)g_physics_simulation_world)->add(reach_volume);
  if (root_object_index != NONE) root_component_index = havok_object_get(root_object_index)->havok_component_index;
 }
 bool is_found = false;
 long direction_count = 27 - (allow_downward ? 0 : 9); /* the last 9 point down */
 hkTransform body_transform;
 c_contact_query_transform_volume *shape_volume;
 {
  c_contact_query_transform_info shape_info;
  hkRigidBody *rigid_body = havok_component_rigid_body_get(rigid_body_index, this);
  c_contact_shape_view *body_shape = *(c_contact_shape_view **)((byte *)rigid_body + 0xc);
  // A swept shape (kind 0x17) gives way to the shape inside it.
  if (body_shape->type() == 0x17) body_shape = *(c_contact_shape_view **)((byte *)body_shape + 0x30);
  body_transform.set(rigid_body->m_motion->m_transform);
  shape_info.shape = body_shape;
  shape_info.transform.set(body_transform);
  shape_info.filter = ((object_index + 1) << 16) | collision_layer;
  shape_volume = new c_contact_query_transform_volume(&shape_info);
 }
 ((c_contact_query_world *)g_physics_simulation_world)->add(shape_volume);
 c_contact_presence presence;
 for (long direction_index = 0; direction_index < direction_count; ++direction_index)
 {
  vector3f direction = ((vector3f const *)g_havok_component_placement_direction_table)[direction_index];
  if (minimum_radius > 0.0f)
  {
   vector3f flat_direction = ((vector3f const *)g_havok_component_placement_direction_table)[direction_index];
   flat_direction.k = 0.0f;
   if (normalize3d(&flat_direction) == 0.0f) continue;
   vector3f radial;
   vector3f_scale(&flat_direction, minimum_radius, &radial);
   real shortening = (radius - minimum_radius) / radius;
   vector3f_scale(&direction, shortening, &direction);
   direction.i += radial.i;
   direction.j += radial.j;
   direction.k += radial.k;
  }
  clear_position->x = direction.i * radius + target->x;
  clear_position->y = direction.j * radius + target->y;
  clear_position->z = direction.k * radius + target->z;
  body_transform.m_translation.set(clear_position->x, clear_position->y, clear_position->z);
  presence.found = false;
  ((hkRigidBody *)shape_volume)->pose_write(body_transform);
  ((c_contact_query_dispatch *)shape_volume)->query(&presence);
  if (presence.found) continue;
  point3f offset_point = *clear_position;
  offset_point.x += offset->i;
  offset_point.y += offset->j;
  offset_point.z += offset->k;
  long ignored_object_index = object_index;
  if (collision_point_is_inside_solid(0x1480040d, (s_vehicle_ray const *)&offset_point, ignored_object_index, NONE)) continue;
  if (reach_volume)
  {
   s_havok_placement_ray reach_ray;
   reach_ray.origin = *root_point;
   vector3d_from_points3d(&reach_ray.origin, &offset_point, &reach_ray.displacement);
   if (((c_bounded_query_world *)reach_volume)->havok_bounded_ray_find_nearest((s_vehicle_ray *)&reach_ray, root_component_index) && !is_found) continue;
  }
  transform4x3f body_matrix;
  transform4x3f object_matrix;
  body_matrix.scale = 1.0f;
  body_matrix.forward.i = body_transform.m_rotation.m_col0(0);
  body_matrix.forward.j = body_transform.m_rotation.m_col0(1);
  body_matrix.forward.k = body_transform.m_rotation.m_col0(2);
  body_matrix.left.i = body_transform.m_rotation.m_col1(0);
  body_matrix.left.j = body_transform.m_rotation.m_col1(1);
  body_matrix.left.k = body_transform.m_rotation.m_col1(2);
  body_matrix.up.i = body_transform.m_rotation.m_col2(0);
  body_matrix.up.j = body_transform.m_rotation.m_col2(1);
  body_matrix.up.k = body_transform.m_rotation.m_col2(2);
  real_point3d_set(&body_matrix.position, body_transform.m_translation(0), body_transform.m_translation(1), body_transform.m_translation(2));
  havok_component_body_to_object(this, &body_matrix, &object_matrix);
  *clear_position = object_matrix.position;
  location_find_for_position(location, clear_position);
  is_found = location->cluster_index != NONE;
  if (is_found) break;
 }
 ((c_contact_query_world *)g_physics_simulation_world)->remove(shape_volume);
 component_body_release((c_havok_reference_counted *)shape_volume);
 if (reach_volume)
 {
  ((c_contact_query_world *)g_physics_simulation_world)->remove(reach_volume);
  havok_reference_remove((c_havok_reference_counted *)reach_volume);
 }
 _mm_setcsr(_mm_getcsr() & 0xffffffc0);
 _clearfp();
 _control87(0x9001f, 0xfffff);
 return is_found;
}
