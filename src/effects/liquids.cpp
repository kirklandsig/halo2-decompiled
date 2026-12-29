// @flags /O2 /Ob1 /arch:SSE /Gr
/* A liquid is an effect drawn as strips of sprites along arcs. Objects can carry liquids whose arcs start at a named
   marker. The game keeps up to 64 liquids in a pool and advances the noise of each arc separately.
   liquid_create_or_retarget creates a liquid or uses a projectile to move the far end of existing ones.
   liquid_submit_for_draw finds the marker, applies the fade and queues the liquid for liquid_draw. */

#include "object_kinds.h"
#include "object_datum.h"
#include "base_definitions.h"
#include "globals.h"
#include "data_array.h"
#include "liquids.h"
#include "object_widgets.h"
#include "record_pool.h"
#include "record_pool_slot.h"
#include "object_queries.h"
#include "simulation_entity_create.h"
#include "liquid_draw.h"
#include "first_person_users.h"
#include "render_visibility_lists.h"
#include "render_device.h"
#include "items.h"
#include "level_limits.h"

enum
{
	k_maximum_liquids = 64,
	_liquid_draw_pass_view = 0
};

#define k_liquid_maximum_arcs 3
#define k_liquid_arc_noise_size 0x50	/* s_liquid_arc_noise in liquid_draw.cpp */
#define k_liquid_active_flag 1
#define k_liquid_unused_flag 2	/* Creation clears it. Nothing sets or reads it. */
#define k_liquid_no_fade_time -1.0f
#define k_liquid_fade_duration (1.0f / 3.0f)
#define k_liquid_fade_rate 3.0f

s_record_pool *g_liquids;

/* One liquid in the pool. Effect-driven liquids use the opacity that their effect sets. Targeted liquids fade
   from fade_start_time (in game seconds) and end at endpoint, the origin until a projectile supplies a position. */
struct s_liquid_instance
{
	short salt; /* Generation number of this slot, stored in the high half of the liquid index. */
	byte flags;
	byte unused03;	/* Creation clears this byte. Nothing reads it. */
	real fade_start_time;	/* k_liquid_no_fade_time for an effect-driven liquid */
	long tag_index;
	long object_index;
	real opacity;
	point3f endpoint;
	// Each row holds one s_liquid_arc_noise. Only liquid_draw.cpp defines its fields,
	// so the noise routines take each row through a cast to that record.
	byte arc_noise[k_liquid_maximum_arcs][k_liquid_arc_noise_size];
};
CHECK_SIZE(s_liquid_instance, 0x110);

// Creates the pool of liquids in the game state.
// @retail 0xc3a40
void liquids_initialize()
{
	g_liquids = data_new_inlined("liquid", k_maximum_liquids, sizeof(s_liquid_instance), 0, g_game_state_allocator);
}

// Makes the pool ready for use. Any liquids left in it are discarded.
// @retail 0xc3a80
void liquids_activate()
{
	s_record_pool *array = g_liquids;
	array->valid = true;
	record_pool_release_all(array);
}

// Marks the liquid pool inactive when a map ends.
// @retail 0xc3aa0
void liquids_deactivate()
{
	g_liquids->valid = false;
}

// Drops the reference to the pool. The game state allocator owns the storage.
// @retail 0xc3ab0
void liquids_dispose()
{
	if (g_liquids)
		g_liquids = 0;
}

// Releases one liquid. An inactive pool or an index of NONE has no effect.
// @retail 0xc3cc0
void __stdcall liquid_delete(long index)
{
	s_record_pool *array = g_liquids;
	if (array && array->valid && index != NONE)
		record_pool_release(array, index);
}

/* The callbacks that make liquids a type of object widget, an attachment like antennas and cloth. No code uses this
   record. The table g_object_widget_type_table in object_widgets.cpp declares its entries as s_widget_type.
   Entry 2 holds these seven callbacks in order, immediately after the 'tdtl' tag and a 32-bit zero. */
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

// Returns the noise record of one arc. Each liquid has room for three of 80 bytes. The caller supplies the arc index.
// An inactive pool or a liquid index of NONE gives a null result.
// @retail 0xc4210
byte *liquid_get_arc_noise(long index, long arc_index)
{
	s_record_pool *array = g_liquids;
	byte *result = 0;
	if (array && array->valid && index != NONE)
	{
		s_liquid_instance *liquid = (s_liquid_instance *)array->data + (index & k_record_pool_index_mask);
		result = liquid->arc_noise[arc_index];
	}
	return result;
}

// Returns the index of the object that carries the liquid. The collision test of an arc ignores that object.
// An inactive pool or a liquid index of NONE gives NONE. The lookup does not check whether the slot is occupied.
// @retail 0xc4250
long liquid_get_object(long index)
{
	s_record_pool *array = g_liquids;
	long result = NONE;
	if (array && array->valid && index != NONE)
		result = ((s_liquid_instance *)array->data)[index & k_record_pool_index_mask].object_index;
	return result;
}

// Looks for an object in a tree of attached objects. Returns the target index on a match and NONE otherwise.
// The search visits the starting object and its descendants before moving to the next sibling.
// @retail 0xc4280
long __stdcall object_tree_find_object(long object_index, long target_index)
{
	long result = NONE;
	if (object_index == target_index)
		return object_index;
	s_object_common_datum *object =
		((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask].object;
	if (object->first_child_index != NONE)
		result = object_tree_find_object(object->first_child_index, target_index);
	if (result == NONE && object->next_sibling_index != NONE)
		result = object_tree_find_object(object->next_sibling_index, target_index);
	return result;
}

// Sets the opacity of every effect-driven liquid with this tag on the object. The value stays in
// the range 0 to 1 and can follow the fraction of an effect event still to run.
// @retail 0xc40f0
void liquid_set_opacity_on_object(long tag_index, long object_index, real opacity)
{
	s_record_pool *array = g_liquids;

	if (array && array->valid && tag_index != NONE && object_index != NONE)
	{
		s_liquid_definition *definition = (s_liquid_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		long datum = data_datum_index(array, record_pool_get_next_used_index(array, 0));

		while (datum != NONE)
		{
			s_liquid_instance *liquid = (s_liquid_instance *)array->data + (datum & k_record_pool_index_mask);

			// Both lookups refer to the same tag after the index comparison. The repeated kind check matches the
			// original's code.
			if (liquid->object_index == object_index && liquid->tag_index == tag_index &&
				((s_liquid_definition *)g_tag_instances[liquid->tag_index & k_tag_index_mask].bytes)->kind ==
					_liquid_kind_effect_driven &&
				definition->kind == _liquid_kind_effect_driven)
			{
				real clamped;

				if (0.0f > opacity)
					clamped = 0.0f;
				else if (opacity > 1.0f)
					clamped = 1.0f;
				else
					clamped = opacity;
				liquid->opacity = clamped;
			}
			datum = data_datum_index(array, record_pool_get_next_used_index(array,
				datum == NONE ? 0 : (datum & k_record_pool_index_mask) + 1));
		}
	}
}

// Returns the full index of the liquid in a pool slot, with its salt above the slot number. NONE gives NONE.
static __forceinline long liquid_datum_get(s_record_pool *pool, long index)
{
	long result = NONE;
	// The slot header holds s_liquid_instance::salt. The pool stride and header view
	// preserve the original address calculation and the two-byte load.
	if (index != NONE)
		result = (((s_record_pool_slot *)(pool->data + index * pool->size))->salt << k_record_pool_salt_shift) | index;
	return result;
}

/* Makes no instruction. It keeps the compiler from moving loads and stores across it. */
extern "C" void _ReadWriteBarrier(void);
#pragma intrinsic(_ReadWriteBarrier)

// Creates a liquid on the object or moves the endpoints of existing liquids for a retarget tag.
// Creation requires a marker name and returns the new liquid's index or NONE on failure.
// A retarget tag creates nothing and always returns NONE. On a projectile, it moves the endpoints
// of the targeted liquids in the owner's object tree to the projectile's current position and restarts their fade.
// @retail 0xc3ad0
long __stdcall liquid_create_or_retarget(long tag_index, long object_index)
{
	long result = NONE;
	s_record_pool *pool = g_liquids;
	if (pool && pool->valid && tag_index != NONE && object_index != NONE)
	{
		real time;
		if (g_game_time_globals && g_game_time_globals->active)
			time = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
		else
			time = 0.0f;
		s_liquid_definition *definition = (s_liquid_definition *)g_tag_instances[tag_index & k_tag_index_mask].bytes;
		if (definition->kind == _liquid_kind_retarget)
		{
			s_object_header_datum *header =
				&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
			if (header->type == _object_kind_projectile)
			{
				long owner = header->object->owner_object_index;
				// Reusing tag_index for the root object of the projectile owner's attachment tree matches the original's code.
				tag_index = object_get_root(owner);
				if (object_try_get(owner, k_object_all_bits_mask))
				{
					long index = liquid_datum_get(pool, record_pool_get_next_used_index(pool, 0));
					while (index != NONE)
					{
						s_liquid_instance *liquid =
							&((s_liquid_instance *)pool->data)[index & k_record_pool_index_mask];
						s_liquid_definition *liquid_definition =
							(s_liquid_definition *)g_tag_instances[liquid->tag_index & k_tag_index_mask].bytes;
						if (liquid_definition->kind == _liquid_kind_targeted &&
							object_tree_find_object(tag_index, liquid->object_index) != NONE)
						{
							object_get_world_position(object_index, &liquid->endpoint);
							liquid->fade_start_time = time;
						}
						index = record_pool_next_used(pool, index);
					}
				}
			}
		}
		else if (definition->marker_name)
		{
			result = record_pool_allocate(pool);
			if (result != NONE)
			{
				s_liquid_instance *liquid = &((s_liquid_instance *)pool->data)[result & k_record_pool_index_mask];
				liquid->flags = (liquid->flags & ~k_liquid_unused_flag) | k_liquid_active_flag;
				liquid->fade_start_time = definition->kind == _liquid_kind_effect_driven ? k_liquid_no_fade_time : 0.0f;
				liquid->unused03 = 0;
				/* A new effect-driven liquid is invisible until its effect sets the opacity. A targeted liquid starts
				   its fade at game time zero. Once the game has run for a third of a second, it is invisible until a
				   projectile restarts the fade. The repeated stores and the barrier match the original's code. */
				real opacity;
				if (definition->kind == _liquid_kind_effect_driven)
				{
					opacity = 0.0f;
					liquid->object_index = object_index;
				}
				else
				{
					opacity = 1.0f;
					_ReadWriteBarrier();
					liquid->object_index = object_index;
				}
				liquid->opacity = opacity;
				liquid->tag_index = tag_index;
				for (long i = 0; i < LIQUID_ARC_COUNT(definition); i++)
					liquid_noise_randomize((s_liquid_arc_noise *)liquid->arc_noise[i]);
			}
		}
	}
	// The volatile read at the common return matches the original's code.
	return *(volatile long *)&result;
}
#pragma function(_ReadWriteBarrier)

#include "object_markers.h"

// Queues the liquid for drawing, on pass zero only. In first person, the weapon or arms model supplies the marker.
// An effect-driven liquid keeps its assigned opacity and uses time -1 to skip the age test. Other liquids fade
// to zero over a third of a second.
// @retail 0xc3cf0
void __stdcall liquid_submit_for_draw(short pass, long liquid_index)
{
	s_record_pool *pool = g_liquids;
	if (pool && pool->valid && pass == _liquid_draw_pass_view && liquid_index != NONE)
	{
		real time;
		if (g_game_time_globals && g_game_time_globals->active)
			time = g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
		else
			time = 0.0f;
		s_liquid_instance *liquid = &((s_liquid_instance *)pool->data)[liquid_index & k_record_pool_index_mask];
		if ((liquid->flags & k_liquid_active_flag) && liquid->object_index != NONE &&
			(liquid->fade_start_time == k_liquid_no_fade_time ||
				liquid->fade_start_time >= time - k_liquid_fade_duration))
		{
			s_liquid_definition *definition =
				(s_liquid_definition *)g_tag_instances[liquid->tag_index & k_tag_index_mask].bytes;
			byte weapon_view = 0;
			s_object_marker marker;
			long marker_count;
			// The arc starts on the model visible to this player.
			if (object_is_in_first_person_view(liquid->object_index))
			{
				long marker_name = definition->marker_name;
				long object_index = liquid->object_index;
				// s_first_person_marker adds no fields to s_object_marker.
				marker_count = first_person_weapon_get_markers(object_index, marker_name,
					(s_first_person_marker *)&marker, 1);
				weapon_view = 1;
			}
			else
			{
				long marker_name = definition->marker_name;
				long object_index = liquid->object_index;
				marker_count = object_find_markers(object_index, marker_name, &marker, 1, false);
			}
			if (marker_count > 0)
			{
				// Retargeting restarts the fade at full opacity.
				real opacity;
				if (definition->kind != _liquid_kind_effect_driven)
				{
					real faded = (time - liquid->fade_start_time - k_liquid_fade_duration) * -k_liquid_fade_rate;
					if (faded < 0.0f)
						return;
					if (faded > 1.0f)
						opacity = 1.0f;
					else
						opacity = faded;
				}
				else
					opacity = liquid->opacity;
				if (opacity > 0.0f)
					liquid_queue_draw(weapon_view, liquid->object_index, liquid->tag_index, liquid_index,
						&marker.matrix.position, &liquid->endpoint, &marker.matrix.forward, &marker.matrix.up, opacity);
			}
		}
	}
}

// Queues the active liquids for drawing. A liquid normally stays hidden if its object or any parent is hidden or
// marked for deletion. An item held in hand still shows it.
// @retail 0xc3e90
void liquids_submit_visible()
{
	s_record_pool *pool = g_liquids;
	if (pool && pool->valid)
	{
		long index = liquid_datum_get(pool, record_pool_get_next_used_index(pool, 0));
		while (index != NONE)
		{
			s_liquid_instance *liquid = &((s_liquid_instance *)pool->data)[index & k_record_pool_index_mask];
			if ((liquid->flags & k_liquid_active_flag) && liquid->object_index != NONE)
			{
				long object_index = liquid->object_index;
				if (object_or_parent_hidden(object_index))
				{
					s_object_header_datum *header =
						&((s_object_header_datum *)g_object_headers->data)[object_index & k_object_pool_index_mask];
					if (!((1 << header->type) & k_object_item_mask) || !item_is_held_in_hand(object_index))
						goto next;
				}
				liquid_submit_for_draw(_liquid_draw_pass_view, index);
			}
		next:
			index = liquid_datum_get(pool, record_pool_get_next_used_index(pool,
				index == NONE ? 0 : (index & k_record_pool_index_mask) + 1));
		}
	}
}

// Advances the noise of each active arc by the step in seconds. If game time moves backwards, a liquid's
// fade cannot start later than the new game time.
// @retail 0xc3f90
void __stdcall liquids_update(real step)
{
	// Taking the address keeps step on the stack to match the original's code.
	real const *step_reference = &step;
	if (g_liquids && g_liquids->valid)
	{
		real time;
		if (g_game_time_globals && g_game_time_globals->active)
			time = (real)g_game_time_globals->game_time * g_game_time_globals->seconds_per_tick;
		else
			time = 0.0f;
		long index = liquid_datum_get(g_liquids, record_pool_get_next_used_index(g_liquids, 0));
		while (index != NONE)
		{
			s_liquid_instance *liquid = &((s_liquid_instance *)g_liquids->data)[index & k_record_pool_index_mask];
			s_liquid_definition *definition =
				(s_liquid_definition *)g_tag_instances[liquid->tag_index & k_tag_index_mask].bytes;
			if (liquid->fade_start_time > time)
				liquid->fade_start_time = time;
			if ((liquid->flags & k_liquid_active_flag) && liquid->object_index != NONE)
			{
				for (long i = 0; i < LIQUID_ARC_COUNT(definition); i++)
					liquid_noise_advance((s_liquid_arc_noise *)liquid->arc_noise[i],
						&definition->arc_list[i], *step_reference);
			}
			index = liquid_datum_get(g_liquids, record_pool_get_next_used_index(g_liquids,
				index == NONE ? 0 : (index & k_record_pool_index_mask) + 1));
		}
	}
}
