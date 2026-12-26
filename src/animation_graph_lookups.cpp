// @flags /O2 /Ob1 /arch:SSE /Gr
/* The lookups of the animation graph tag: animations by name or by mode, weapon class and weapon type, their
   variants, frame events, data and streamed resources, and the node matrices of the graph's skeleton. */
#include "string_handles.h"
#include "render_model_tag.h"
#include "orientations_storage.h"

#include "base_definitions.h"
#include "globals.h"
#include "animation_graph_lookups.h"
#include "animation_cache.h"
#include "real_math_types.h"
#include "quaternion_and_segment_math.h"
#include "matrix4x3.h"
#include "matrix_products.h"

// Returns the graph at the given inheritance index, or null if the entry is unavailable. The index must not
// be NONE, which is not caught.
// @retail 0x1dafc0
s_graph_tag *animation_graph_lookup_parent(s_graph_tag *graph, long graph_index)
{
	return graph_inherited_get(graph, graph_index);
}

/* Requests the resource that holds an animation as urgent, if it is streamed.
   The animation index must not be NONE. */
inline void graph_animation_request(s_graph_tag *graph, long animation_index)
{
	s_animation *animation = graph_animation_get(graph, animation_index);

	if (animation->internal_flags & k_animation_is_in_resource_flag)
	{
		s_cache_resource *resource = &graph->resources[animation->resource_index];

		if (resource->streamed)
		{
			animation_cache_request_resource(resource, true);
		}
	}
}

// Requests the streamed resource of one animation of this graph as urgent.
// @retail 0x1dd840
void animation_graph_request_clip_resource(s_graph_tag *graph, long animation_index)
{
	graph_animation_request(graph, animation_index);
}

// Requests the resources of an animation and of its variants while the animation cache is active. The first
// variant is left out unless it is the given animation.
// @retail 0x1dd9d0
void animation_graph_request_variants(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	if (g_animation_cache_initialized && g_animation_cache_active && animation_id.index != NONE)
	{
		s_graph_tag *clip_graph = graph;
		s_animation *animation;

		if (animation_id.graph_index != NONE)
		{
			clip_graph = animation_graph_lookup_parent(graph, animation_id.graph_index);
		}
		animation = graph_animation_get(clip_graph, animation_id.index);
		if (animation->parent_animation != NONE)
		{
			animation = graph_animation_get(clip_graph, animation->parent_animation);
		}
		animation_graph_request_clip_resource(clip_graph, animation_id.index);
		while (animation->next_animation != NONE)
		{
			graph_animation_request(clip_graph, animation->next_animation);
			animation = graph_animation_get(clip_graph, animation->next_animation);
		}
	}
}

// Looks up a local or inherited animation by ID and requests its resources if found.
// @retail 0x1daea0
s_animation *animation_graph_resolve_and_request(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	s_animation *animation = NULL;

	if (animation_id.index != NONE)
	{
		if (animation_id.graph_index == NONE)
		{
			animation = graph_animation_get(graph, animation_id.index);
		}
		else
		{
			animation = graph_animation_get(graph_inherited_get(graph, animation_id.graph_index), animation_id.index);
		}
		if (animation)
		{
			animation_graph_request_variants(graph, animation_id);
		}
	}
	return animation;
}

// Returns the inheritance entry an animation comes from if that has both a node map and node flags. The
// result is null for an animation of the graph itself and for an entry without a map.
// @retail 0x1daff0
s_graph_inheritance *animation_graph_resolve_node_mapping(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	s_graph_inheritance *result = NULL;

	if (animation_id.index != NONE && animation_id.graph_index >= 0 && animation_id.graph_index < graph->inheritance_count)
	{
		s_graph_inheritance *inheritance;

		animation_graph_request_variants(graph, animation_id);
		inheritance = &graph->inheritance[animation_id.graph_index];
		if (inheritance->graph_tag_index != NONE && inheritance->node_map_flag_count > 0 && inheritance->node_map_count > 0 &&
			inheritance->node_map_flags && inheritance->node_map)
		{
			result = inheritance;
		}
		else if (inheritance->graph_tag_index != NONE)
		{
			animation_graph_resolve_and_request(graph, animation_id);
		}
	}
	return result;
}

// Returns the frame of the first event of the given type, or NONE.
// @retail 0x1dadb0
short animation_find_event_frame(s_animation const *animation, long type)
{
	long i;

	for (i = 0; i < animation->event_count; i++)
	{
		s_animation_event const *event = &animation->events[i];

		if (event->type == type)
		{
			return event->frame;
		}
	}
	return NONE;
}

// Returns the frame of the first event in the list that has the given type and lies after the given frame, or
// NONE. A frame of NONE finds the first event of the type.
// @retail 0x1dade0
short animation_find_next_event_frame(s_animation const *animation, long type, long frame)
{
	long i;

	for (i = 0; i < animation->event_count; i++)
	{
		s_animation_event const *event = &animation->events[i];

		if (event->type == type && event->frame > frame)
		{
			return event->frame;
		}
	}
	return NONE;
}

// Returns the frame of the first primary event, at which a melee attack does its damage, or NONE.
// @retail 0x1dae20
short animation_primary_event_frame(s_animation const *animation)
{
	return animation_event_frame_get(animation, _animation_event_primary);
}

// Returns the frame of the first secondary event, at which a melee attack ends, or NONE.
// @retail 0x1dae50
short animation_secondary_event_frame(s_animation const *animation)
{
	return animation_event_frame_get(animation, _animation_event_secondary);
}

// Returns the first sound event's index into the graph's sounds, or NONE without sound events.
// @retail 0x1dae80
long animation_first_sound_index(s_animation const *animation)
{
	long result = NONE;

	if (animation->sound_event_count > 0)
	{
		result = animation->sound_events[0].sound;
	}
	return result;
}

// Returns the yaw and pitch settings of the animation's blend screen, or null if it has none. The result
// points past the name of the s_blend_screen and is read as an s_aiming_screen.
// @retail 0x1daf30
real *animation_graph_get_aiming_screen(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	real *result = NULL;

	if (animation_id.index != NONE)
	{
		s_animation *animation;

		animation_graph_request_variants(graph, animation_id);
		if (animation_id.graph_index != NONE)
		{
			graph = graph_inherited_get(graph, animation_id.graph_index);
		}
		animation = graph_animation_get(graph, animation_id.index);
		if (animation->blend_screen != NONE)
		{
			result = &graph->blend_screens[animation->blend_screen].right_yaw_per_frame;
		}
	}
	return result;
}

// Looks up a weapon type under exactly this mode and weapon class, without the "any" names as fallbacks.
// @retail 0x1db120
void *animation_graph_find_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type)
{
	return graph_weapon_type_get(graph, mode, weapon_class, weapon_type);
}

// Returns the index of the first skeleton node that has all the given flags, or NONE. The first person code
// looks for flags 8 and 0x10, the two nodes a held weapon can hang from.
// @retail 0x1dd490
long animation_graph_find_flagged_node(s_graph_tag *graph, long flags)
{
	long i;

	for (i = 0; i < graph->node_count; i++)
	{
		if ((graph->nodes[i].flags & flags) == flags)
		{
			return i;
		}
	}
	return NONE;
}

// Finds the graph node of the same name for each node of a render model. A node without one gets NONE in the
// map, and the result is then false.
// @retail 0x1dd4c0
bool animation_graph_map_model_nodes(long render_model_tag_index, s_graph_tag *graph, long *node_count, long *node_map)
{
	s_render_model_tag_view *render_model = (s_render_model_tag_view *)g_tag_instances[render_model_tag_index & 0xffff].bytes;
	bool result = true;
	long i;

	*node_count = render_model->node_count;
	for (i = 0; i < render_model->node_count; i++)
	{
		s_render_model_node *node = &render_model->nodes[i];
		long node_index = NONE;
		long j;

		for (j = 0; j < graph->node_count; j++)
		{
			if (node->name == graph->nodes[j].name)
			{
				node_index = j;
				break;
			}
		}
		node_map[i] = node_index;
		if (node_index == NONE)
		{
			result = false;
		}
	}
	return result;
}

// Returns the first of the variants an animation is linked to, or the animation itself if it has none.
// @retail 0x1dd5d0
c_animation_in_graph *animation_graph_get_variant_root(s_graph_tag *graph, c_animation_in_graph animation_id, c_animation_in_graph *output)
{
	c_animation_in_graph result = animation_id;

	if (animation_id.index != NONE)
	{
		s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);

		if (animation->parent_animation != NONE || animation->next_animation != NONE)
		{
			short parent_index = animation_graph_resolve_and_request(graph, animation_id)->parent_animation;

			if (parent_index != NONE)
			{
				result.index = parent_index;
			}
		}
	}
	*output = result;
	return output;
}

// Selects the first variant if its weight is at least 1. Otherwise the first weight at or above
// a random value from 0 to 1 wins, with the last variant as fallback. The first_seed flag
// selects the deterministic seed. The cache request follows animation_graph_request_variants.
// @retail 0x1dd630
c_animation_in_graph *animation_graph_choose_variant(s_graph_tag *graph, c_animation_in_graph *result, c_animation_in_graph animation_id, bool first_seed)
{
	if (animation_id.index != NONE)
	{
		s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);

		if (animation->parent_animation != NONE || animation->next_animation != NONE)
		{
			s_graph_tag *clip_graph = graph;

			if (animation_id.graph_index != NONE)
			{
				clip_graph = animation_graph_lookup_parent(graph, animation_id.graph_index);
			}
			long temporary;
			animation_id = *animation_graph_get_variant_root(graph, animation_id, (c_animation_in_graph *)&temporary);
			animation = graph_animation_get(clip_graph, animation_id.index);
			if (1.0f > animation->weight)
			{
				real random = first_seed ? random_next_real(&g_random_seeds->deterministic_seed, NULL, 0) : random_next_real(&g_random_seeds->seed, NULL, 0);

				while (animation->next_animation != NONE)
				{
					real weight = animation->weight;
					short next_index;

					if (weight >= random)
					{
						break;
					}
					next_index = animation->next_animation;

					animation_id.index = next_index;
					animation = graph_animation_get(clip_graph, next_index);
				}
			}
		}
		if (animation_id.index != NONE)
		{
			animation_graph_request_variants(graph, animation_id);
		}
	}
	*result = animation_id;
	return result;
}

// Sets an s_graph_pair_iterator, passed as longs, before its first pair. The caller fills in the mode and the
// weapon class afterwards.
// @retail 0x1dd7a0
void animation_marker_pair_iterator_reset(long *reference)
{
	reference[0] = NONE;
	reference[1] = NONE;
	((short *)reference)[4] = NONE;
	((short *)reference)[5] = 0;
	reference[3] = NONE;
	reference[4] = NONE;
}

// Returns the data of an animation, from its resource in the animation cache or from the tag itself. A
// resource that is not in memory yet is loaded at once, and the call waits for it.
// @retail 0x1dd7c0
byte *animation_graph_get_clip_bytes(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	s_animation *animation;

	if (animation_id.graph_index != NONE)
	{
		graph = graph_inherited_get(graph, animation_id.graph_index);
	}
	animation = graph_animation_get(graph, animation_id.index);
	if (animation->internal_flags & k_animation_is_in_resource_flag)
	{
		s_cache_resource *resource = &graph->resources[animation->resource_index];

		return (byte *)animation_cache_get_resource(resource, animation->name) + animation->resource_offset;
	}
	return animation->data;
}

// Returns both the graph that owns an animation ID and its animation entry.
// @retail 0x1dd880
void animation_graph_resolve_clip(s_graph_tag *graph, c_animation_in_graph animation_id, s_graph_tag **clip_graph, s_animation **animation)
{
	*clip_graph = NULL;
	*animation = NULL;
	if (animation_id.graph_index == NONE)
	{
		*clip_graph = graph;
	}
	else
	{
		*clip_graph = graph_inherited_get(graph, animation_id.graph_index);
	}
	*animation = graph_animation_get(*clip_graph, animation_id.index);
}

// Requests all streamed resources of one graph as not urgent, without those of the graphs it inherits from.
// @retail 0x1ddab0
void animation_graph_request_local_resources(s_graph_tag *graph)
{
	long i;

	for (i = 0; i < graph->resource_count; i++)
	{
		s_cache_resource *resource = &graph->resources[i];

		if (resource->streamed)
		{
			animation_cache_request_resource(resource, false);
		}
	}
}

// Requests the streamed resources of the graph and every graph in its inheritance list.
// @retail 0x1ddaf0
void animation_graph_request_all_resources(s_graph_tag *graph)
{
	long i;

	animation_graph_request_local_resources(graph);
	for (i = 0; i < graph->inheritance_count; i++)
	{
		animation_graph_request_local_resources(graph_inherited_get(graph, i));
	}
}

PRIVATE __forceinline void animation_data_fields_set(s_animation_data *output, byte *bytes,
	s_animation_data_sizes *sizes, long node_count, long frame_info_type, long frame_count)
{
	output->data = bytes;
	output->sizes = sizes;
	output->node_count = (byte)node_count;
	output->frame_info_type = (char)frame_info_type;
	output->frame_count = (short)frame_count;
}

// Fills in what the codecs need to know of an animation: its data, the sizes of the parts, the node and frame
// counts and the movement format. Without an animation the output stays as it is.
// @retail 0x1ddb40
void animation_graph_get_codec_input(s_animation_data *data, s_graph_tag *graph, c_animation_in_graph animation_id)
{
	if (animation_id.index != NONE)
	{
		s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);

		byte *bytes = animation_graph_get_clip_bytes(graph, animation_id);

		animation_data_fields_set(data, bytes, &animation->sizes, animation->node_count,
			animation->frame_info_type, animation->frame_count);
	}
}

/* The body of animation_graph_request_weapon_type. urgent requests the weapon type's urgent resources, other
   the rest of them at the lower priority. It is a separate function to match the original's code, which
   repeats it inside the lookups (graph_resources_request below). */
PRIVATE __forceinline void graph_type_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool other)
{
	if (urgent || other)
	{
		s_graph_weapon_type *animations = (s_graph_weapon_type *)graph_weapon_type_get(graph, mode, weapon_class, weapon_type);

		if (animations)
		{
			long i;

			if (urgent)
			{
				for (i = 0; i < animations->urgent_resource_count; i++)
				{
					s_cache_resource *resource = &graph->resources[animations->urgent_resources[i]];

					if (resource->streamed)
					{
						animation_cache_request_resource(resource, true);
					}
				}
			}
			if (other)
			{
				for (i = 0; i < animations->resource_count; i++)
				{
					s_cache_resource *resource = &graph->resources[animations->resources[i]];

					if (resource->streamed)
					{
						animation_cache_request_resource(resource, false);
					}
				}
			}
		}
	}
}

// Requests the urgent or the other resources of exactly one mode, weapon class and weapon type.
// @retail 0x1ddb90
void animation_graph_request_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	graph_type_resources_request(graph, mode, weapon_class, weapon_type, urgent, other);
}

// Requests the exact weapon type plus four fallbacks in this graph. The name "any" (_string_id_any)
// replaces the type, the class, both, or all three names. Lookups can try more combinations.
// @retail 0x1ddc70
void animation_graph_request_weapon_fallbacks(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	if (urgent || other)
	{
		animation_graph_request_weapon_type(graph, mode, weapon_class, weapon_type, urgent, other);
		animation_graph_request_weapon_type(graph, mode, weapon_class, _string_id_any, urgent, other);
		animation_graph_request_weapon_type(graph, mode, _string_id_any, weapon_type, urgent, other);
		animation_graph_request_weapon_type(graph, mode, _string_id_any, _string_id_any, urgent, other);
		animation_graph_request_weapon_type(graph, _string_id_any, _string_id_any, _string_id_any, urgent, other);
	}
}

// Requests the resources of a weapon type and its fallbacks in this graph and all graphs it inherits from.
// @retail 0x1ddd00
void animation_graph_request_weapon_resources(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	if (urgent || other)
	{
		long i;

		animation_graph_request_weapon_fallbacks(graph, mode, weapon_class, weapon_type, urgent, other);
		for (i = 0; i < graph->inheritance_count; i++)
		{
			animation_graph_request_weapon_fallbacks(graph_inherited_get(graph, i), mode, weapon_class, weapon_type, urgent, other);
		}
	}
}

/* The next two do the same as animation_graph_request_weapon_fallbacks and
   animation_graph_request_weapon_resources. They are repeated to match the original's code. */
PRIVATE __forceinline void graph_kinds_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool other)
{
	if (urgent || other)
	{
		graph_type_resources_request(graph, mode, weapon_class, weapon_type, urgent, other);
		graph_type_resources_request(graph, mode, weapon_class, _string_id_any, urgent, other);
		graph_type_resources_request(graph, mode, _string_id_any, weapon_type, urgent, other);
		graph_type_resources_request(graph, mode, _string_id_any, _string_id_any, urgent, other);
		graph_type_resources_request(graph, _string_id_any, _string_id_any, _string_id_any, urgent, other);
	}
}

PRIVATE __forceinline void graph_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool other)
{
	if (urgent || other)
	{
		long i;

		graph_kinds_resources_request(graph, mode, weapon_class, weapon_type, urgent, other);
		for (i = 0; i < graph->inheritance_count; i++)
		{
			graph_kinds_resources_request(graph_inherited_get(graph, i), mode, weapon_class, weapon_type, urgent, other);
		}
	}
}

// Sums consecutive movement values through the primary event and through the end. Either output may
// be null. The original advances only one value per frame even for records of 2, 3 or 4 values,
// so the sums can mix translation axes and turns. The event sum stays zero without a primary event.
// @retail 0x1dacb0
void animation_measure_travel_distances(s_graph_tag *graph, c_animation_in_graph animation_id, real *event_distance, real *distance)
{
	real total = 0.0f;
	real total_at_event = 0.0f;
	s_animation *animation = animation_graph_resolve_and_request(graph, animation_id);
	s_animation_data data;
	s_animation_data_sizes *sizes;

	animation_graph_get_codec_input(&data, graph, animation_id);
	sizes = data.sizes;
	if (sizes->movement_data_size != 0)
	{
		real *movement = (real *)(data.data + sizes->static_node_flags_size + sizes->animated_node_flags_size +
			sizes->static_data_size + sizes->animated_data_size);
		short event_frame = animation_event_frame_get(animation, _animation_event_primary);
		short frame;

		for (frame = 0; frame < animation->frame_count; frame++)
		{
			switch (animation->frame_info_type)
			{
			case _animation_movement_xy:
				total += *movement++;
				break;
			case _animation_movement_xy_turn:
				total += *movement++;
				break;
			case _animation_movement_xyz_turn:
				total += *movement++;
				break;
			}
			if (frame == event_frame)
			{
				total_at_event = total;
			}
		}
	}
	if (distance)
	{
		*distance = total;
	}
	if (event_distance)
	{
		*event_distance = total_at_event;
	}
}

// Finds the transition from the animation called name to a mode and a set, or returns no animation. event_kind is
// the kind of frame event the transition starts at, 0 for none; the other bytes must equal those stored.
// @retail 0x1db070
c_animation_in_graph s_graph_weapon_type::find_transition(long name, char byte0a, char byte0b, long destination_mode, long destination_set, char byte0e, char byte0f, char event_kind)
{
	c_animation_in_graph animation_id;
	long i;

	for (i = 0; i < transition_group_count; i++)
	{
		s_graph_transition_group *reference = &transition_groups[i];

		if (reference->name == name && reference->unknown0a == byte0a && reference->unknown0b == byte0b)
		{
			long j;

			for (j = 0; j < reference->transition_count; j++)
			{
				s_graph_transition *transition = &reference->transitions[j];

				if (transition->destination_mode == destination_mode && transition->destination_set == destination_set && transition->unknown0e == byte0e &&
					transition->unknown0f == byte0f && transition->event_kind == event_kind)
				{
					return transition->animation_id;
				}
			}
		}
	}
	return animation_id;
}

// Advances to the graph's next suspension animation, copies its marker and travel settings and requests it.
// Returns false after the last one.
// @retail 0x1dceb0
bool animation_graph_next_suspension(s_graph_suspension_iterator *iterator, s_graph_tag *graph)
{
	short index = iterator->next_index + 1;

	if (index < graph->suspension_animation_count)
	{
		s_graph_suspension_animation *element;

		iterator->next_index = index;
		element = &graph->suspension_animations[index];
		iterator->animation_id = element->animation_id;
		iterator->compression_depth = element->compression_depth;
		iterator->extension_depth = element->extension_depth;
		iterator->marker_name = element->marker_name;
		iterator->ray_offset = element->ray_offset;
		iterator->index = index;
		iterator->damage_region_name = element->damage_region_name;
		iterator->damaged_compression_depth = element->damaged_compression_depth;
		iterator->damaged_extension_depth = element->damaged_extension_depth;
		iterator->damaged_ray_offset = element->damaged_ray_offset;
		if (iterator->animation_id.index != NONE)
		{
			animation_graph_request_variants(graph, iterator->animation_id);
		}
		return true;
	}
	return false;
}

/* Searches this graph first, then inherited graphs in order, stopping at the first match or null
   graph. The null check on this matches the original's code. */
// @retail 0x1dd0b0
c_animation_in_graph s_graph_tag::animation_by_name(long name)
{
	c_animation_in_graph animation_id;
	s_graph_tag *current = this;
	long graph_index = NONE;

	if (this)
	{
		do
		{
			long index;

			if (animation_id.index != NONE)
			{
				break;
			}
			for (index = 0; index < current->animation_count; index++)
			{
				s_animation *animation = NULL;

				if (index != NONE)
				{
					animation = &current->animations[index];
				}
				if (animation->name == name)
				{
					animation_id.graph_index = (short)graph_index;
					animation_id.index = (short)index;
					break;
				}
			}
			if (animation_id.index == NONE)
			{
				graph_index++;
				if (graph_index >= inheritance_count)
				{
					break;
				}
				current = graph_inherited_get(this, graph_index);
			}
		}
		while (current);
		if (animation_id.index != NONE)
		{
			animation_graph_request_variants(this, animation_id);
		}
	}
	return animation_id;
}

/* Builds the matrices of the skeleton's nodes from the orientations relative to their parents; the root
   node's is relative to the given matrix. A queue of nodes that starts with node 0 makes sure that a parent's
   matrix is ready before those of its children. */
// @retail 0x1dd1c0
void animation_graph_build_node_matrices(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations, transform4x3f const *root)
{
	long node_indices[k_animation_node_limit];
	transform4x3f matrix;
	long count;
	long i = 0;

	if (graph->node_count > 0)
	{
		count = 1;
		node_indices[0] = 0;
		do
		{
			long node_index = node_indices[i++];
			s_graph_node *node = &graph->nodes[node_index];
			transform4x3f const *parent;

			if (node_index == 0)
			{
				parent = root;
			}
			else
			{
				parent = &matrices[node->parent_index];
			}
			matrix4x3_from_orientation(&matrix, &orientations[node_index]);
			matrix4x3_concatenate(parent, &matrix, &matrices[node_index]);
			if (node->next_sibling_index != NONE)
			{
				node_indices[count++] = node->next_sibling_index;
			}
			if (node->first_child_index != NONE)
			{
				node_indices[count++] = node->first_child_index;
			}
		}
		while (i != count);
	}
}

real_quaternion_transform const g_real_math_identity_orientation = { { { 0.0f, 0.0f, 0.0f, 1.0f } }, { { 0.0f, 0.0f, 0.0f } }, 1.0f };
real_quaternion_transform *g_real_math_identity_transform = (real_quaternion_transform *)&g_real_math_identity_orientation;

/* Converts four signed words to reals and normalizes the rotation using an approximate
   reciprocal square root. */
PRIVATE __forceinline void first_frame_rotation_unpack(s_animation_first_frame const *a, real_quaternion_transform *transform)
{
	__asm
	{
		mov ecx, a
		mov eax, transform
		movq mm3, [ecx]
		punpcklwd mm1, mm3
		punpckhwd mm2, mm3
		psrad mm1, 0x10
		psrad mm2, 0x10
		cvtpi2ps xmm1, mm1
		cvtpi2ps xmm2, mm2
		emms
		movlhps xmm1, xmm2
		movaps xmm0, xmm1
		mulps xmm0, xmm1
		movaps xmm3, xmm0
		shufps xmm3, xmm3, 0x4e
		addps xmm0, xmm3
		movaps xmm4, xmm0
		shufps xmm4, xmm4, 0x11
		addps xmm0, xmm4
#if GAME_BUILD && defined(PORT_RSQRTPS_XMM0) /* the PC version's own routine for this instruction */
		PORT_RSQRTPS_XMM0
#else
		rsqrtps xmm0, xmm0
#endif
		mulps xmm1, xmm0
		movaps [eax], xmm1
	}
}

// Gives the root node's transform in the first frame of an animation, which the graph stores apart from the
// animation's data. An animation without one gives the identity and false.
// @retail 0x1dd8f0
bool animation_graph_get_initial_transform(s_graph_tag *graph, c_animation_in_graph animation_id, real_quaternion_transform *transform)
{
	bool result = false;
	s_graph_tag *clip_graph;
	s_animation *animation;

	animation_graph_resolve_clip(graph, animation_id, &clip_graph, &animation);
	if (animation->first_frame_index != NONE)
	{
		s_animation_first_frame *a = &clip_graph->first_frames[animation->first_frame_index];

		first_frame_rotation_unpack(a, transform);
		transform->position = a->position;
		transform->scale = a->scale;
		animation_graph_request_variants(graph, animation_id);
		result = true;
	}
	else
	{
		*transform = *g_real_math_identity_transform;
	}
	return result;
}

// Gives the next marker pair of the iterator's mode (step 0), then of the "any" mode (step 1). Going from a
// used-up list to the next one keeps the index, so the first pairs of the fallback list are left out. The
// index starts at 0 again only when an entry does not exist. This odd behaviour is the original's.
// @retail 0x1dcf20
bool animation_graph_next_mode_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator)
{
	bool is_found = false;
	long index = iterator->index + 1;

	for (;;)
	{
		s_graph_mode_entry *entry = NULL;

		while (iterator->step < 2 && !entry)
		{
			short search_step = iterator->step;
			switch (search_step)
			{
			case 0:
				entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, iterator->mode, sizeof(s_graph_mode_entry));
				break;
			case 1:
				entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, _string_id_any, sizeof(s_graph_mode_entry));
				break;
			}
			if (!entry)
			{
				iterator->step = search_step + 1;
				index = 0;
			}
		}
		if (!entry)
		{
			break;
		}
		if (index >= entry->pair_count)
		{
			iterator->step++;
			continue;
		}
		{
			s_graph_pair *pair = &entry->pairs[index];

			iterator->a = pair->a;
			iterator->b = pair->b;
			iterator->index = (short)index;
			is_found = true;
			break;
		}
	}
	return is_found;
}

// Gives the next marker pair of the iterator's mode and weapon class. The steps are both names (0), the "any"
// class (1), the "any" mode (2) and "any" for both (3). The index is kept from one list to the next as in
// animation_graph_next_mode_pair.
// @retail 0x1dcfa0
bool animation_graph_next_weapon_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator)
{
	long index = iterator->index + 1;

	for (;;)
	{
		s_graph_mode_entry *entry = NULL;

		while (iterator->step < 4 && !entry)
		{
			/* The lookup is repeated in each case to match the original's code. */
			short search_step = iterator->step;
			s_graph_mode_entry *mode_entry;
			switch (search_step)
			{
			case 0:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, iterator->mode, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, sizeof(s_graph_mode_entry));
				}
				entry = result;
				break;
			}
			case 1:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, iterator->mode, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, _string_id_any, sizeof(s_graph_mode_entry));
				}
				entry = result;
				break;
			}
			case 2:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, _string_id_any, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, sizeof(s_graph_mode_entry));
				}
				entry = result;
				break;
			}
			case 3:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, _string_id_any, sizeof(s_graph_mode_entry));
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, _string_id_any, sizeof(s_graph_mode_entry));
				}
				entry = result;
				break;
			}
			}
			if (!entry)
			{
				iterator->step = search_step + 1;
				index = 0;
			}
		}
		if (entry)
		{
			if (index < entry->pair_count)
			{
				s_graph_pair *pair = &entry->pairs[index];

				iterator->a = pair->a;
				iterator->b = pair->b;
				iterator->index = (short)index;
				return true;
			}
			iterator->step++;
		}
		else
		{
			break;
		}
	}
	return false;
}

static inline void animation_mirror_cross_product(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

// For a second first-person weapon, mirror the node's position, forward and up across the parent's
// XZ plane, rebuild the left axis and set the local scale to 1. The new parent must precede the
// mirrored node in the queue so its matrix is ready.
// @retail 0x1dd290
void animation_graph_build_mirrored_pose(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index)
{
	long node_indices[k_animation_node_limit];
	transform4x3f matrix;
	long count;
	long i = 0;

	if (graph->node_count > 0)
	{
		count = 1;
		node_indices[0] = 0;
		do
		{
			long node_index = node_indices[i++];
			s_graph_node *node = &graph->nodes[node_index];
			transform4x3f const *parent;

			if (node_index == 0)
			{
				parent = root;
			}
			else
			{
				parent = &matrices[node->parent_index];
			}
			matrix4x3_from_orientation(&matrix, &orientations[node_index]);
			if (mirrored_node_index == node_index)
			{
				parent = &matrices[mirror_parent_index];
				vector3f forward = matrix.forward;
				vector3f up = matrix.up;
				point3f position = matrix.position;

				position.y = 0.0f - position.y;
				forward.j = 0.0f - forward.j;
				matrix.scale = 1.0f;
				up.j = 0.0f - up.j;
				vector3f const *mirrored_forward = &forward;
				matrix.forward = forward;
				animation_mirror_cross_product(&up, mirrored_forward, &matrix.left);
				matrix.up = up;
				matrix.position = position;
			}
			matrix4x3_concatenate(parent, &matrix, &matrices[node_index]);
			if (node->next_sibling_index != NONE)
			{
				node_indices[count++] = node->next_sibling_index;
			}
			if (node->first_child_index != NONE)
			{
				node_indices[count++] = node->first_child_index;
			}
		}
		while (i != count);
	}
}

/* Returns the animation at two indices of a weapon type's set, or none if there is no such set. The indices
   are not checked. */
static inline c_animation_in_graph animation_weapon_set_find_clip(s_graph_weapon_type *weapon_type_entry, long set,
	long item_index, long animation_index)
{
	c_animation_in_graph animation_id;
	s_graph_set_entry *set_entry = (s_graph_set_entry *)sorted_array_find_by_key(
		(s_sorted_array *)&weapon_type_entry->set_count, set, sizeof(s_graph_set_entry));

	if (set_entry)
	{
		animation_id = set_entry->items[item_index].animation_ids[animation_index];
	}
	return animation_id;
}

// Finds an animation by its place in a set, trying the "any" names until an entry gives one.
// A weapon class of NONE leaves the optional outputs untouched. Otherwise they receive the last
// names tried for each lookup, even on failure.
// @retail 0x1dc790
c_animation_in_graph s_graph_tag::animation_find(long mode, long weapon_class, long weapon_type, long set, long item_index,
	long animation_index, long *found_mode, long *found_weapon_class, long *found_weapon_type)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		iterator.graph = this;
		iterator.step = 0;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;
		while (!found && weapon_type_entry)
		{
			result = animation_weapon_set_find_clip(weapon_type_entry, set, item_index, animation_index);
			if (result.index != NONE)
			{
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}
		if (found_mode)
		{
			*found_mode = iterator_mode;
		}
		if (found_weapon_class)
		{
			*found_weapon_class = iterator_weapon_class;
		}
		if (found_weapon_type)
		{
			*found_weapon_type = iterator_weapon_type;
		}
		if (result.index != NONE)
		{
			animation_graph_request_variants(this, result);
		}
	}
	return result;
}

// Finds the base animation called set, trying the "any" names until an entry has it. It also requests the
// urgent resources of the weapon type asked for and of the one found. The outputs behave as in
// animation_find.
// @retail 0x1db170
c_animation_in_graph s_graph_tag::animation_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		iterator.graph = this;
		iterator.step = 0;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;
		while (!found && weapon_type_entry)
		{
			c_animation_in_graph animation_id;
			s_graph_named_animation *named = (s_graph_named_animation *)sorted_array_find_by_key(
				(s_sorted_array *)&weapon_type_entry->named_animation_count, set, sizeof(s_graph_named_animation));

			if (named)
			{
				animation_id = named->animation_id;
			}
			result = animation_id;
			if (result.index != NONE)
			{
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}
		if (found_mode)
		{
			*found_mode = iterator_mode;
		}
		if (found_weapon_class)
		{
			*found_weapon_class = iterator_weapon_class;
		}
		if (found_weapon_type)
		{
			*found_weapon_type = iterator_weapon_type;
		}
		if (result.index != NONE)
		{
			animation_graph_request_variants(this, result);
			graph_resources_request(this, mode, weapon_class, weapon_type, true, false);
			graph_resources_request(this, iterator_mode, iterator_weapon_class, iterator_weapon_type, true, false);
		}
	}
	return result;
}

// Does the same as animation_get for the overlays, the animations played on top of a base animation.
// @retail 0x1dbc80
c_animation_in_graph s_graph_tag::overlay_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		iterator.graph = this;
		iterator.step = 0;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;
		while (!found && weapon_type_entry)
		{
			c_animation_in_graph animation_id;
			s_graph_named_animation *named = (s_graph_named_animation *)sorted_array_find_by_key(
				(s_sorted_array *)&weapon_type_entry->overlay_count, set, sizeof(s_graph_named_animation));

			if (named)
			{
				animation_id = named->animation_id;
			}
			result = animation_id;
			if (result.index != NONE)
			{
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}
		if (found_mode)
		{
			*found_mode = iterator_mode;
		}
		if (found_weapon_class)
		{
			*found_weapon_class = iterator_weapon_class;
		}
		if (found_weapon_type)
		{
			*found_weapon_type = iterator_weapon_type;
		}
		if (result.index != NONE)
		{
			animation_graph_request_variants(this, result);
			graph_resources_request(this, mode, weapon_class, weapon_type, true, false);
			graph_resources_request(this, iterator_mode, iterator_weapon_class, iterator_weapon_type, true, false);
		}
	}
	return result;
}

// Finds the transition from the animation called name to a mode and a set (find_transition), trying the "any"
// names until an entry has it, and requests the urgent resources of the mode it leads to.
// @retail 0x1dc8c0
c_animation_in_graph s_graph_tag::transition_find(long mode, long weapon_class, long weapon_type, long name, char byte0a, char byte0b,
	long destination_mode, long destination_set, char byte0e, char byte0f, char event_kind)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;
		/* Written this way to match the original's code. */
		long const *mode_reference = &mode;

		iterator.graph = this;
		iterator.step = 0;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		iterator.mode = *mode_reference;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
			&iterator_weapon_type);
		bool found = false;
		while (!found && weapon_type_entry)
		{
			result = weapon_type_entry->find_transition(name, byte0a, byte0b, destination_mode, destination_set, byte0e, byte0f, event_kind);
			if (result.index != NONE)
			{
				animation_graph_request_variants(this, result);
				graph_resources_request(this, destination_mode, iterator_weapon_class, iterator_weapon_type, true, false);
				found = true;
			}
			else
			{
				weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
					&iterator_weapon_type);
			}
		}
	}
	return result;
}
