// @flags /O2 /Ob1 /arch:SSE /Gr
/* Objects can carry liquid effects whose arcs start at a named marker.
   The game keeps up to 64 liquids in a pool and advances the noise of each arc separately. */

#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"

s_record_pool *g_liquids;

struct s_liquid_instance
{
	short salt;
	byte flags;
	byte field_3;
	real time;
	long tag_index;
	long object_index;
	real value;
	point3f point;
	byte entries[0xf0];
};

struct s_liquid_kind_view
{
	byte unknown00[2];
	short behavior_kind;
};

// @retail 0xc3a40
void liquids_initialize()
{
	g_liquids = data_new_inlined("liquid", 64, 0x110, 0, g_game_state_allocator);
}

// Activation discards any liquids left in the pool.
// @retail 0xc3a80
void liquids_activate()
{
	s_record_pool *array = g_liquids;
	array->valid = true;
	record_pool_release_all(array);
}

// @retail 0xc3aa0
void liquids_deactivate()
{
	g_liquids->valid = false;
}

// The game state allocator owns the storage, so disposal only drops the reference.
// @retail 0xc3ab0
void liquids_dispose()
{
	if (g_liquids)
		g_liquids = 0;
}

// @retail 0xc3cc0
void __stdcall liquid_delete(long index)
{
	s_record_pool *array = g_liquids;
	if (array && array->valid && index != NONE)
		record_pool_release(array, index);
}

long __stdcall liquid_create_or_retarget(long tag_index, long object_index);
void __stdcall liquids_update(real step);

/* Entry 2 of g_object_widget_type_table holds these seven callbacks in order,
   immediately after the 'tdtl' tag and a 32-bit zero. */
struct s_liquid_callbacks
{
    void (*initialize)();
    void (*activate)();
    void (*deactivate)();
    void (*dispose)();
    long (__stdcall *create)(long, long);
    void (__stdcall *release)(long);
    void (__stdcall *update)(real);
};

struct s_widget_type;
extern s_widget_type g_object_widget_type_table[3];

// Each liquid has room for three 80-byte noise records. The caller supplies the arc index.
// An inactive pool or a liquid index of NONE gives a null result.
// @retail 0xc4210
byte *liquid_get_arc_noise(long index, long element_index)
{
	s_record_pool *array = g_liquids;
	byte *result = 0;
	if (array && array->valid && index != NONE)
	{
		s_liquid_instance *liquid = (s_liquid_instance *)array->data + (index & 0xffff);
		result = (byte *)liquid + 0x20 + element_index * 0x50;
	}
	return result;
}

// The collision test uses this index to ignore the source object. An inactive pool or
// a liquid index of NONE gives NONE. The lookup does not check whether the slot is occupied.
// @retail 0xc4250
long liquid_get_object(long index)
{
	s_record_pool *array = g_liquids;
	long result = NONE;
	if (array && array->valid && index != NONE)
		result = ((s_liquid_instance *)array->data)[index & 0xffff].object_index;
	return result;
}

struct s_liquid_object_tree
{
	byte unknown00[0xc];
	long next_sibling;
	long first_child;
};

struct s_liquid_object_header
{
	byte unknown00[8];
	s_liquid_object_tree *object;
};

// The search visits the starting object and its descendants before moving to the next sibling.
// It returns the target index on a match and NONE otherwise.
// @retail 0xc4280
long __stdcall object_tree_find_object(long object_index, long target_index)
{
	long result = NONE;
	if (object_index == target_index)
		return object_index;
	s_liquid_object_tree *object = ((s_liquid_object_header *)g_object_headers->data)[object_index & 0xffff].object;
	if (object->first_child != NONE)
		result = object_tree_find_object(object->first_child, target_index);
	if (result == NONE && object->next_sibling != NONE)
		result = object_tree_find_object(object->next_sibling, target_index);
	return result;
}

// Effects set the opacity of every matching kind 0 liquid on the object. The value stays in
// the range 0 to 1 and can follow the fraction of an effect event still to run.
// @retail 0xc40f0
void liquid_set_opacity_on_object(long tag_index, long object_index, real value)
{
	s_record_pool *array = g_liquids;

	if (array && array->valid && tag_index != NONE && object_index != NONE)
	{
		s_liquid_kind_view *definition = (s_liquid_kind_view *)g_tag_instances[tag_index & 0xffff].bytes;
		long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

		while (datum != NONE)
		{
			s_liquid_instance *element = (s_liquid_instance *)array->data + (datum & 0xffff);

			// The repeated kind check matches the original's code.
			if (element->object_index == object_index && element->tag_index == tag_index &&
				((s_liquid_kind_view *)g_tag_instances[element->tag_index & 0xffff].bytes)->behavior_kind == 0 &&
				definition->behavior_kind == 0)
			{
				real clamped;

				if (0.0f > value)
					clamped = 0.0f;
				else if (value > 1.0f)
					clamped = 1.0f;
				else
					clamped = value;
				element->value = clamped;
			}
			datum = data_datum_index(array, record_pool_get_next_used_index(array, datum == NONE ? 0 : (datum & 0xffff) + 1));
		}
	}
}


struct s_liquid_element_ab
{
    byte unknown00[0xec];
};

/* The enabled field holds the name of the marker where the arc starts. */
struct s_liquid_definition_ab
{
    byte unknown00[2];
    short kind;
    long enabled;
    byte unknown08[0x68 - 8];
    long count;
    s_liquid_element_ab *elements;
};
struct s_liquid_creation_header_ab
{
    short salt;
    byte flags;
    byte type;
    byte unknown04[4];
    byte *object;
};
struct s_object;
s_object *object_try_get(long object_index, dword type_mask);
long object_get_root(long object_index);
point3f *object_get_world_position(long object_index, point3f *result);
struct s_random_draw;
void liquid_noise_randomize(s_random_draw *draw);

static __forceinline long liquid_datum_ab(s_record_pool *pool, long index)
{
    long result = NONE;
    if (index != NONE)
        result = (*(short *)(pool->data + index * pool->size) << 16) | index;
    return result;
}

extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Creating a liquid requires a marker name. Kind 2 always returns NONE.
// On a projectile, kind 2 moves the endpoints of kind 1 liquids in the owner's object tree
// to the projectile's current position and restarts their fade.
// @retail 0xc3ad0
long __stdcall liquid_create_or_retarget(long tag_index, long object_index)
{
    long result = NONE;
    s_record_pool *pool = g_liquids;
    if (pool && pool->valid && tag_index != NONE && object_index != NONE)
    {
        real time;
        if (g_game_time_globals && g_game_time_globals->active)
            time = g_game_time_globals->game_time * g_game_time_globals->rate;
        else
            time = 0.0f;
        s_liquid_definition_ab *definition = (s_liquid_definition_ab *)g_tag_instances[tag_index & 0xffff].bytes;
        if (definition->kind == 2)
        {
            s_liquid_creation_header_ab *header = &((s_liquid_creation_header_ab *)g_object_headers->data)[object_index & 0xffff];
            if (header->type == 5)
            {
                long owner = *(long *)(header->object + 0xc8);
                tag_index = object_get_root(owner);
                if (object_try_get(owner, 0xffffffff))
                {
                    long index = liquid_datum_ab(pool, record_pool_get_next_used_index(pool, 0));
                    while (index != NONE)
                    {
                        s_liquid_instance *liquid = &((s_liquid_instance *)pool->data)[index & 0xffff];
                        s_liquid_definition_ab *other = (s_liquid_definition_ab *)g_tag_instances[liquid->tag_index & 0xffff].bytes;
                        if (other->kind == 1 && object_tree_find_object(tag_index, liquid->object_index) != NONE)
                        {
                            object_get_world_position(object_index, &liquid->point);
                            liquid->time = time;
                        }
                        index = record_pool_next_used(pool, index);
                    }
                }
            }
        }
        else if (definition->enabled)
        {
            result = record_pool_allocate(pool);
            if (result != NONE)
            {
                s_liquid_instance *liquid = &((s_liquid_instance *)pool->data)[result & 0xffff];
                liquid->flags = (liquid->flags & ~2) | 1;
                liquid->time = definition->kind == 0 ? -1.0f : 0.0f;
                liquid->field_3 = 0;
                /* The repeated stores and the barrier match the original's code. */
                real value;
                if (definition->kind == 0)
                {
                    value = 0.0f;
                    liquid->object_index = object_index;
                }
                else
                {
                    value = 1.0f;
                    _ReadWriteBarrier();
                    liquid->object_index = object_index;
                }
                liquid->value = value;
                liquid->tag_index = tag_index;
                for (long i = 0; i < definition->count; i++)
                    liquid_noise_randomize((s_random_draw *)(liquid->entries + i * 0x50));
            }
        }
    }
    // The volatile read at the common return matches the original's code.
    return *(volatile long *)&result;
}
#pragma function(_ReadWriteBarrier)

#include "object_markers.h"

struct s_first_person_marker;
short first_person_weapon_get_markers(long weapon_index, long marker_name, s_first_person_marker *markers, short count);
bool object_is_in_first_person_view(long object_index);
void liquid_queue_draw(byte type, long object_index, long tag_index, long liquid_index,
    point3f const *position, point3f const *endpoint, vector3f const *first,
    vector3f const *second, real opacity);

// Only pass zero queues the liquid. In first person, the weapon supplies its own marker.
// Kind 0 keeps its assigned opacity and uses time -1 to skip the age test. Other liquids fade
// to zero over a third of a second.
// @retail 0xc3cf0
void __stdcall liquid_submit_for_draw(short pass, long liquid_index)
{
    s_record_pool *pool = g_liquids;
    if (pool && pool->valid && pass == 0 && liquid_index != NONE)
    {
        real time;
        if (g_game_time_globals && g_game_time_globals->active)
            time = g_game_time_globals->game_time * g_game_time_globals->rate;
        else
            time = 0.0f;
        s_liquid_instance *liquid = &((s_liquid_instance *)pool->data)[liquid_index & 0xffff];
        if ((liquid->flags & 1) && liquid->object_index != NONE &&
            (liquid->time == -1.0f || liquid->time >= time - (1.0f / 3.0f)))
        {
            s_liquid_definition_ab *definition = (s_liquid_definition_ab *)g_tag_instances[liquid->tag_index & 0xffff].bytes;
            byte weapon_view = 0;
            s_object_marker marker;
            long count;
            if (object_is_in_first_person_view(liquid->object_index))
            {
                long marker_name = definition->enabled;
                long object_index = liquid->object_index;
                count = first_person_weapon_get_markers(object_index, marker_name,
                    (s_first_person_marker *)&marker, 1);
                weapon_view = 1;
            }
            else
            {
                long marker_name = definition->enabled;
                long object_index = liquid->object_index;
                count = object_find_markers(object_index, marker_name, &marker, 1, false);
            }
            if (count > 0)
            {
                real opacity;
                if (definition->kind != 0)
                {
                    real faded = (time - liquid->time - (1.0f / 3.0f)) * -3.0f;
                    if (faded < 0.0f)
                        return;
                    if (faded > 1.0f)
                        opacity = 1.0f;
                    else
                        opacity = faded;
                }
                else
                    opacity = liquid->value;
                if (opacity > 0.0f)
                    liquid_queue_draw(weapon_view, liquid->object_index, liquid->tag_index, liquid_index,
                        &marker.matrix.position, &liquid->point, &marker.matrix.forward, &marker.matrix.up, opacity);
            }
        }
    }
}

bool object_or_parent_hidden(long object_index);
bool item_is_held_in_hand(long object_index);

// A hidden object or parent normally hides the liquid too. An item held in hand still shows it.
// @retail 0xc3e90
void liquids_submit_visible()
{
    s_record_pool *pool = g_liquids;
    if (pool && pool->valid)
    {
        long index = liquid_datum_ab(pool, record_pool_get_next_used_index(pool, 0));
        while (index != NONE)
        {
            s_liquid_instance *liquid = &((s_liquid_instance *)pool->data)[index & 0xffff];
            if ((liquid->flags & 1) && liquid->object_index != NONE)
            {
                long object_index = liquid->object_index;
                if (object_or_parent_hidden(object_index))
                {
                    s_liquid_creation_header_ab *header = &((s_liquid_creation_header_ab *)g_object_headers->data)[object_index & 0xffff];
                    if (!((1 << header->type) & 0x1c) || !item_is_held_in_hand(object_index))
                        goto next;
                }
                liquid_submit_for_draw(0, index);
            }
        next:
            index = liquid_datum_ab(pool, record_pool_get_next_used_index(pool, index == NONE ? 0 : (index & 0xffff) + 1));
        }
    }
}

struct s_random_draw_definition;
void __stdcall liquid_noise_advance(s_random_draw *draw, const s_random_draw_definition *definition, real elapsed);

// Each active arc advances by the step in seconds. If game time moves backwards, a liquid's
// fade cannot start later than the new game time.
// @retail 0xc3f90
void __stdcall liquids_update(real step)
{
    real const *step_reference = &step;
    if (g_liquids && g_liquids->valid)
    {
        real time;
        if (g_game_time_globals && g_game_time_globals->active)
            time = (real)g_game_time_globals->game_time * g_game_time_globals->rate;
        else
            time = 0.0f;
        long index = liquid_datum_ab(g_liquids, record_pool_get_next_used_index(g_liquids, 0));
        while (index != NONE)
        {
            s_liquid_instance *liquid = &((s_liquid_instance *)g_liquids->data)[index & 0xffff];
            s_liquid_definition_ab *definition = (s_liquid_definition_ab *)g_tag_instances[liquid->tag_index & 0xffff].bytes;
            if (liquid->time > time)
                liquid->time = time;
            if ((liquid->flags & 1) && liquid->object_index != NONE)
            {
                for (long i = 0; i < definition->count; i++)
                    liquid_noise_advance((s_random_draw *)(liquid->entries + i * 0x50), (const s_random_draw_definition *)&definition->elements[i], *step_reference);
            }
            index = liquid_datum_ab(g_liquids, record_pool_get_next_used_index(g_liquids, index == NONE ? 0 : (index & 0xffff) + 1));
        }
    }
}
