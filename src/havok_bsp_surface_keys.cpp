// @flags /O2 /Gr
// The keys that name the child shapes of the level's physics shape: whether the thing behind a key is there
// at the moment, and the walk over all keys. Also how the collision model of an object is found, and the walk
// over its BSPs.
#include <string.h>
#include "base_definitions.h"
#include "globals.h"
#include "havok_bsp_surface_keys.h"
#include "havok_bsp_rigid_body.h"
#include "shape_user_value.h"
#include "shape_contact_listener.h"

struct c_shape_user_base : c_shape_counted_base
{
	dword user_value;
	c_shape_user_base() : user_value(0) {}
};

/* The empty shape, type 0x1b, which stands in for a surface that is not there at the moment. v6 is the slot
   for the bounds, which it leaves as they are; v7 gives the reach, 0; v8 is the ray test, always a miss. */
struct c_d : c_shape_user_base
{

	virtual ~c_d();
	static void __cdecl operator delete(void *block)
	{
		// This gives the memory back, although the allocator's function is named allocate.
		g_havok_memory_allocator->allocate((long)block, 0xc, 0x22);
	}
	virtual void *v3() { return ((c_havok_shape_user_value *)this)->havok_shape_get_base_type(); }
	virtual long v5();
	virtual void v6(long, long, long) {}
	virtual real v7(long);
	virtual void v8(byte *, long, long);
	virtual void slot_9(long a, long b, long c) { c_d::v6(a, b, c); }
	virtual void slot_10(long a, long b, long c) { c_d::v6(a, b, c); }
};

// @retail 0x1efaf0 deleting
c_d::~c_d()
{
}

// @retail 0x1efad0
long c_d::v5()
{
	return 0x1b;
}

// @retail 0x1efac0
real c_d::v7(long)
{
	return g_math_real_zero;
}

// @retail 0x1efae0
void c_d::v8(byte *a, long, long)
{
	*a = 0;
}

/* The data of a tag. The definition of an object has its model at model_index, and a model has its collision
   model at bsp_tag_index. */
struct s_tag_ref_data
{
	byte unknown00[0xc];
	long bsp_tag_index;
	byte unknown10[0x38 - 0x10];
	long model_index;
};

struct s_tag_instance_view
{
	byte unknown00[8];
	s_tag_ref_data *data;
	byte unknown0c[4];
};

struct s_object_view
{
	long tag_index;
	byte unknown04[0x116 - 4];
	short node_matrices_offset;
	byte unknown118[2];
	short region_permutations_offset;
};

struct s_object_header_view
{
	byte unknown00[8];
	s_object_view *object;
};

// Finds the model, the collision model, the permutations of the regions and the transforms of the nodes of an
// object. Returns false and sets nothing if the object has no collision model. The volatile read is there to
// match the original's code.
// @retail 0x1efb40
bool s_lookup::initialize(long object_handle)
{
	s_object_header_view *headers = (s_object_header_view *)g_object_headers->data;
	s_tag_instance_view *tags = (s_tag_instance_view *)g_tag_instances;
	s_object_view *object = headers[object_handle & 0xffff].object;
	s_tag_ref_data *definition = tags[object->tag_index & 0xffff].data;
	bool result = false;

	if (definition->model_index != NONE)
	{
		s_tag_ref_data *a = tags[definition->model_index & 0xffff].data;

		if (a->bsp_tag_index != NONE)
		{
			s_tag_ref_data *b = tags[a->bsp_tag_index & 0xffff].data;

			void *pa = (byte *)object + *(short volatile const *)&object->region_permutations_offset;
			void *pb = (byte *)object + object->node_matrices_offset;

			pointer_a = pa;
			handle = object_handle;
			tag_a = a;
			tag_b = b;
			pointer_b = pb;
			result = true;
		}
	}

	return result;
}

/* The collision model tag (s_table): its regions (s_group), their permutations (s_sub) and the BSPs of those
   (s_item). first is the node that a BSP moves with. */
struct s_item
{
	signed char first;
	byte unknown01[3];
	byte data[0x40];
};

struct s_sub
{
	long unknown00;
	long count;
	s_item *items;
	long unknown0c;
	long unknown10;
};

struct s_group
{
	long unknown00;
	long count;
	s_sub *subs;
};

struct s_table
{
	byte unknown00[0x1c];
	long count;
	s_group *groups;
};

/* the part of s_lookup that is needed here: table is its tag_b */
struct s_table_holder
{
	byte unknown00[8];
	s_table *table;
};

// Returns the collision BSP at a position of s_iterator. The lowest byte, the node, is not needed for that.
// @retail 0x1efd80
void *collision_model_object_resolve_bsp_key(s_table_holder *holder, dword position)
{
	s_group *group = &holder->table->groups[position >> 24];
	s_sub *sub = &group->subs[(position >> 16) & 0xff];

	return sub->items[(position >> 8) & 0xff].data;
}

/* Goes through the BSPs of a collision model: in each region (group) those of the permutation (sub) that is
   chosen in bytes, where NONE leaves the region out. position packs the place of current: first is the node
   that the BSP moves with, and item its index in the permutation. */
struct s_iterator
{
	s_table *table;
	signed char bytes[16];
	union
	{
		dword position;
		struct
		{
			byte first;
			byte item;
			byte sub;
			byte group;
		};
	};
	void *current;

	bool advance();
};

// Goes to the next BSP of the permutation, or to the first one of the next region whose chosen permutation
// has any. Returns false after the last BSP; position is NONE then, as it is before the first.
// @retail 0x1efca0
bool s_iterator::advance()
{
	long g = NONE;
	long sub_index;
	long item_index;
	s_sub *s = 0;
	bool next = true;

	if (position != NONE)
	{
  g = group;
  sub_index = sub;
		long current_item = item;
		s = &table->groups[g].subs[sub_index];

		if (s)
		{
			if (current_item + 1 < s->count)
			{
				item_index = current_item + 1;
				next = false;
			}
		}
	}

	if (next)
	{
		s_table *t = table;
		long count = t->count;

		for (;;)
		{
			g = g == NONE ? 0 : g + 1;

			if (g >= count)
			{
				g = NONE;
				break;
			}

			s_group *group_pointer = &t->groups[g];

			sub_index = bytes[g];
			if (sub_index >= 0 && sub_index < group_pointer->count)
			{
				s = &group_pointer->subs[sub_index];

				if (s->count > 0)
				{
					item_index = 0;
					break;
				}
			}
		}
	}

	if (g == NONE)
	{
		current = 0;
		position = NONE;
	}
	else
	{
		s_item *item_pointer = &s->items[item_index];

		position = ((((((sub_index & 0xff) | (g << 8)) << 8) | (item_index & 0xff)) << 8) | (item_pointer->first & 0xff));
		current = item_pointer->data;
	}

	return current != 0;
}

/* The regions of a model (s_mix_entry) and their permutations (s_mix_item). id is the region of the collision
   model that belongs to the region, and value the permutation there; 0xff stands for none. */
struct s_mix_item
{
	byte unknown00[5];
	byte value;
	byte unknown06[2];
};

struct s_mix_entry
{
	byte unknown00[4];
	byte id;
	byte unknown05[3];
	long count;
	s_mix_item *items;
};

struct s_mix_source
{
	byte unknown00[0x70];
	long count;
	s_mix_entry *entries;
};

struct s_mix_values
{
	signed char values[16];
};

/* an s_iterator as it is started; id is the address of the collision model */
struct s_mix_output
{
	long id;
	s_mix_values values;
	long position;
};

// Starts an s_iterator over the BSPs of a collision model. indices has the permutation of each region of the
// model, which source, the model, turns into those of the collision model; regions that nothing leads to are
// left out. Without source, indices are already those of the collision model. Without indices, the first
// permutation of each region is taken. No more than 16 regions count.
// @retail 0x1efbd0
void collision_model_bsp_iterator_initialize(dword id, s_mix_output *output, s_mix_source *source, signed char *indices)
{
	output->id = id;
	output->position = NONE;

	if (!indices)
	{
		memset(&output->values, 0, sizeof(output->values));
	}
	else if (!source)
	{
		output->values = *(s_mix_values *)indices;
	}
	else
	{
		long count = 16;
		long i;

		if (source->count <= 16)
			count = source->count;

		memset(&output->values, 0xff, sizeof(output->values));

		for (i = 0; i < count; i++)
		{
			s_mix_entry *entry = &source->entries[i];
			long index = indices[i];

			if (entry->id != 0xff && index >= 0 && index < entry->count)
			{
				s_mix_item *item = &entry->items[index];

				if (item->value != 0xff)
					output->values.values[(signed char)entry->id] = item->value;
			}
		}
	}
}

/* A key names a child of the level's shape (c_shape_global_owner). Its top three bits are the kind, the low
   16 bits an index, and the 13 bits between them name a part of the thing at that index:
   kind 1  a surface of the structure BSP
   kind 2  a whole instance of the level's geometry
   kind 3  scenery with a physics model; the index is its place in g_havok_scenery_map
   kind 4  scenery with a collision model only, by the same index
   kind 5  one surface of an instance of the geometry; the 13 bits are the surface
   For scenery the 13 bits are the region of its model (5 bits) and above them the permutation (8 bits). */

struct s_slot_entry_list;
extern s_slot_entry_list *g_structure_collision_bsp;
extern byte *g_breakable_surface_state;
extern long *g_havok_scenery_map;
long breakable_surface_is_intact(long index, long bit);

/* A collision surface. Bit 3 of flags marks a breakable surface, and bit is its number. */
struct s_surface_flags
{
	byte field_0[4];
	byte flags;
	byte bit;
	byte field_6[2];
};

/* the collision BSP of the structure */
struct s_surface_list
{
	byte field_0[0x28];
	long count;
	s_surface_flags *surfaces;
};

/* The tag of the structure BSP (s_surface_globals) with the definitions of its geometry (s_surface_owner) and
   their instances. */
struct s_surface_owner
{
	byte field_0[0x9c];
	s_surface_flags *surfaces;
	byte field_a0[0xc8 - 0xa0];
};

struct s_surface_instance
{
	byte field_0[0x34];
	short owner;
	byte field_36[0x58 - 0x36];
};

struct s_surface_globals
{
	byte field_0[0x13c];
	s_surface_owner *owners;
	long count;
	s_surface_instance *instances;
};

struct s_surface_object_header
{
	short salt;
	byte flags;
	byte type;
	byte field_4[4];
	s_object_view *object;
};

/* Tells whether the thing that a key names is there at the moment. A breakable surface must be whole; its bit
   lies behind the first byte of g_breakable_surface_state, which has 256 bits for each structure. Scenery
   must exist, must not be about to be deleted (header flag 0x10), and must show the permutation that the key
   names. Whole instances always count. owner is not used, but every caller computes it. */
// @retail 0x1ef3e0
bool havok_surface_key_is_active(void const *owner, dword key)
{
	bool result = true;
	long object_index = key & 0xffff;
	long surface_index = (key >> 16) & 0x1fff;
	switch (key >> 29)
	{
	case 5:
		{
			s_surface_globals *globals = (s_surface_globals *)g_loaded_level_section;
			s_surface_flags *surface = &globals->owners[globals->instances[object_index].owner].surfaces[surface_index];
			if ((surface->flags & 8) && !(byte)breakable_surface_is_intact(object_index, surface->bit))
				result = false;
		}
		break;
	case 1:
		{
			s_surface_flags *surface = &((s_surface_list *)g_structure_collision_bsp)->surfaces[object_index];
			if (surface->flags & 8)
			{
				long bit = surface->bit;
				if (bit != NONE && !(((dword *)(g_breakable_surface_state + 1))[g_scenario_loaded_structure * 8 + (bit >> 5)] & (1 << (bit & 31))))
					result = false;
			}
		}
		break;
	case 2:
		break;
	case 3:
	case 4:
		{
			long index = g_havok_scenery_map[object_index];
			if (index == NONE)
				result = false;
			else
			{
				s_surface_object_header *header = &((s_surface_object_header *)g_object_headers->data)[index & 0xffff];
				if (header->flags & 0x10)
					result = false;
				else
				{
					long region = surface_index & 31;
					__assume(region < 32);
					s_object_view *object = header->object;
					signed char *values = (signed char *)object + object->region_permutations_offset;
					__assume(values != NULL);
					if (values[region] != ((surface_index >> 5) & 0xff))
						result = false;
				}
			}
		}
		break;
	default:
		__assume(0);
	}
	return result;
}

struct s_surface_key_array
{
	dword *keys;
	long count;
};

// Takes the keys of things that are not there at the moment out of the list. The others keep their order.
// @retail 0x1eece0
void havok_bsp_filter_surface_keys(s_surface_key_array *array, void *owner)
{
 long index = 0;
 if (array->count > 0)
 {
  do
  {
   /* the address of c_shape_owner::object */
   if (!havok_surface_key_is_active((byte *)owner + 0x14, array->keys[index]))
   {
    array->count--;
    for (long i = index; i < array->count; i++)
     array->keys[i] = array->keys[i + 1];
    index--;
   }
  } while (++index < array->count);
 }
}

struct s_bsp3d;
long bsp3d_find_leaf(s_bsp3d *bsp, long index, point3f *point);

bool collision_model_is_point_inside(s_lookup *lookup, const point3f *point);

/* What object_model_bind_transforms finds for an object with a physics model. The last four bytes of
   model_references are the address of the model's tag data, node_indices that of the physics model's. */
struct s_physics_node_matrices
{
 byte unknown00[8];
 transform4x3f root_matrix;
 byte model_references[0x48 - 0x3c];
 short *node_indices;
 byte unknown4c[4];
 transform4x3f *field_50;
};

bool object_model_bind_transforms(s_physics_node_matrices *matrices, long object_index);

/* A permutation of a region of a model. second is the permutation of the collision model that belongs to it,
   and third that of the physics model; NONE stands for none. */
struct s_model_choice
{
 long field_0;
 signed char first;
 signed char second;
 signed char third;
 byte field_7;
};

/* A region of a model. first is the region of the collision model that belongs to it, and second that of the
   physics model; NONE stands for none. */
struct s_model_region
{
 long field_0;
 signed char first;
 signed char second;
 short field_6;
 long count;
 s_model_choice *choices;
};

struct s_model_regions
{
 byte field_0[0x70];
 long count;
 s_model_region *regions;
};

PRIVATE inline bool surface_object_has_physics(long object_index)
{
 s_physics_node_matrices info;
 return object_model_bind_transforms(&info, object_index);
}

// Finds the next permutation of a scenery object's model that supplies a shape. position and the result are
// the 13 middle bits of a key; NONE starts with the first permutation and is returned after the last. With a
// physics model, a permutation counts if its first body has a level (at +0x1e) above 1. Without one, it
// counts if the collision model has a permutation for it.
// @retail 0x1ef500
long havok_scenery_next_collision_permutation(long object_index, long position)
{
 long region_index;
 long choice_index;
 long result = NONE;
 if (position == NONE)
 {
  region_index = 0;
  choice_index = NONE;
 }
 else
 {
  region_index = position & 31;
  choice_index = (position >> 5) & 255;
 }
 if (surface_object_has_physics(object_index))
 {
  s_physics_node_matrices info;
  object_model_bind_transforms(&info, object_index);
  s_model_regions *model = *(s_model_regions **)&info.model_references[8];
  byte *physics = (byte *)info.node_indices;
  for (; result == NONE && region_index < model->count; ++region_index)
  {
   s_model_region *region = &model->regions[region_index];
   if (region->second != NONE)
   {
    for (++choice_index; result == NONE && choice_index < region->count; ++choice_index)
    {
     s_model_choice *choice = &region->choices[choice_index];
     if (choice->third != NONE)
     {
      byte *groups = *(byte **)(physics + 0xc4);
      byte *entries = *(byte **)(groups + region->second * 12 + 8);
      byte *entry = entries + choice->third * 12;
      if (*(long *)(entry + 4) > 0)
      {
       long index = **(short **)(entry + 8);
       byte *bodies = *(byte **)(physics + 0x3c);
       if (*(short *)(bodies + index * 0x90 + 0x1e) > 1)
        result = region_index | (choice_index << 5);
      }
     }
    }
   }
   choice_index = NONE;
  }
 }
 else
 {
  s_object_view *object = ((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
  byte *definition = g_tag_instances[object->tag_index & 0xffff].bytes;
  s_model_regions *model = (s_model_regions *)g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
  for (; result == NONE && region_index < model->count; ++region_index)
  {
   s_model_region *region = &model->regions[region_index];
   if (region->first != NONE)
   {
    for (++choice_index; result == NONE && choice_index < region->count; ++choice_index)
    {
     if (region->choices[choice_index].second != NONE)
     {
      result = region_index | (choice_index << 5);
      break;
     }
    }
   }
   choice_index = NONE;
  }
 }
 return result;
}

bool scenery_has_collision_surfaces(long object_index);

// Counts the permutations that havok_scenery_next_collision_permutation finds for a scenery object.
// @retail 0x1ef8d0
long havok_scenery_count_collision_permutations(long object_index)
{
 long count = 0;
 if (scenery_has_collision_surfaces(object_index))
 {
  s_object_view *object = ((s_object_header_view *)g_object_headers->data)[object_index & 0xffff].object;
  byte *definition = g_tag_instances[object->tag_index & 0xffff].bytes;
  s_model_regions *model = (s_model_regions *)g_tag_instances[*(long *)(definition + 0x38) & 0xffff].bytes;
  if (model->count > 0)
  {
   long position = havok_scenery_next_collision_permutation(object_index, NONE);
   while (position != NONE)
   {
    ++count;
    position = havok_scenery_next_collision_permutation(object_index, position);
   }
  }
 }
 return count;
}

// Returns the number of scenery placements in the scenario. Scenery is object type 6, and +0xa of its type
// definition is the place of their list in the scenario.
static __forceinline long surface_object_count()
{
 short offset = *(short *)((byte *)g_object_type_definition_table[6] + 0xa);
 return *(long *)((byte *)g_scenario + offset);
}

// Tells whether a place in g_havok_scenery_map has an object that supplies a shape and lies in a cluster.
static __forceinline bool surface_object_has_choices(long index, long *objects, s_record_pool *pool)
{
 long object_index = objects[index];
 return object_index != NONE && havok_scenery_count_collision_permutations(object_index) &&
  *(short *)((byte *)pool->data + (objects[index] & 0xffff) * 12 + 4) != NONE;
}

// Finds the next place in g_havok_scenery_map after index whose object supplies a shape and lies in a
// cluster, or NONE.
// @retail 0x1ef810
long havok_bsp_find_next_scenery(long index)
{
 long *objects = g_havok_scenery_map;
 s_record_pool *pool = g_object_headers;
 ++index;
 if (index < surface_object_count())
 {
  long next = index + 1;
  while (!surface_object_has_choices(index, objects, pool))
  {
   if (next >= surface_object_count()) break;
   ++index;
   ++next;
  }
 }
 if (index >= surface_object_count() || !surface_object_has_choices(index, objects, pool))
  index = NONE;
 return index;
}

/* Returns the key after the given one, or NONE after the last: first the surfaces of the structure, then the
   instances of geometry that have surfaces, then the permutations of the scenery. The last surface of the
   structure is left out if bit 4 of its flags is set. The keys are not tested with
   havok_surface_key_is_active. */
// @retail 0x1ef6d0
dword c_shape_global_owner::next_key(dword key) const
{
 s_surface_list *world = (s_surface_list *)g_structure_collision_bsp;
 long count = world->count;
 if (world->count > 0)
 {
  s_surface_flags const *last = &world->surfaces[world->count - 1];
  if (last->flags & 0x10) --count;
 }
 long *objects = g_havok_scenery_map;
 long index = key & 0xffff;
 long position = (key >> 16) & 0x1fff;
 long kind = key >> 29;
 if (kind == 1)
 {
  if (index < count - 1) return (index + 1) | 0x20000000;
  index = NONE;
 }
 if (kind == 1 || kind == 2)
 {
  s_surface_globals *globals = (s_surface_globals *)g_loaded_level_section;
  if (globals->count > 0)
  {
   for (; index < globals->count - 1; ++index)
   {
    s_surface_owner *owner = &globals->owners[globals->instances[index + 1].owner];
    if (*(long *)((byte *)owner + 0x98) > 0)
     return (index + 1) | 0x40000000;
   }
  }
  index = NONE;
 }
 long object_index;
 long next_position = NONE;
 if (index != NONE)
 {
  object_index = objects[index];
  if (object_index != NONE)
   next_position = havok_scenery_next_collision_permutation(object_index, position);
 }
 if (next_position == NONE)
 {
  index = havok_bsp_find_next_scenery(index);
  if (index != NONE)
  {
   object_index = objects[index];
   next_position = havok_scenery_next_collision_permutation(object_index, NONE);
  }
 }
 if (index != NONE)
 {
  s_physics_node_matrices info;
  long next_kind = object_model_bind_transforms(&info, object_index) ? 3 : 4;
  return (((next_kind << 13) | next_position) << 16) | index;
 }
 return (dword)NONE;
}

#include <new>

// Builds the empty shape in the caller's storage.
c_a *surface_empty_shape(void *storage)
{
 return new (storage) c_d;
}

struct s_bsp_collision_tree;
struct s_bsp_trace_result
{
 real field_0;
 plane3f const *field_4;
 long field_8;
 long field_c;
 long field_10;
 byte field_14;
 byte field_15;
 short field_16;
 long field_18;
 long field_1c[256];
};

struct s_bsp_trace_context
{
 dword field_0;
 s_bsp_collision_tree const *field_4;
 short field_8;
 dword const *field_c;
 point3f const *field_10;
 vector3f const *field_14;
 s_bsp_trace_result *field_18;
 long field_1c;
 byte field_20;
 long field_24;
};

struct s_lookup_ray_result
{
 dword position;
 short node;
 short item;
 s_bsp_trace_result hit;
};

void matrix4x3_invert(const transform4x3f *matrix, transform4x3f *inverse);
bool __stdcall collision_bsp_trace_node(s_bsp_trace_context *query, long root, real start, real end);

// No ray hits this shape. It uses the code of c_d::v8 to match the original's code.
void c_shape_contact_listener::clear_hit(byte *answer, long ray, long hit)
{
	((c_d *)this)->c_d::v8(answer, ray, hit);
}
