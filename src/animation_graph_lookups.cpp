// @flags /O2 /Ob1 /arch:SSE /Gr
#include "orientations_storage.h"
/* ANIMATION_GRAPH_LOOKUPS.CPP: the animation graph tag's lookups (0x1dacb0..0x1ddea0) */

#include "base_definitions.h"
#include "globals.h"
#include "animation_graph_lookups.h"
#include "animation_cache.h"
#include "real_math_types.h"
#include "quaternion_and_segment_math.h"

// Returns the graph at the given inheritance index, or null if the entry is unavailable.
// @retail 0x1dafc0
s_graph_tag *animation_graph_lookup_parent(s_graph_tag *graph, long graph_index)
{
	return graph_inherited_get(graph, graph_index);
}

/* requests the resource of an animation (inlined copies; the out-of-line one
   is animation_graph_request_clip_resource) */
inline void graph_animation_request(s_graph_tag *graph, long animation_index)
{
	s_animation *animation = graph_animation_get(graph, animation_index);

	if (animation->internal_flags & 0x10)
	{
		s_cache_resource *resource = &graph->resources[animation->resource_index];

		if (resource->streamed)
		{
			animation_cache_request_resource(resource, true);
		}
	}
}

// Requests the streamed resource for one animation at high priority.
// @retail 0x1dd840
void animation_graph_request_clip_resource(s_graph_tag *graph, long animation_index)
{
	graph_animation_request(graph, animation_index);
}

// Requests the selected animation and linked variants when animation streaming is enabled.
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

// Returns the inherited animation entry only when both its node map and node flags are present.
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

// Returns the frame of the first event of the specified type, or -1 if absent.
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

// Finds the first event of the requested type strictly after the given frame, or returns -1.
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

// Returns the first primary event frame, used for melee damage timing, or -1 if absent.
// @retail 0x1dae20
short animation_primary_event_frame(s_animation const *animation)
{
	return animation_event_frame_get(animation, 0);
}

// Returns the first secondary event frame, used for melee end timing, or -1 if absent.
// @retail 0x1dae50
short animation_secondary_event_frame(s_animation const *animation)
{
	return animation_event_frame_get(animation, 1);
}

// Returns the graph sound index from the first sound event, or -1 if there are no sound events.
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

// Returns the yaw and pitch settings of the animation blend screen, or null if none is assigned.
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

// Looks up a weapon type under the exact mode and weapon class, without trying defaults.
// @retail 0x1db120
void *animation_graph_find_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type)
{
	return graph_weapon_type_get(graph, mode, weapon_class, weapon_type);
}

// Finds the first skeleton node that has all requested flags and returns its index or -1.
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

/* a node of a render model (0x60 bytes) */
struct s_render_model_node
{
	long name;
	byte unknown04[0x5c];
};

struct s_render_model_nodes
{
	byte unknown00[0x48];
	long node_count;
	s_render_model_node *nodes;
};

// Maps each render model node to a graph node by name and reports whether all nodes were found.
// @retail 0x1dd4c0
bool animation_graph_map_model_nodes(long render_model_tag_index, s_graph_tag *graph, long *node_count, long *node_map)
{
	s_render_model_nodes *render_model = (s_render_model_nodes *)g_tag_instances[render_model_tag_index & 0xffff].bytes;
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

// Returns the parent animation ID if present, or the supplied ID otherwise.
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

// Chooses a linked animation by its weight threshold and requests the selected variant.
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

// Clears the marker names, mode and weapon class and positions the iterator before the first pair.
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

// Returns the animation bytes from the cache at the resource offset or directly from the animation.
// @retail 0x1dd7c0
byte *animation_graph_get_clip_bytes(s_graph_tag *graph, c_animation_in_graph animation_id)
{
	s_animation *animation;

	if (animation_id.graph_index != NONE)
	{
		graph = graph_inherited_get(graph, animation_id.graph_index);
	}
	animation = graph_animation_get(graph, animation_id.index);
	if (animation->internal_flags & 0x10)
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

// Requests all streamed resources belonging directly to one animation graph at normal priority.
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

// Fills the codec input with animation bytes, block sizes, node and frame counts and movement format.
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

/* the body of animation_graph_request_weapon_type, which retail inlines into the graph's lookups through
   animation_graph_request_weapon_resources and animation_graph_request_weapon_fallbacks
   (graph_resources_request below) */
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

// Requests urgent or regular resources for one exact combination of mode, weapon class and weapon type.
// @retail 0x1ddb90
void animation_graph_request_weapon_type(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	graph_type_resources_request(graph, mode, weapon_class, weapon_type, urgent, other);
}

// Requests the weapon resources for one graph, including defaults for the type, class and mode.
// @retail 0x1ddc70
void animation_graph_request_weapon_fallbacks(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	if (urgent || other)
	{
		animation_graph_request_weapon_type(graph, mode, weapon_class, weapon_type, urgent, other);
		animation_graph_request_weapon_type(graph, mode, weapon_class, 0x30000d9, urgent, other);
		animation_graph_request_weapon_type(graph, mode, 0x30000d9, weapon_type, urgent, other);
		animation_graph_request_weapon_type(graph, mode, 0x30000d9, 0x30000d9, urgent, other);
		animation_graph_request_weapon_type(graph, 0x30000d9, 0x30000d9, 0x30000d9, urgent, other);
	}
}

// Requests weapon resources and their fallbacks in the current graph and all inherited graphs.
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

/* animation_graph_request_weapon_fallbacks and animation_graph_request_weapon_resources as retail inlines them
   into the graph's lookups */
PRIVATE __forceinline void graph_kinds_resources_request(s_graph_tag *graph, long mode, long weapon_class, long weapon_type,
	bool urgent, bool other)
{
	if (urgent || other)
	{
		graph_type_resources_request(graph, mode, weapon_class, weapon_type, urgent, other);
		graph_type_resources_request(graph, mode, weapon_class, 0x30000d9, urgent, other);
		graph_type_resources_request(graph, mode, 0x30000d9, weapon_type, urgent, other);
		graph_type_resources_request(graph, mode, 0x30000d9, 0x30000d9, urgent, other);
		graph_type_resources_request(graph, 0x30000d9, 0x30000d9, 0x30000d9, urgent, other);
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

// Sums movement through the primary event frame and through the end of the animation.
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
		short event_frame = animation_event_frame_get(animation, 0);
		short frame;

		for (frame = 0; frame < animation->frame_count; frame++)
		{
			switch (animation->frame_info_type)
			{
			case 1:
				total += *movement++;
				break;
			case 2:
				total += *movement++;
				break;
			case 3:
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

// @retail 0x1db070
c_animation_in_graph s_graph_weapon_type::variant_find(long name, char a, char b, long c, long d, char e, char f, char g)
{
	c_animation_in_graph animation_id;
	long i;

	for (i = 0; i < variant_group_count; i++)
	{
		s_graph_variant_group *reference = &variant_groups[i];

		if (reference->name == name && reference->unknown0a == a && reference->unknown0b == b)
		{
			long j;

			for (j = 0; j < reference->variant_count; j++)
			{
				s_graph_variant *variant = &reference->variants[j];

				if (variant->destination_mode == c && variant->destination_set == d && variant->unknown0e == e &&
					variant->unknown0f == f && variant->event_kind == g)
				{
					return variant->animation_id;
				}
			}
		}
	}
	return animation_id;
}

// Advances to the next suspension animation and copies its marker and travel settings.
// @retail 0x1dceb0
bool animation_graph_next_suspension(s_graph_iterator3c *iterator, s_graph_tag *graph)
{
	short index = iterator->next_index + 1;

	if (index < graph->unknown3c_count)
	{
		s_graph_element3c *element;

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

/* the animation of the given name in the graph or the graphs it inherits
   from, the graph first */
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

/* an orientation (as matrix4x3.cpp declares it) */


void __stdcall matrix4x3_to(transform4x3f *out, rigid_transform_scaled const *orientation);
int __fastcall matrix4x3_concatenate(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

/* the node matrices of the graph's skeleton from the nodes' orientations,
   the root node's relative to the given matrix */
// @retail 0x1dd1c0
void animation_graph_build_node_matrices(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations, transform4x3f const *root)
{
	long node_indices[255];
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
			matrix4x3_to(&matrix, &orientations[node_index]);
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

/* the identity transform */
real_quaternion_transform const g_real_math_identity_orientation = { { { 0.0f, 0.0f, 0.0f, 1.0f } }, { { 0.0f, 0.0f, 0.0f } }, 1.0f };
real_quaternion_transform *g_real_math_identity_transform = (real_quaternion_transform *)&g_real_math_identity_orientation;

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
#if GAME_BUILD && defined(PORT_RSQRTPS_XMM0) /* the port's own routine: port/README.md, "Host differences" */
		PORT_RSQRTPS_XMM0
#else
		rsqrtps xmm0, xmm0
#endif
		mulps xmm1, xmm0
		movaps [eax], xmm1
	}
}

// Unpacks the first root transform and returns true, or supplies the identity and returns false.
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

// Gets the next marker pair for the animation mode with the default mode as fallback.
// @retail 0x1dcf20
bool animation_graph_next_mode_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator)
{
	bool local_1 = false;
	long index = iterator->index + 1;

	for (;;)
	{
		s_graph_mode_entry *entry = NULL;

		while (iterator->step < 2 && !entry)
		{
			short local_0 = iterator->step;
			switch (local_0)
			{
			case 0:
				entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, iterator->mode, 0x14);
				break;
			case 1:
				entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, 0x30000d9, 0x14);
				break;
			}
			if (!entry)
			{
				iterator->step = local_0 + 1;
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
			local_1 = true;
			break;
		}
	}
	return local_1;
}

// Gets the next marker pair for a mode and weapon class, trying default names as fallbacks.
// @retail 0x1dcfa0
bool animation_graph_next_weapon_pair(s_graph_tag *graph, s_graph_pair_iterator *iterator)
{
	long index = iterator->index + 1;

	for (;;)
	{
		s_graph_mode_entry *entry = NULL;

		while (iterator->step < 4 && !entry)
		{
			/* the weapon class lookup is written out in each case: retail rereads
			   the weapon class after the first lookup */
			short local_0 = iterator->step;
			s_graph_mode_entry *mode_entry;
			switch (local_0)
			{
			case 0:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, iterator->mode, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, 0x14);
				}
				entry = result;
				break;
			}
			case 1:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, iterator->mode, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, 0x30000d9, 0x14);
				}
				entry = result;
				break;
			}
			case 2:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, 0x30000d9, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, 0x14);
				}
				entry = result;
				break;
			}
			case 3:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&graph->mode_count, 0x30000d9, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)sorted_array_find_by_key((s_sorted_array *)&mode_entry->child_count, 0x30000d9, 0x14);
				}
				entry = result;
				break;
			}
			}
			if (!entry)
			{
				iterator->step = local_0 + 1;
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

// Builds the skeleton matrices, reflecting one node across its local XZ plane under a different parent.
// @retail 0x1dd290
void animation_graph_build_mirrored_pose(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
	transform4x3f const *root, short mirrored_node_index, short mirror_parent_index)
{
	long node_indices[255];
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
			matrix4x3_to(&matrix, &orientations[node_index]);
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

/* the animation at (item, index) of a weapon type's set, or none */
static inline c_animation_in_graph animation_weapon_set_find_clip(s_graph_weapon_type *weapon_type_entry, long set,
	long item_index, long animation_index)
{
	c_animation_in_graph animation_id;
	s_graph_set_entry *set_entry = (s_graph_set_entry *)sorted_array_find_by_key(
		(s_sorted_array *)&weapon_type_entry->set_count, set, 0xc);

	if (set_entry)
	{
		animation_id = set_entry->items[item_index].animation_ids[animation_index];
	}
	return animation_id;
}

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

// @retail 0x1dc8c0
c_animation_in_graph s_graph_tag::transition_find(long mode, long weapon_class, long weapon_type, long name, char a, char b,
	long c, long d, char e, char f, char g)
{
	c_animation_in_graph result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;
		/* retail keeps mode on the stack, as if its address were taken */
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
			result = weapon_type_entry->variant_find(name, a, b, c, d, e, f, g);
			if (result.index != NONE)
			{
				animation_graph_request_variants(this, result);
				graph_resources_request(this, c, iterator_weapon_class, iterator_weapon_type, true, false);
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
