// @flags /O2 /Ob1 /arch:SSE /Gr
#include "orientations_storage.h"
/* UNKNOWN_1DACB0.CPP: the animation graph tag's lookups (0x1dacb0..0x1ddea0) */

#include "unknown_11c920.h"
#include "globals.h"
#include "unknown_1dacb0.h"
#include "animation_cache.h"
#include "unknown_0259d0.h"
#include "unknown_11cb00.h"

// @retail 0x1dafc0
s_graph_tag *function_1dafc0(s_graph_tag *graph, long graph_index)
{
	return graph_inherited_get(graph, graph_index);
}

/* requests the resource of an animation (inlined copies; the out-of-line one
   is function_1dd840) */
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

// @retail 0x1dd840
void function_1dd840(s_graph_tag *graph, long animation_index)
{
	graph_animation_request(graph, animation_index);
}

// @retail 0x1dd9d0
void function_1dd9d0(s_graph_tag *graph, c_type_709360 animation_id)
{
	if (g_510c20 && g_510c21 && animation_id.index != NONE)
	{
		s_graph_tag *arg_0e6cbc = graph;
		s_animation *animation;

		if (animation_id.graph_index != NONE)
		{
			arg_0e6cbc = function_1dafc0(graph, animation_id.graph_index);
		}
		animation = graph_animation_get(arg_0e6cbc, animation_id.index);
		if (animation->parent_animation != NONE)
		{
			animation = graph_animation_get(arg_0e6cbc, animation->parent_animation);
		}
		function_1dd840(arg_0e6cbc, animation_id.index);
		while (animation->next_animation != NONE)
		{
			graph_animation_request(arg_0e6cbc, animation->next_animation);
			animation = graph_animation_get(arg_0e6cbc, animation->next_animation);
		}
	}
}

// @retail 0x1daea0
s_animation *function_1daea0(s_graph_tag *graph, c_type_709360 animation_id)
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
			function_1dd9d0(graph, animation_id);
		}
	}
	return animation;
}

// @retail 0x1daff0
s_graph_inheritance *function_1daff0(s_graph_tag *graph, c_type_709360 animation_id)
{
	s_graph_inheritance *result = NULL;

	if (animation_id.index != NONE && animation_id.graph_index >= 0 && animation_id.graph_index < graph->inheritance_count)
	{
		s_graph_inheritance *inheritance;

		function_1dd9d0(graph, animation_id);
		inheritance = &graph->inheritance[animation_id.graph_index];
		if (inheritance->graph_tag_index != NONE && inheritance->node_map_flag_count > 0 && inheritance->node_map_count > 0 &&
			inheritance->node_map_flags && inheritance->node_map)
		{
			result = inheritance;
		}
		else if (inheritance->graph_tag_index != NONE)
		{
			function_1daea0(graph, animation_id);
		}
	}
	return result;
}

// @retail 0x1dadb0
short function_1dadb0(s_animation const *animation, long type)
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

// @retail 0x1dade0
short function_1dade0(s_animation const *animation, long type, long frame)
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

// @retail 0x1dae20
short function_1dae20(s_animation const *animation)
{
	return animation_event_frame_get(animation, 0);
}

// @retail 0x1dae50
short function_1dae50(s_animation const *animation)
{
	return animation_event_frame_get(animation, 1);
}

// @retail 0x1dae80
long function_1dae80(s_animation const *animation)
{
	long result = NONE;

	if (animation->sound_event_count > 0)
	{
		result = animation->sound_events[0].sound;
	}
	return result;
}

// @retail 0x1daf30
real *function_1daf30(s_graph_tag *graph, c_type_709360 animation_id)
{
	real *result = NULL;

	if (animation_id.index != NONE)
	{
		s_animation *animation;

		function_1dd9d0(graph, animation_id);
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

// @retail 0x1db120
void *function_1db120(s_graph_tag *graph, long mode, long weapon_class, long weapon_type)
{
	return graph_weapon_type_get(graph, mode, weapon_class, weapon_type);
}

// @retail 0x1dd490
long function_1dd490(s_graph_tag *graph, long flags)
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

// @retail 0x1dd4c0
bool function_1dd4c0(long render_model_tag_index, s_graph_tag *graph, long *node_count, long *node_map)
{
	s_render_model_nodes *render_model = (s_render_model_nodes *)g_4e3b44[render_model_tag_index & 0xffff].bytes;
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

// @retail 0x1dd5d0
c_type_709360 *function_1dd5d0(s_graph_tag *graph, c_type_709360 animation_id, c_type_709360 *output)
{
	c_type_709360 result = animation_id;

	if (animation_id.index != NONE)
	{
		s_animation *animation = function_1daea0(graph, animation_id);

		if (animation->parent_animation != NONE || animation->next_animation != NONE)
		{
			short parent_index = function_1daea0(graph, animation_id)->parent_animation;

			if (parent_index != NONE)
			{
				result.index = parent_index;
			}
		}
	}
	*output = result;
	return output;
}

PRIVATE __forceinline real function_1dd632(bool arg_0, s_random_globals *arg_1)
{
	return arg_0 ? function_x82e52f(&arg_1->unknown0, NULL, 0) : function_x82e52f(&arg_1->seed, NULL, 0);
}

// @retail 0x1dd630
c_type_709360 *function_1dd630(s_graph_tag *graph, c_type_709360 *result, c_type_709360 animation_id, bool first_seed)
{
	if (animation_id.index != NONE)
	{
		s_animation *animation = function_1daea0(graph, animation_id);

		if (animation->parent_animation != NONE || animation->next_animation != NONE)
		{
			s_graph_tag *arg_0e6cbc = graph;

			if (animation_id.graph_index != NONE)
			{
				arg_0e6cbc = function_1dafc0(graph, animation_id.graph_index);
			}
			long temporary;
			animation_id = *function_1dd5d0(graph, animation_id, (c_type_709360 *)&temporary);
			animation = graph_animation_get(arg_0e6cbc, animation_id.index);
			if (1.0f > animation->weight)
			{
				real random = function_1dd632(first_seed, g_4e7408);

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
					animation = graph_animation_get(arg_0e6cbc, next_index);
				}
			}
		}
		if (animation_id.index != NONE)
		{
			function_1dd9d0(graph, animation_id);
		}
	}
	*result = animation_id;
	return result;
}

// @retail 0x1dd7a0
void function_1dd7a0(long *reference)
{
	reference[0] = NONE;
	reference[1] = NONE;
	((short *)reference)[4] = NONE;
	((short *)reference)[5] = 0;
	reference[3] = NONE;
	reference[4] = NONE;
}

// @retail 0x1dd7c0
byte *function_1dd7c0(s_graph_tag *graph, c_type_709360 animation_id)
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

// @retail 0x1dd880
void function_1dd880(s_graph_tag *graph, c_type_709360 animation_id, s_graph_tag **arg_0e6cbc, s_animation **animation)
{
	*arg_0e6cbc = NULL;
	*animation = NULL;
	if (animation_id.graph_index == NONE)
	{
		*arg_0e6cbc = graph;
	}
	else
	{
		*arg_0e6cbc = graph_inherited_get(graph, animation_id.graph_index);
	}
	*animation = graph_animation_get(*arg_0e6cbc, animation_id.index);
}

// @retail 0x1ddab0
void function_1ddab0(s_graph_tag *graph)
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

// @retail 0x1ddaf0
void function_1ddaf0(s_graph_tag *graph)
{
	long i;

	function_1ddab0(graph);
	for (i = 0; i < graph->inheritance_count; i++)
	{
		function_1ddab0(graph_inherited_get(graph, i));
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

// @retail 0x1ddb40
void function_1ddb40(s_animation_data *data, s_graph_tag *graph, c_type_709360 animation_id)
{
	if (animation_id.index != NONE)
	{
		s_animation *animation = function_1daea0(graph, animation_id);

		byte *bytes = function_1dd7c0(graph, animation_id);

		animation_data_fields_set(data, bytes, &animation->sizes, animation->node_count,
			animation->frame_info_type, animation->frame_count);
	}
}

/* the body of 0x1ddb90, which retail inlines into the graph's lookups through
   0x1ddd00 and 0x1ddc70 (graph_resources_request below) */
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

// @retail 0x1ddb90
void function_1ddb90(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	graph_type_resources_request(graph, mode, weapon_class, weapon_type, urgent, other);
}

// @retail 0x1ddc70
void function_1ddc70(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	if (urgent || other)
	{
		function_1ddb90(graph, mode, weapon_class, weapon_type, urgent, other);
		function_1ddb90(graph, mode, weapon_class, 0x30000d9, urgent, other);
		function_1ddb90(graph, mode, 0x30000d9, weapon_type, urgent, other);
		function_1ddb90(graph, mode, 0x30000d9, 0x30000d9, urgent, other);
		function_1ddb90(graph, 0x30000d9, 0x30000d9, 0x30000d9, urgent, other);
	}
}

// @retail 0x1ddd00
void function_1ddd00(s_graph_tag *graph, long mode, long weapon_class, long weapon_type, bool urgent, bool other)
{
	if (urgent || other)
	{
		long i;

		function_1ddc70(graph, mode, weapon_class, weapon_type, urgent, other);
		for (i = 0; i < graph->inheritance_count; i++)
		{
			function_1ddc70(graph_inherited_get(graph, i), mode, weapon_class, weapon_type, urgent, other);
		}
	}
}

/* 0x1ddc70 and 0x1ddd00 as retail inlines them into the graph's lookups */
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

// @retail 0x1dacb0
void function_1dacb0(s_graph_tag *graph, c_type_709360 animation_id, real *event_distance, real *distance)
{
	real total = 0.0f;
	real total_at_event = 0.0f;
	s_animation *animation = function_1daea0(graph, animation_id);
	s_animation_data data;
	s_animation_data_sizes *sizes;

	function_1ddb40(&data, graph, animation_id);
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
c_type_709360 s_graph_weapon_type::variant_find(long name, char a, char b, long c, long d, char e, char f, char g)
{
	c_type_709360 animation_id;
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

				if (variant->unknown04 == c && variant->unknown08 == d && variant->unknown0e == e &&
					variant->unknown0f == f && variant->unknown0c == g)
				{
					return variant->animation_id;
				}
			}
		}
	}
	return animation_id;
}

// @retail 0x1dceb0
bool function_1dceb0(s_graph_iterator3c *iterator, s_graph_tag *graph)
{
	short index = iterator->next_index + 1;

	if (index < graph->unknown3c_count)
	{
		s_graph_element3c *element;

		iterator->next_index = index;
		element = &graph->unknown3c[index];
		iterator->animation_id = element->animation_id;
		iterator->unknown10 = element->unknown14;
		iterator->unknown0c = element->unknown10;
		iterator->unknown00 = element->unknown08;
		iterator->unknown08 = element->unknown0c;
		iterator->index = index;
		iterator->unknown04 = element->unknown18;
		iterator->unknown1c = element->unknown24;
		iterator->unknown18 = element->unknown20;
		iterator->unknown14 = element->unknown1c;
		if (iterator->animation_id.index != NONE)
		{
			function_1dd9d0(graph, iterator->animation_id);
		}
		return true;
	}
	return false;
}

/* the animation of the given name in the graph or the graphs it inherits
   from, the graph first */
// @retail 0x1dd0b0
c_type_709360 s_graph_tag::animation_by_name(long name)
{
	c_type_709360 animation_id;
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
				if (animation->name == *(volatile long const *)&name)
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
			function_1dd9d0(this, animation_id);
		}
	}
	return animation_id;
}

/* an orientation (as unknown_141590.cpp declares it) */


void __stdcall function_1421f0(transform4x3f *out, rigid_transform_scaled const *orientation);
int __fastcall function_142a60(transform4x3f const *a, transform4x3f const *b, transform4x3f *result);

/* the node matrices of the graph's skeleton from the nodes' orientations,
   the root node's relative to the given matrix */
// @retail 0x1dd1c0
void function_1dd1c0(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations, transform4x3f const *root)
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
			function_1421f0(&matrix, &orientations[node_index]);
			function_142a60(parent, &matrix, &matrices[node_index]);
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
real_quaternion_transform *g_4687d8;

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
		rsqrtps xmm0, xmm0
		mulps xmm1, xmm0
		movaps [eax], xmm1
	}
}

// @retail 0x1dd8f0
bool function_1dd8f0(s_graph_tag *graph, c_type_709360 animation_id, real_quaternion_transform *transform)
{
	bool result = false;
	s_graph_tag *arg_0e6cbc;
	s_animation *animation;

	function_1dd880(graph, animation_id, &arg_0e6cbc, &animation);
	if (animation->first_frame_index != NONE)
	{
		s_animation_first_frame *a = &arg_0e6cbc->first_frames[animation->first_frame_index];

		first_frame_rotation_unpack(a, transform);
		transform->position = a->position;
		transform->scale = a->scale;
		function_1dd9d0(graph, animation_id);
		result = true;
	}
	else
	{
		*transform = *g_4687d8;
	}
	return result;
}

// @retail 0x1dcf20
bool function_1dcf20(s_graph_tag *graph, s_graph_pair_iterator *iterator)
{
	bool local_1 = false;
	long index = iterator->index + 1;

	for (;;)
	{
		s_graph_mode_entry *entry = NULL;

		while (iterator->step < 2 && !entry)
		{
			short local_0 = *(volatile short const *)&iterator->step;
			switch (local_0)
			{
			case 0:
				entry = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&graph->mode_count, iterator->mode, 0x14);
				break;
			case 1:
				entry = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&graph->mode_count, 0x30000d9, 0x14);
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

// @retail 0x1dcfa0
bool function_1dcfa0(s_graph_tag *graph, s_graph_pair_iterator *iterator)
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

				mode_entry = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&graph->mode_count, iterator->mode, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, 0x14);
				}
				entry = result;
				break;
			}
			case 1:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&graph->mode_count, iterator->mode, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&mode_entry->child_count, 0x30000d9, 0x14);
				}
				entry = result;
				break;
			}
			case 2:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&graph->mode_count, 0x30000d9, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&mode_entry->child_count, iterator->weapon_class, 0x14);
				}
				entry = result;
				break;
			}
			case 3:
			{
				s_graph_mode_entry *result = NULL;

				mode_entry = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&graph->mode_count, 0x30000d9, 0x14);
				if (mode_entry)
				{
					result = (s_graph_mode_entry *)function_1dd560((s_sorted_array *)&mode_entry->child_count, 0x30000d9, 0x14);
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

static inline void cross_product3d_1dd290(vector3f const *a, vector3f const *b, vector3f *result)
{
	result->i = a->j * b->k - a->k * b->j;
	result->j = a->k * b->i - a->i * b->k;
	result->k = a->i * b->j - a->j * b->i;
}

// @retail 0x1dd290
void function_1dd290(s_graph_tag *graph, transform4x3f *matrices, rigid_transform_scaled const *orientations,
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
			function_1421f0(&matrix, &orientations[node_index]);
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
				cross_product3d_1dd290(&up, mirrored_forward, &matrix.left);
				matrix.up = up;
				matrix.position = position;
			}
			function_142a60(parent, &matrix, &matrices[node_index]);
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
static inline c_type_709360 animation_find_in_type_1dc790(s_graph_weapon_type *weapon_type_entry, long set,
	long item_index, long animation_index)
{
	c_type_709360 animation_id;
	s_graph_set_entry *set_entry = (s_graph_set_entry *)function_1dd560(
		(s_sorted_array *)&weapon_type_entry->set_count, set, 0xc);

	if (set_entry)
	{
		animation_id = set_entry->items[item_index].animation_ids[animation_index];
	}
	return animation_id;
}

// @retail 0x1dc790
c_type_709360 s_graph_tag::animation_find(long mode, long weapon_class, long weapon_type, long set, long item_index,
	long animation_index, long *found_mode, long *found_weapon_class, long *found_weapon_type)
{
	c_type_709360 result;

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
			result = animation_find_in_type_1dc790(weapon_type_entry, set, item_index, animation_index);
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
			function_1dd9d0(this, result);
		}
	}
	return result;
}

// score 812 (was 812): The 0x2c frame agrees. First +0x4 exchanges ECX and EDX for the class and NONE. Retail
// has three adjacent iterator outputs below the result, and its candidate occupies the expired found-mode
// parameter slot. The opening build assigns that slot to the iterator mode. Later retail keeps an EBP zero
// through the fifth type request and inheritance setup. The trials test whether carrying the selected
// identifier’s real validity into the inlined resource requests changes that zero lifetime and the coupled
// result and output allocation.
// Earlier at 812 (was 812): frame 0x2c agrees; the weapon_class/NONE register pair at entry, the result/output/candidate
// homes, the second request's EBX/EBP roles and the later EBP zero remain (r924 and r120 entries at the end).
// MiniMax B (11-18): no new form, no lower score (828, was 828): the frame 0x2c agrees, but retail keeps its
// three iterator outputs at the bottom of the frame with the result four bytes above ours and gives the dead
// found_mode argument's home to the per-pass candidate, and the opening compare still loads the weapon class
// into ECX where retail uses EDX; the calls, the argument order and the two requests are unchanged, so the body
// stays as it is.
// MiniMax S (11-17): no new form, no lower score (828, was 828); the frame 0x2c agrees, but retail keeps its three iterator outputs at the bottom of the frame with the result four bytes above ours and a dead input slot for the candidate, and the earlier home moves (991-1004) and the grouped-outputs array (807, an aggregate grouping, dropped) did not recover them, so the body stays as it is.
// MiniMax E (11-14): no new form, no lower score (828, was 828): retail holds the found mode in EBP across the lookups
// and keeps the graph pointer in EBX, so the table pointer takes the dead parameter's home; this build re-reads the mode
// from its home at each lookup, keeps the table pointer in EBX and loads the graph pointer into EBP once per kind. The
// frame size agrees; the home given to the dead parameter decides every offset after it.
// MiniMax H (11-11): no new form, no lower score (828); the six declaration orders of the mode, class and type out-locals all compile to the same code, so their frame homes are not set by the declaration order, and the first difference is still retail's compare of the weapon class against NONE with the operands the other way round.
// MiniMax G (11-12): the three resolved outputs now share one array whose entries are set after the class check, which moves the -1 stores past the compare and puts the per-attempt candidate in the found_mode argument home where retail has it; the class load still lands in ECX where retail uses EDX, the result sits at frame+0x00 where retail has frame+0x0c, and the resolved outputs sit at frame+0x04 where retail has frame+0x00.
// MiniMax B (11-20): no new form, no lower score (828): the class and NONE registers are still exchanged, retail's iterator outputs sit at frame+0x8/+0xc/+0x10 and its result shorts at frame+0x14/+0x16 where ours uses the borrowed found-mode argument's slot and homes below the frame, and the later EBP zero is still missing; the form that reaches 755 needs the found-flag loop, a bool flag set by one test and read by the next, which is kept only with a match.
// MiniMax G (11-20): no new form, no lower score (828): the frame 0x2c still agrees and the first difference is still the class compare against NONE with the operands exchanged, with the iterator outputs and the result shorts in the wrong frame homes and the later zero still missing; the form that reaches 755 needs a bool flag set by one test and read by the next, which is kept only with a match.
// r200: 828 (was 828), unchanged. Frame 0x2c agrees; class/NONE, result/output/candidate homes and later zero carrier remain.
// Earlier lane 8 rounds 164 and 166 are recorded near the end of this note.
// M3 lane 8 r164 and r166 forms appear at the end.
// Frame 0x2c agrees; class/NONE, result/output/candidate homes and later zero carrier remain. See also lane 8 r164 and r166 below.
// Earlier trials from m3 lane 8 rounds 164 and 166 follow below.
// m3 lane 3 r250 (fast with 0x1dd560/0x1dd9d0, control 828; masked = registers and stack offsets masked, aligned):
// ours homes iterator_mode in found_mode's argument slot where retail homes the per-pass candidate there. The candidate
// dropped with `result = named ? named->animation_id : c_type_709360();` 978; the same as if/else 977 (retail's 2825 B,
// masked 102 against 72); the weapon_class NONE test as `if (weapon_class != NONE) { ... }` 1040 (lane 14 r43's single exit,
// re-measured); 0x1dc790's matched loop shape (iterate ahead of `while (!found && entry)`, iterate again in the else arm)
// with the early return kept 995 (2825 B and retail's 1011 instructions, masked 86); that loop with the if/else result 998.
// MiniMax E (11-16): no new form, no lower score (828); the frame 0x2c still agrees, but retail keeps the three
// iterator outputs at the bottom of the frame while ours leaves one in a reused argument home and the result shorts
// 4 bytes lower; the class/NONE registers, the result/output/candidate homes and the later zero carrier remain.
// NOT kept (coordinator review, MiniMax G 11-13): 828 -> 807 came from grouping the three resolved outputs into one
// `long resolved[3]` array (an aggregate grouping locals: kept only with a byte match); the three named locals stay.
// MiniMax S (11-06): Measured from the frame base, retail keeps iterator_weapon_type at frame+0x04,
// iterator_weapon_class at frame+0x00 and iterator_mode at frame+0x08, while ours keeps iterator_weapon_type
// at frame+0x00, iterator_mode at frame+0x04 and iterator_weapon_class in the reused argument slot; our
// result shorts therefore land at frame+0x08 instead of frame+0x0c and the tail compares out of step.
// result/output homes and initial ECX/EDX differ;
// frame 0x2c agrees; class/NONE registers, result/output/candidate homes and later zero carrier remain.
// original selectors via iterator 1016; failed-result exit 1012; zero
// iterator 996; two-pass requests 2187; inline depth two 828 (fast counts).
// Mode initialized only by iterator 828; retained native selected index 838; library candidate copy 828;
// shared graph receiver 828; requested-class snapshot 828. Frame 0x2c agrees; homes remain.
// class/NONE registers, result/output/candidate homes and later zero carrier differ.
// Earlier 828 (was 828): class/NONE registers, result/output/candidate homes and later zero carrier differ.
// Named-entry latch 828; direct result with entry latch 1000; iterator mode/class keys 1016;
// iterator mode/type keys 837; entry latch with native initialization 826 (two-point gain rejected);
// combined continuation while 828.
// frame 0x2c agrees; result/output homes and initial ECX/EDX remain. Existing complete
// helper for original request 2287; resolved request 2208; both 3530; immutable requested mode/type 828/828.
// Shared iterator and helper bodies unchanged.
// Frame 0x2c agrees; class/NONE and result/output/candidate homes plus later zero
// carrier remain. Candidate before iterator 967; post-search result copy 998; earlier candidate/native
// iterator 965; post-search copy with saved mode 998; with saved type 998 (fast).
// Frame 0x2c agrees; result/output/candidate homes remain. Entry iterator after result 1004; missing-name continue 991; returned-object library copy 828; entry iterator before result 993; shared success predicate 992 (fast).
// Native iterator with mode default omitted 826; that form with named-entry latch 826;
// with candidate field copies 920; with retained requested result 994; with result-driven while 826.
// frame 0x2c agrees; class/NONE, result/output homes and later zero remain.
// Tight iterator scope 828; entry output declarations 828; combined scopes 828; native-long
// selected index 990; all original keys retained jointly 828 (fast).
// Requested-mode output initialization 833; returned constructor expression 828; condition-declared named lookup 828; retained class/type key pair 828; mode initialization plus native iterator 831 (fast).
// Earlier 828 (was 828): Frame 0x2c agrees; class/NONE and result/output/candidate homes plus later zero
// Round 112: Iterator, animation-request and cache-request inline declarations 828 each;
// iterator/request and iterator/cache pairs 828 each; chained output defaults 828; chained native
// null entries 828.
// Round 349: Explicit returned copy 828; reverse output defaults 828; shorter candidate scope 828; scope plus return copy 828; defaults plus return copy 828 (fast).
// Per-attempt constructor expression 828; native candidate reset 980; candidate reset/latch 980; paired native
// transfers 988; result constructed after outputs 1004. Native reset aligns initial result home at +0x14, but
// iterator-output/candidate homes and later zero carrier remain.
// Pre-lookup native default conditional 951; class key first 828; type key first 978; index-first
// native transfers 846; sorted lookup noinline 828; type/class/mode output defaults 828.
// Result/output/candidate homes and later zero carrier remain; original body/declaration restored.
// Round 357: Output defaults before class guard 979; traversal-only defaults before
// guard 1007; both 1005; selector-only setup before result 832; selector/output setup 833.
// Entry-owned optional mode/class/type output pointers, all three pairs and all
// three jointly 828 each; immutable joint pointers 828. All aliases restored.
// Loop-lived native candidate reset with guaranteed-mode default omitted, condition-scoped
// lookup, shortened traversal phase, their combinations and traversal-first defaults: 932 each.
// Return object after the class guard, with native iterator/post-lookup candidate/guaranteed
// mode-write combinations: 988/1001/999/1001/989/1000/999/1001 (2825 bytes, first +0).
// Original constructor timing, iterator, candidate, output order and resource requests restored.
// Partial traversal-zero subsets before requested keys (step/mode-entry/both/class-entry/
// step-class/both-entry) 828/827/828/828/828/827; interleaved key/zero stores 828/828
// (fast control 828). Small gains rejected; original initialization and body restored.
// Round 267: Complete named-identifier producer, native value/caller output, default before
// lookup/after lookup/on failure, ordinary/forced expansion 828/828/932/932/996/996/998/998.
// Original candidate, iterator, resource requests and all helpers restored.
// Round 392: Actual iterator output receivers in mode/class/type input slots, all three pairs and all,
// then all with native iterator initialization: 982/1026/982/1023/1001/1023/1001/1024. Original parameter and output lifetimes restored.
// Round 394: Native resolved-name output record, member/aggregate construction, guarded/entry
// declaration and direct/record set key: 837/984/837/964/993/993/993/999. Grouped forms require a match; all restored.
// Round 176: Entry candidate constructed before returned object, with complete/native-word reset,
// member/native iterator and retained/producer-written mode default: 932/986/932/986/932/893/932/895.
// All reach 2825 bytes; native reset fixes initial class/NONE roles and result +0x14 but adds entry
// candidate stores and leaves traversal/candidate homes. Original constructors and complete body restored.
// Round 268: One retained selection-success or selection-absence test, bool/byte/short/long, shared by
// loop and requests: 1023/1023/998/1000/991/991/999/999. Original body restored.
// Round 417: existing native resource hierarchy expanded through one/two/three levels,
// original/resolved/both requests: 2101/2157/3335, 1989/1988/2978, 828/828/828. Full
// expansion ties but changes matched helper controls; all declarations and body restored.
// Unsigned class key/set key/both/all four input-key domains 828 each; definitions
// and shared declarations restored.
// Round 425: Iterator graph field at every post-search graph use, with all eight
// requested mode/class/type field subsets, 969/964/1008/1024/969/964/1008/1024.
// Original graph/key owners, constructors, iterator outputs and requests restored.
// Round 197: Immutable native candidate with both member transfers and native-iterator/
// readonly named-source/readonly iterator-entry masks 0..7 all 997 at 2825 bytes.
// The matched channel-refresh caller also differs; original complete body restored.
// DL204: last native named-record selection, guarded/conditional complete result,
// mutable/readonly source and member/aggregate iterator 990/1005/990/1005/990/1005/990/1005. Restored.
// Round 459: Resolved-output defaults after corresponding key stores,
// mode/class/both/type/mode-type/class-type/all 828/828/828/828/828/828/828; all after traversal defaults
// 826. Original initialization restored. All executable trial forms restored.
// Round 262: Ordinary inline metadata on existing private resource levels: outer alone 3524
// (310/2825); middle/inner and all remaining pairs/triple 828 each; all with forced existing
// animation-resource expansion 828. All provider metadata, target body and request tuples restored.
// Round 43 (lane 14, fast, both bodies): single exit as the matched 0x1dc790 1040 (2857 bytes); 0x1dc790's
// iterator field order 828 (code changes); both 1040; iterator outputs declared after the iterator initialisation
// 826 (two-point gain rejected); that with 0x1dc790's field order 828. Retail gives found_mode's dead parameter home
// to the per-attempt candidate (ours to iterator_mode) and the no-result path its own epilogue.
// Round 489: chained candidate/result assignment in the named branch, native iterator, late constant
// candidate and missing name branch first, combinations 978/976/984/982/991/989/984/982.
// All reach 2825 bytes but regress; original complete producer, iterator and body restored.
// Round 211: native resolved-key array in six fixed mode/class/type layouts 823 each;
// entry-before-result array 978; array initialized after iterator setup 821.
// Best gain seven is below the keep floor; grouped storage also requires a match.
// Original separate outputs and complete body restored; result/class/NONE homes remain.
// Round 53 (m3 lane 1): 736 of the 810 differing lines are one inserted instruction per resource
// request: retail holds a zero in EBP from the fifth type request (all keys 0x30000d9) through the
// inheritance loop's index/offset stores (`cmp eax, ebp`, `mov [home], ebp`), ours tests with
// `test eax, eax` and stores immediates, so all later lines shift. In the first 100 lines retail gives
// the dead found-mode argument home to the loop candidate (then the request pointer; index and offset
// take the found-class/found-type homes); ours gives it to the iterator mode output. Candidate renamed
// 828 (same code); `while ((entry = iterate()) != NULL) {...; if (found) break;}` 998 (rotated,
// 2839 bytes); `while (true)` with both breaks 998; the three outputs as one record (grouping
// diagnostic) 823 (candidate, request pointer, index and offset homes then retail's; result sits below
// the record); candidate declared beside the outputs and reset each pass 932 (frame 0x30); result as
// `named ? named->animation_id : c_type_709360()` 978.
// Round 68: the found_mode slot goes to iterator_mode (the found-class slot when found_mode is unused, 987);
// retail gives it to the per-pass candidate, as a grouped mode/class/type record does (823, grouping form).
// Renamed candidate/mode/result (four forms) 828 each. While loop with break on result/candidate/guarded
// copy 998/998/999 (iterate call duplicated at the bottom); one result write per pass 993 (2825 bytes);
// candidate declared after the lookup 996; candidate before the iterate call 967 (as listed).
// Round 216: Complete selected identifier through optional outputs and return copy
// after outputs/after requests, with member/native iterator and before/after-lookup reset:
// 998/998/998/998/1017/1017/1017/1017. Original constructor and publication lifetimes restored.
// Round 234: Downstream request eligibility as the actual urgent argument, bool/byte/short/long after
// outputs 996/995/1008/1009; before outputs 996/995/1009/1010. Original search and request guards
// restored.
// Round 47 (m3 lane 14, fast): both builds keep `mode` in EBP for the first four type requests; once it is dead
// retail caches a zero there (`xor ebp, ebp` before the fifth request's lookups, `cmp reg, ebp` for its tests and
// the inheritance loop's tests, index and offset zero stores), ours uses `test` and immediates and jumps over
// the loop's alignment padding (`jle; jmp`) where retail falls through it. The found outputs stored after the
// requests 1009 (2849 bytes); the iterated kinds requested before the asked-for ones 980; the named-animation
// pointer declared at the block top 828; the iterator outputs declared before the iterator 828; the iterator
// declared after the entry pointer 828. 0x1dbc80 stays 828 in every form.
// Round 43 (lane 15, fast): retail keeps the three iterator outputs contiguous in mode, class, type order and gives the
// per-attempt candidate found_mode's dead parameter home; the three outputs as one `long found[3]` do the same (807, not kept: locals packed into an array are against the lane rules; the
// global alignment falls 163 -> 141, candidate stores now at retail's [esp+0x60]); with the iterator stored graph, zeros, keys as
// retail and matched 0x1dc790 807, not kept (no gain). On that: initialised array 823, anonymous struct 823, memset of the array 807, any array/result names
// or array declared first 807 (renaming the locals on the old form 828: names do not move this home). Outputs and id as one named
// struct: 972 (2807 bytes), retail's first 11 instructions and frame, with loop forms for/while/flag all the same code (for or
// while with a break 997, 2839 bytes; flag 972); a second id set on both loop exits gives retail's reload path and jump shape 979
// (2825 bytes; on the array form 988), the store-order permutations of the iterator 818-972. Left: retail's NONE reloaded after
// the je (`or eax, -1`), ECX carrying the id from the loop to the 0x1dd9d0 call, the second request's EBX/EBP roles and the late
// zero carrier.
// M294: Per-attempt scalar candidate graph/index short/short, short/long, long/short, long/long,
// defaults before/after lookup:
// 1012/1012/1012/1012/1012/1012/1012/1012. Original complete executable source restored.
// P260: Partial resolved-output sentinels before result construction, subsets
// mode/class/both/type/mode-type/class-type: 830/830/979/830/979/979; mode/class after it
// 830/830. Original constructor, iterator and complete body restored.
// N308: Shared resource/inheritance counter zero lifetimes and independent resource ordinals,
// seven subsets 1011/902/1007/828/1011/902/1007; complete graph with plain inheritance while 1007.
// Several shared users regress; every helper and original body restored. Return/output/candidate
// homes, class/NONE roles and persistent zero carrier remain.
// w14A (r718 base, fast 828/828): statement walk of both twins against retail, block by block. Their retail bodies are identical
// but for the named-animation array at entry+4 (0x1db170) versus the overlay array at entry+0xc (0x1dbc80). Iterator setup and
// zero stores, per-pass candidate reset to NONE, the 8-byte lookup keyed by `set`, the NULL-entry break, found-id loop exit, the three
// optional output stores, the NONE test, 0x1dd9d0, both resource requests (first keyed by the arguments, second by the iterator's
// outputs) with five kinds each in retail's order, and the inheritance loops all agree: no behaviour difference. All remaining
// instruction differences are register homes/scheduling, the EBP zero (about 736 shifted lines) and epilogue layout: retail returns
// through four epilogues (early NONE class 0x1dbc6b, no result 0x1dbc47, empty second inheritance loop 0x1dbc57, loop end), ours
// through one (part of the 2807 against 2825 byte gap). No source change kept.
// Round 520: actual named-table pointer/reference before/after candidate construction,
// original/native iterator: 828/828/828/828/826/826/826/826.
// Field receivers do not match; two-count initialization gains rejected. Body restored.
// M319: Native urgent-resource/inheritance/both endpoints, field-read bounds
// 1325/807/1341; cached bounds 999/808/999; urgent/both equality bounds 999/999.
// Inheritance-only 807/808 loses matched 0x1dc8c0 to 565/558; shared-user
// gate rejects both. Every helper/body restored; initial/output homes and zero remain.
// N334: Complete per-attempt result defaults before/after lookup, aggregate/member transfer,
// then the same four without the guaranteed mode default: 989/927/993/1002/988/926/992/995. Frames
// 0x2c/0x34 and result/output homes regress. Separate candidate, iterator and full body restored.
// Round 45 (m3 lane 2, fast, base 828): aggregate-initialized iterator 826 (as round 520's native iterator); the
// search wrapped in `if (weapon_class != NONE)` 1040 (2857 bytes); early `return c_type_709360();` with the result
// declared in the block 988 (2825 bytes, the early exit gets its own epilogue); the candidate after the lookup 996
// (as listed); the three outputs set by one chained assignment 828 (same code).
// Round 63 (m3 lane 10, plain-confirmed): the matched siblings' form (0x1dc790/0x1dc8c0: `if (weapon_class
// != NONE)` block, iterator stores graph/step/entries then mode/class/type, first iterate before `while (!found
// && entry)`, `found = true` or re-iterate in the else arm) 755 at 2825 bytes (twin 0x1dbc80 the same); without
// the flag as `while (result.index == NONE && entry)` with `if (result.index == NONE)` re-iterate 755 (same code).
// Not kept: a flag set in a test / a guard repeating the loop test, kept only on a match. On it: the loop as
// `while (entry && result.index == NONE)` 1104; `while (entry) {...; if (found) break; iterate}` 1049; original
// iterator store order 765; candidate renamed after the iterator outputs 755; existing 0x1ddd00 called (stays out of
// line) 3494; early return in place of the block 995; `while (entry && !found)` 1132. Left on the 755 form: found_mode's
// dead home goes to iterator_mode (retail: the candidate), and retail's `xor ebp, ebp` zero for the fifth type request
// and the inheritance init (matched 0x1dc8c0 has `xor ecx, ecx` there; ours `test`, immediates and a jmp over padding).
// Round 124 (m3 lane 7, fast): iterator outputs renamed resolved_* 828 (same code); no candidate, result
// set in an if/else on `named` 977 (2825 bytes); a `graph` local for `this` 828 (same code); a `for` over
// the iterate call with a found break 998 (2839 bytes); chained NULL entry stores 828. Body restored.
// M3 lane 7 r126 (fast, 0x1dc790/0x1dc8c0 checked): retail's EBP zero is the inheritance loop's `i = 0` (the matched
// out-of-line 0x1ddd00 keeps i in EBP: `xor ebp, ebp; cmp eax, ebp; mov [esp+0xc], ebp`), placed before the fifth type
// request and also used for its NULL/count tests; the requests' mode-table temp shares found_mode's dead home with the
// loop candidate. `long i = 0;` above the kinds request in the inline helper 1011 (loses 0x1dc8c0; no EBP zero); an
// inline iterator-setup helper for both twins (siblings' store order) 828; `for (long i = 0; ...)` 828; the outputs
// declared type, class, mode 828 (stores reorder; iterator_mode keeps found_mode's home); the per-type lookup as an
// inline helper returning the id, as the siblings do, for both twins 828. All restored.
// DH347: Iterator record lifetime ends after search/output publication, with guarded/entry
// scalar defaults and member/native aggregate initialization: 828/828/979/979/828/828/979/979.
// Original full body restored; frame agrees, class/NONE and result/output homes plus late zero remain.
// DL263: Const complete value-return interface with original producer, explicit return copy,
// single exit, loop-lived candidate, immutable candidate, native result words, iteration entry and
// direct result producer: 828/828/1011/932/978/979/828/977. NOT kept: no exact return-contract
// keeper; original interface and complete body restored. Frame 0x2c agrees; class/NONE,
// output/candidate homes and late zero remain.
// N371: Actual selector/output-pointer/search-key formal lexical families, seven
// subsets then complete result/local roles: 828/828/828/828/828/828/828/828. NOT kept: unmatched
// parameter-home forms; original body restored; class/NONE, result/output/candidate homes and zero remain.
// M3 lane 8 r135 (fast; raw/register-masked/stack-masked aligned, base 580/234/76): the siblings' form again 755 (297/525/57, 2825
// bytes), through the mode's address 755; on it the candidate at the block top or after the entry pointer 1028 (2856 bytes), the
// iterator outputs renamed either way 755 (same homes), type first 755, the result set before the search test 1005, a direct result
// with a default 1021 (206/151/86, 2841 bytes). Retail's late zero is a temp in EBP from the first kinds lookup on; ours keeps
// a parameter in EBP over that block and re-reads it (retail reads it from the stack), so the zero stays immediates. Flag form: match-only.
// DL274: Six native stack-formal home reads individually, mode/class pair, then all six: 828/828/828/828/828/828/828/828.
// NOT kept: native class/NONE, candidate/output/result homes and late zero remain; no eligible byte match or native repair.
// Original complete executable source restored.
// M3 lane 12 r93 (fast): the second request's keys copied into named locals first 828 (identical: the copies coalesce);
// `if (result.index == NONE) return result;` with the calls unguarded 1012 (2839 bytes); the inheritance loop as a while
// with `long i = 0;` above the kinds request 1011 (0x1dbc80 1011, loses 0x1dc8c0 to 474: the zero is stored at the top);
// the inherited graph named in the loop 828; the siblings' iterator store order 828; the search, outputs and requests in
// one `while (true)` with a found `continue` and a closing break 828 (same code). Diagnostics: the second request dropped
// 2235 (no zero register even then); 1dd9d0 and both requests inside the loop's found pass (outputs after the loop) 991 at
// 2825 bytes with retail's `xor ebp, ebp; cmp eax, ebp` zero and `mov [i], ebp` stores; the outputs after the requests,
// outside the loop, 1009 without it. Our build makes the EBP zero only for request code inside the search loop.
// m3 lane 12 r103 (fast, both bodies; 0x1dc8c0/0x1dd9d0 matched throughout): the entry pointer declared in the loop 828;
// the candidate as `named ? named->animation_id : c_type_709360()` 978; mode read through its own address as 0x1dc8c0
// does 828; that with the outputs declared after the iterator's stores 826; the outputs there with the candidate declared
// at the top of the loop body 965 (2825 B, the candidate reset leaves the lookup's argument pushes). Retail's three
// epilogues (early NONE, the no-result/loop end pair through ECX, the empty second inheritance loop through EDX) stay one.
// MiniMax I (11-10): no new form, no lower score; the iterate helper takes its fourth output in EBX in both builds and its first two on the stack, retail's three found locals sit at E-0x2c, E-0x28 and E-0x24 while ours puts the third one in the dead found_mode argument slot at E+0x18, and the result struct (E-0x20) and the iterator base (E-0x1c) already agree, so only that third local's home and retail's EBP zero carrier are left.
// M3 lane 12 r108 (fast): `while (true)` with the found break tested on the candidate (not result) 998 (2839 B, the iterate
// block duplicated at the bottom; the listed while/for-break code, a re-measure); a top-tested `while (result.index == NONE)` 828, the iterate call in that condition 828,
// `while (!found && (entry = iterate()) != NULL)` with `found = true` 828, a do-while guarded `if (entry)` body with `while (entry
// && result.index == NONE)` 828 (all four the same code). Retail's single iterate call, `jne exit; jmp top` and the NULL exit's
// `mov ecx, [result]` come from carrying the result dword in ECX across the output stores to the 0x1dd9d0 push and the no-result
// return copy (matched 0x1dc790 carries it in EBP); ours reloads it after the stores. Diagnostics: the outputs renamed to sort last
// (same code); one or two of the three output stores dropped, no zero; all three dropped, a zero in EBX from the fifth kind on.
// Also: `found = result.index != NONE;` with `while (!found)` 828 (same code); the second request through the real 0x1ddd00 with
// a `__forceinline` redeclaration 2157 (1667 B; it inlines into 0x1ce180 too, which then differs). Retail loads the second
// request's mode once into EBP (`mov ebp, [esp + 0x10]`) and reads class/type from memory at each kind; ours reads all three
// from memory, as matched 0x1dc8c0 does for its address-taken keys.
// m3 lane 3 r227 (fast): the siblings' two-call form (755, re-measured) is retail's loop: our two iterate calls cross-jump into one
// (`jne exit; jmp call`) at 2825 bytes, and its first 95 lines differ only in homes. From the second request on, retail holds the found
// mode in EBP across the lookups and keeps `this` in EBX (the +0x34 table in found_mode's dead slot), where ours re-reads iterator_mode
// from its home per lookup and gives EBX the table, EBP `this`; matched 0x1dc8c0 re-reads its address-taken key per lookup in retail
// too, so retail's EBP copy is particular to this body. The three outputs as one record re-measured 755: the second request still
// re-reads the mode. `return result;` inside the found block as well 1012 (2839 bytes: the listed early-return form's code, a
// re-measure). New forms: on the two-call form `if (found)` as
// the post-loop test 1060 (2873), `found` declared first in the block 755 (same code); both twins' bodies as one shared forceinline
// helper (overlay bool) 828 (same code); the search as `while (result.index == NONE)` 828 (same code, the first test folds; close to
// the listed result-driven while). No other untried natural loop, return or declaration form is left on either base.
// Round 188 (m3 lane 4, fast with the twin, the siblings, 0x1dd9d0/0x1ddd00/0x2963f0/0x1dd560; aligned/masked control 321/141):
// re-measured the siblings' flag form 755 (aligned 174) and the single exit around the do-while 1040 (2857 B, aligned 125: closest
// in content; its excess is retail's EBP zero, our jumps over loop padding and `this` in EBP where retail has EBX). New: that single
// exit with the siblings' store order 1040; with no per-iteration candidate 1018 (2845 B), with both 1018; no bare block after
// the early return 828 (same code); the named lookup as a shared inline helper on the 755 form 755 (same code); the iterator by
// an aggregate initializer 826 (two points); on that, the single exit 1038, no candidate 1020 (2791 B), `named` first 994, the
// flag loop 769, the found outputs stored type, class, mode 827. Re-measured: `named` before the candidate 996.
// m3 lane 14 r82 (fast; masked = register- and esp-masked aligned rows, base 76): `result = named ? named->animation_id :
// result;` with no candidate 848 (2791 bytes, masked 96); the found mode copied into a named local before the outputs and used for
// the found_mode store and the second request 828 (identical code: the copy coalesces even across the output stores); a do-while
// on the entry with the lookup inside `if (entry)` and a found `break` 828 (identical code); the second request's graph read from
// the iterator 962 (2791 bytes, masked 101). Retail's loop is this do-while: the NULL exit reloads the result into ECX and the
// found exit already has it there (`jne join; jmp iterate`), then the index test reads memory (`cmp word [esp+0x1e], si`).
// Also r82: the requests' `false` as a `bool other = false;` local 927 (2775 bytes), in the first request only 927 (other code), in the
// second only 826 (2807, masked 75: the same code as `urgent` there); `bool urgent = true;` for both or the first request 801 (2791
// bytes, masked 83: only loop-alignment padding moves, retail's `jmp` over padding in the first request is lost; a constant-only
// local, not kept), for the second only 826, `bool const urgent` 828 (the base code), both locals in both requests 1050 (2724 bytes);
// 0x1dd9d0 after the requests 1030 (2853); the requests in reverse order 980 (diagnostics).
// M3 lane 12 r120 (fast with the file's 37 functions, 0x2963f0, 0x1dd560, 0x1236f0; control 828/828, 39 matched): slot counts
// (build/r120/slots.py) explain found_mode's dead home: the compiler gives a dead parameter home to the heaviest value that can
// live there. Retail's is the shared +0x34 table pointer with the per-pass candidate (14 references at +0x54 after the pushes; the
// three iterator outputs have 8, 8 and 7 and stay in the frame); ours is iterator_mode with 12 (one store, one address, ten
// reads), because our second request reads the mode from memory at each of its kinds, keeps the table pointer in EBX and
// loads `this` into EBP once per kind, where retail loads `this` into EBX and the mode into EBP once at the request's start
// (as both builds do for the first request). Diagnostic (reverted, changes behaviour): the second request keyed by the `mode`
// parameter 829/828: iterator_mode (3 references) then sits in the frame and the candidate and table pointer take a dead
// parameter home, as the rule predicts. Trials: 0x1dd9d0 declared `inline` (callers of an out-of-line `inline` callee assume
// the standard registers clobbered) 828 (same code); the request helper's three keys as `long const &` 828 (same code); a fresh
// `graph` and `found` local declared just ahead of the second request 828 (same code: both copies still coalesce with the
// homes). Left as before: the second request's register roles, hence the dead-home owner and the EBP zero.
// m3 lane 8 r164 (fast, base 828; twin 0x1dbc80 828 throughout): the three outputs declared ahead of the iterator 828; the
// outputs declared bare and set by one chained `= NONE` after the declarations 828; the candidate copy-initialised from
// `c_type_709360()` 828; the entry pointer declared first in the block 828; the iterator's keys stored type, class, mode 828
// (each the same code). Our iterate call passes iterator_mode at found_mode's dead home (F+0x44) with class/type/result at
// F+0/+4/+8 and the candidate at F+0xc; retail has mode/class/type/result at F+0/+4/+8/+0xc and the candidate (later the
// +0x34 table pointer) at F+0x44: one home choice shifts every frame offset after it.
// m3 lane 8 r166 (fast with the file's 37 functions, 0x1cb230, 0x1dd560, 0x2963f0, 0x1236f0, 0x1ce180; base 828, aligned 580,
// registers and offsets masked 76): the early exit as `return c_type_709360();` with the result still declared at the top 987
// (2825 B: the exit gets its own epilogue); the first request keyed by the iterator's own key fields (`iterator.mode` and so
// on, which the iterate never writes) 1016 (2839 B; matched 0x1cb230 then differs, 118); `NONE == weapon_class` 828 (same
// code). With registers and offsets masked the residue is the registers of the entry's NONE and of the argument compared with it, the output stores, the loop exit
// (`jne exit; jmp top` with the result carried in ECX to the 0x1dd9d0 push, the found test a `cmp word ptr` from memory), the
// EBP zero in both requests' fifth kind and inheritance loop (the loop's `i = 0` held in EBP as in matched 0x1ddd00) and the
// three extra epilogues; round 227's census still holds: no untried natural loop, return or declaration form is left.
// m3 lane 4 r199 (fast with the twin, 0x1dc790, 0x1dc8c0, 0x1ddb90, 0x1ddc70, 0x1ddd00, 0x1db120, 0x1dd9d0, 0x2963f0,
// 0x1dd560, 0x1236f0, 0x1ce180; control 828): the type request's lookup through the existing out-of-line 0x1db120 1640
// (2179 B: it stays a call; 0x1ddb90 122, 0x1dc8c0 806); the inherited graph through the existing out-of-line 0x1dafc0
// 1084 (2732 B; 0x1dc8c0 531); each resource loop with its own scoped counter 828 (same code); re-measured round 417's
// levels: the kinds copy calling 0x1ddb90 2978 (854 B), the outer copy calling 0x1ddc70 3335 (497 B). Retail's EBP zero is the
// inheritance loop's `i = 0` of the inlined 0x1ddd00 (whose out-of-line body keeps i in EBP and stores the offset from it):
// here it is materialised before the fifth kind and serves that kind's NULL tests and both zero stores. Round 227's census
// still holds: no other untried natural loop, return, declaration or helper form is left.
// m3 lane 12 r127 (fast, both twins, with 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddd00, 0x1ddc70, 0x1ddb90, 0x1dd560, 0x2963f0,
// 0x1236f0, 0x1ce180 and 0x1cb230; control 828): the siblings' flag loop with no per-pass candidate (`if (named) result =
// named->animation_id;`) 917 (2825 B; matched 0x1cb230 then 42); that with the early `return result;` for the block 1018
// (2791 B; 0x1cb230 42); that with this body's iterator store order 917 (0x1cb230 42); the do-while with no candidate and
// `if (named) result = ...` 1020 (2791 B); 0x1dd9d0 in its own `if (result.index != NONE)` ahead of the output stores, the
// requests after them 990 (2825 B). Retail's frame (listing): result at F+0xc, the three outputs at F+0/+4/+8, the iterator
// from F+0x10, the per-pass candidate in found_mode's dead home F+0x44 (found_mode itself lives in EBP from entry).
// P521: Optional mode/class/type scalar memcpy domains 1/2/4/3/5/6/7, then complete memmove:
// 828/828/828/828/828/828/828/1059. NOT kept: no exact native output/candidate/zero-carrier recovery; original complete body restored.
// P534: Early optional mode/class/type output-presence Boolean subsets, then complete
// byte presence: 1025/1025/1025/1046/1046/1046/1068/1068. NOT kept: candidate/output/result homes and late
// zero remain, and early presence grows the native frame/extent. Original complete body restored.
// P549: Full identifier named/result transfers through standard copy and copy_backward
// boundaries (each/both), then named/result fill: 989/976/992/989/976/992/922/928.
// NOT kept: native extent returns but candidate/output homes and EBP zero remain;
// original complete body, constructors and header set restored.
// MiniMax I (11-17): no new form, no lower score.
// M3 lane 16 r129 (fast with the twin 0x1dbc80; control 828): the first request's graph read from `iterator.graph` 1030
// (2791 B); `result = named ? named->animation_id : animation_id;` with the per-pass candidate kept 951 (first
// difference +0x2). Same code as the control: a `graph` pointer local for `this` at every use; the entry pointer
// declared at the iterate call inside the loop. Re-measured: the early `return c_type_709360();` with the result in
// the block 988 (2825 B, as listed). Retail returns through separate epilogues (early NONE class, no result, loop end)
// and loads the second request's mode into EBP once where ours reads iterator_mode's home at each kind.
// DH397: Resolved mode/class/type stored in expired iterator key fields, seven subsets at the second request, then all three before the first 828/828/828/828/828/828/828/828.
// NOT kept: All eight forms tie at 828. Reusing the iterator keys does not recover the class and NONE registers, the identifier and resolved-output homes, or the later persistent zero. The original body is restored.
// Fieldwise named identifier 922; fieldwise result publication 979; both 988; aggregate iterator with
// fieldwise result 979, with fieldwise input 920; candidate index at latch 932, with fieldwise result
// 996, with fieldwise named input 995. Result and iterator output homes remain, including the dead
// argument slot used for an output.
// Round 462 resolved mode/class/type captured on the successful attempt 1039/1039/1039,
// mode-class/mode-type/class-type 1056/1056/1056, all three 1075, with entry declared
// in the loop condition 1075. NOT kept: the independent values grow the frame to
// 0x30/0x34/0x38 and the body beyond retail. Original complete body restored.
// Resolved mode/class/type copied after search for both optional publication
// and resource requests, all seven subsets 828 each. All three after closing the
// iterator scope 828. The iterator-output and candidate homes still differ,
// and the inheritance loop still lacks a persistent zero.
// M3 lane 16 r133 (fast with the twin 0x1dbc80, 0x1dc790 and 0x1dc8c0, siblings matched throughout; control 828): the
// result copy-initialised from `c_type_709360()` 828 (same code); the entry pointer declared ahead of the three outputs 828
// (same code); the per-pass candidate's address taken (diagnostic) 828 (same code: it still does not take found_mode's dead
// home); re-measured the early `return c_type_709360();` ahead of the result 988 (listed); weapon_class read through a
// trivial forceinline accessor in the NONE test 828 (diagnostic, same code); the iterator stored mode, step, entries,
// type, class, graph 828 (code moves, same count). The first difference is the scratch pair at entry: retail loads
// weapon_class into EDX and NONE into ECX, ours the reverse, so retail materialises NONE again for the outputs.
// M3 lane 8 r184 (fast over the file's 38 markers; control 828, 0x1dbc80 828, the rest matched): an `inheritance_count > 0`
// guard around graph_resources_request's inheritance loop 828 (0x1dc8c0 lost, 542); graph_type_resources_request's loops each
// with their own `for (long i = 0; ...)` 828 (same code); the inheritance index set by `i = 0;` after the kinds request 828
// (same code); the iterator set up graph, step, entries, then mode/class/type 828 (same code); the three outputs set by one
// chained assignment before the iterator setup 828 (same code). Body unchanged.
// MiniMax G (11-18): score 828 (was 828): no new form, no lower score. The frame agrees at 0x2c and the first difference
// is still the NONE compare: retail keeps the compared argument in EDX and the computed -1 in ECX and this build
// does the reverse, so retail materialises NONE again for the outputs; retail's result sits at F+0xc where ours sits at
// F+0x08. The output homes do not follow the caller's declaration order (the six orders all compile alike) nor the
// callee's write order, and every form the earlier rounds list still measures 828.
// MiniMax B (11-18): score 828 (was 828): no new form, no lower score. Read from the listing again: retail keeps the
// result at F+0xc, the three resolved outputs at F+0/+4/+8, the iterator from F+0x10 and the per-pass candidate in
// found_mode's dead home F+0x44, so the output homes do not follow the caller's declaration order (the six orders all
// compile alike) nor the callee's write order (graph_weapon_type_iterate, in src/unknown_2963f0.cpp, writes mode, class
// and type in that order); the first difference is still the NONE compare, where retail keeps the compared argument in
// EDX and the computed -1 in ECX and ours the reverse.
// M3 lane 11 r121 (fast, both twins measured alike, 0x1dc790/0x1dc8c0 matched each time; control 828): the second request's
// mode through a `long const &` bound to the found mode 828 (same code); the found mode copied into a named local before the
// output stores, used for the store and the second request 828 (same code: the copy coalesces); the second request's mode as
// `found_mode ? *found_mode : iterator_mode` 819 at 2825 B (diagnostic, not kept: a re-read that only steers; the copy is then
// a separate value, but it takes EBX with its own spill slot and the frame grows to 0x30); the second request's graph from
// `iterator.graph` 962 (2791 B); the search as `while ((entry = iterate(...)) != NULL)` with a break on a found id 998 (2839 B).
// Outer request mode, class, type, mode/class, mode/type, and class/type by reference: 828 each.
// Per-graph mode or class/type by reference: 828 each. The resolved mode still reloads and the
// result and candidate homes differ.
// Lane 13 r112 (fast, control 828, aligned 580, registers masked 74): the search, outputs and requests in one
// `while (true)` whose found pass ends in `return result;` 828 (same code); the outputs and requests inside the found
// pass with their own `return` and the outputs repeated after the loop 1024 (2887 B); a named copy of the result taken
// after the loop for the 0x1dd9d0 argument 828, for the test and the argument 828 (same code); 0x1dd9d0 and the
// requests under two separate result tests 828 (same code); a `return result;` closing the found block 1012 (2839 B,
// the listed early-return code). Re-measured: the siblings' flag loop 755 (2825 B, aligned 297, registers masked 55:
// only the EBP zero, the second request's `this`/mode registers and the pads they move are left; match-only as before).
// Diagnostics, restored: the second request keyed by the `mode` parameter 829 (aligned 588), on the siblings' form 758;
// the inheritance loop's kinds keyed by a constant mode 707 (no EBP zero: the first request's mode staying live is not
// what keeps EBP from the zero). Read from retail: the zero starts at the fifth kind's first test and not at the fourth
// kind's later tests, which stay `test` although EBP is already free there, and it ends at the inheritance loop's two
// stores; retail's inheritance loop tops (0x1db4c3, 0x1db9b3) carry no alignment pad where ours pads them (the pad
// before the count load is the removed second resource loop's label in both builds). On the siblings' form our second
// request makes its own zero in ECX for the count test and the two stores only.
// More diagnostics (r112, restored): one extra dword zero store beside the inheritance counter's `i = 0` (same block
// as the count test) gives retail's `xor ebp, ebp` at the first request's fifth kind with its four `cmp reg, ebp`
// tests and the counter store from EBP, 801 (aligned 510; the stride store after the branch stays an immediate); two
// extra stores the same; on the siblings' form that store gives only a scratch zero, 758. So our build forms the zero
// when two zero stores share the count-test block, and retail forms it from the counter store before the zero-trip
// branch and the stride store after it. Retail's zero-trip `jle` of the first inheritance loop lands behind the
// `mov ebx, [this]` reload (0x1db757): `this` stays in EBX from the first request's root kinds into the second's, with
// a reload only on the loop's exit; ours ends that EBX range at the loop and gives `this` EBP in the second request
// (the +0x34 table pointer takes EBX from its second kind), also when the second request is keyed by the `mode`
// parameter (829), so the found mode being address-taken is not what keeps it out of EBP.
// M3 lane 8 r194 (fast, both twins, with 0x1dc790, 0x1dc8c0 and 0x2963f0, all MATCH; control 828): on the 755 form (the
// siblings' `if (weapon_class != NONE)` block, iterator store order and found-flag loop, re-measured 755; with the early return
// kept 995): the result set only in the found arm 1043 (2859 B); the found test on the candidate with the result copied every
// pass 755 (same code); the flag assigned directly (`found = result.index != NONE; if (!found)` re-iterate) 990 (2841 B); the
// entry pointer declared at its first iterate call 755 (same code); diagnostic, the second request's mode as
// `found_mode ? *found_mode : iterator_mode` 816 (2841 B). Body unchanged.
// The class and NONE registers are exchanged. A resolved output takes the candidate's argument home. resolved
// default paired with the mode key 828, class key 828, mode/class keys 828, type key 828, mode/type keys 828,
// class/type keys 828, all keys 828, all paired defaults declared at their keys 828. NOT kept: All eight
// initializer pairings tie at 828 and leave the same early register allocation, shifted stack homes and missing
// later EBP zero.
// M3 lane 6 r200 (fast, both twins at once, control 828/828): the three iterator outputs declared `register` 828 (same
// score); the outputs as dword with long-pointer casts at the iterate call 828 (the NONE constant is still shared by the
// compare, the result and the outputs, where retail makes a second NONE for the outputs); the per-pass candidate declared
// ahead of the do-while, reset at each pass and the loop tested on it 932 (2825 B, frame 0x30); the found outputs stored
// type, class, mode 829; the three outputs declared after the iterator's stores 826 (two points, a declaration move: not
// kept). Retail's post-loop test reads the result's index as a word from memory (`cmp word ptr [esp + 0x1e], si`) and
// pushes the result from ECX; ours loads the dword, shifts and reloads it for the push.
// M3 lane 7 r186 (fast with the twin, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddd00, 0x1ddc70, 0x1ddb90, 0x1dd560, 0x2963f0, 0x1236f0,
// 0x1ce180, 0x1cb230; control 828, aligned/masked 580/76): the siblings' loop (first iterate ahead of `while (!found && entry)`,
// `found = true` or re-iterate in the else arm) with the early return kept 995 (2825 B; the weapon_class argument now
// in EDX and the NONE in ECX as retail, first difference +0x1c); on it the lookup through an inline helper returning the
// id 995 (same code); a copy of the
// found mode taken after the search for the found_mode store and the second request 995 (same code: the copy folds, so the
// calls are known not to write the found mode and its per-kind reads are an allocation choice); the iterator stored graph,
// step, entries, then keys (retail's store order) 995 (575/93); diagnostic, the three output stores dropped 1032 (2791 B:
// LTCG then drops the output parameters). Reading: in the second request ours gives EBX/EBP to the shared mode-table temp and
// `this` (reloaded per kind) and reads the found mode from memory; retail gives them to `this` (once) and the found mode, and
// leaves the table temp spilled in found_mode's dead home.
// M3 lane 2 r111 (fast with the twin, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1dd560, 0x2963f0 and 0x1236f0, all but the twin
// matched; control 828, aligned 321, masked 47): the iterator stored in the siblings' order re-measured 828 (aligned 319).
// Diagnostics, removed: the found-mode output's address stored to a global 979 at 2825 B (masked 53: the candidate takes
// found_weapon_class's dead home and EBP holds found_weapon_class); the mode argument's address stored to a global 1008
// (2839 B), both 1011, the mode's with the siblings' store order 1008. Reading of retail's loop (0x1db1d3-0x1db22a): the
// whole 4-byte result stays in ECX from the found exit across the three output stores to the push for 0x1dd9d0, with a
// one-instruction block at 0x1db226 loading it on the exhausted exit, and only the index test reads the word from memory;
// ours reloads the result after the output stores. In the first request retail frees EBP after the fourth kind request,
// zeroes it for the fifth and reloads the mode from its argument home for the inheritance loop, so each inlined call
// keeps its own copy of the mode where ours keeps the argument in EBP throughout.
// M3 lane 15 r114 (fast over the file's 38 markers and 0x2963f0; control 828/828, the rest matched): on the siblings'
// found-flag form (re-measured 755 at 2825 B, match-only): the iterator's mode read through `long const *mode_reference =
// &mode` (0x1dc8c0's form) 755, the first request's mode through it instead 755 (same code: the reference folds here); the
// request helper's inheritance index scoped in its `for` 755, a named inherited-graph pointer in that loop 755 (same code),
// the loop as a `while` with `i++` 824 (0x1dbc80 1011, 0x1dc8c0 474). In the 755 listing retail makes `xor ebp, ebp` at the
// first request's fifth kind (mode's EBP is dead there in both builds; its next read is a reload), with four `cmp reg, ebp`
// tests and the inheritance counter and offset stores from EBP; ours keeps `test` and two immediate stores and pads a `jmp`
// into the loop.
// M3 lane 5 r213 (fast with the twin 0x1dbc80, 0x1dc790, 0x1dc8c0 and 0x1dd9d0; control 828, aligned 314, registers and
// offsets masked 76): the per-pass candidate renamed (three names sorting before, between and after the outputs and the
// result), the result renamed, the outputs renamed two ways: 828 each (same code; name order sets no home here); the
// outputs declared together and set by one chained assignment 828 (same code); the early return as one guarded block
// (`if (weapon_class != NONE) { ... } return result;`) 1040 at 2857 B (aligned 125, masked 74: most homes after the
// search then agree with retail's, but the exit code grows; not kept, a rise).
// Conditional packed candidate 978, with positive iterator guard 978, condition-scoped entry 1031, cursor loop
// 1044, chained defaults after iterator setup 826, with conditional candidate 978, guarded single return
// 1043, no-result return after the optional outputs 1028.
// NOT kept: the late chained defaults gain two without changing the entry difference. The conditional
// candidates enlarge the frame. Identifier and output homes and the later zero carrier remain.
// M3 lane 15 r117 (fast with the twin 0x1dbc80, 0x1dc790, 0x1dc8c0, 0x1dd9d0 and 0x2963f0; control 828, the rest
// matched each time): the `named` pointer declared with the entry pointer ahead of the do-while 828; `NONE ==
// result.index` in both tests 828; the iterator's two entry pointers cleared by one chained `= NULL` 828; `if (named !=
// NULL)` without braces 828 (all the same code); no per-pass candidate, `result = named ? named->animation_id :
// c_type_709360();` 978.
// Default result index or graph word for the class rejection 828 each, also supplying the three output
// defaults 828 each, and result index first in the comparison 828. Candidate published in the for step
// with reset at lookup 932, reset on a missing name 998, and a persistent empty identifier for the
// selection and latch 978. NOT kept: the for forms reach retail length with a larger frame. The class,
// resolved outputs and candidate still have different homes.
// r924 (stand-in image): 812 (was 828): the search runs inside `if (weapon_class != NONE) { ... return result; }`
// with the final `return result;` kept for the NONE path (size 2825 = retail's); a plain nested block without the inner
// return is 1040.
// M3 lane 15 r120 (fast, 812 base): the post-loop index test through a const reference to the result 812 (same code);
// the iterator stored graph, step, entries, then mode/class/type (the siblings' order) 812 (stores move, registers
// stay); the no-result case as an early `return result;` in the block 1011 (2837 B); the weapon_class NONE test as an
// early return with the search in a bare block 828 (2807 B); `return result;` closing the found block instead of the
// search block 813 (2827 B, all four registers pushed at entry). In the second request retail keeps `this` in EBX and
// the found mode in EBP with the +0x34 table temp in found_mode's dead home; ours keeps the table temp in EBX, `this`
// in EBP (reloaded per kind) and the found mode in that home: the two homes swap as one choice.
// M3 lane 13 r134 (fast with the twin, 0x1dc790 and 0x1dc8c0, siblings MATCH unless noted; control 812, aligned 578,
// masked 74): the five-kinds helper assigning the wildcard to its own mode parameter ahead of the fifth request 812
// (same code); the second request's graph read from `iterator.graph` re-measured 948 (2805 B, aligned 608: the graph
// is then held in EBP for the whole request, the mode table recomputed into EBX, the mode read from memory); the
// siblings' flag loop re-measured 755 (aligned 297, masked 57). Diagnostics, removed: the second request keyed by the
// `mode` parameter 813 (it still reads the mode from its home at each kind); the two requests in reverse order 975
// (whichever request runs first gets retail's roles, the graph in EBX and its mode loaded once into EBP even when that
// mode is the address-taken iterator output; the second never does); one extra use of the graph pointer between the
// requests (a second call to 0x1dd9d0 806, aligned 141; a store of the pointer to a scratch global 807, aligned 115,
// masked 60; a read of its inheritance count 807, aligned 126): the second request then holds the graph and the found
// mode in callee-saved registers from its first kind, the candidate and the mode table take found_mode's dead home,
// both loops' counters take dead parameter homes and the result moves to retail's frame offset. Left on that form: the
// graph and the mode take EBP and EBX where retail has EBX and EBP (retail keeps the graph in EBX across the first
// loop's zero-trip edge and reloads it only on the loop's exit path), the first request's zero register, the entry
// pair, the loop exit and the epilogues. The same store on the siblings' flag loop 771 (2841 B, aligned 528, masked
// 41: the mode table then takes EBX and the graph EBP). The mode parameter's address escaping to a global 1027 (frame
// 0x30). Compiler-setting diagnostic (one, not kept): the file's /Ob1 dropped with both requests as real calls to
// 0x1ddd00 812, the same code (the linker expands all three levels; 0x1dd630, 0x1ddaf0 and 0x1dacb0 then differ), so
// the helper copies are not the cause. Reading: our second request never loads the graph at its start because nothing
// there uses it (the first has the 0x1dd9d0 call); no statement was found that does so without code.
// Selected-ID predicate as urgency for the requested, resolved or both key sets 1011/1011/1011. Missing-ID
// predicate as secondary flag 990/1012/990. The same predicates held through the optional outputs and both
// requests 1011/990. NOT kept: the 0x2c frame still exchanges class/NONE registers and gives the candidate and
// iterator outputs different homes. All request forms move away from retail length.
// Separate optional-output destination bindings in their publication conditions, all seven subsets and a
// const-pointer binding for all three, 812 each. The candidate and the resolved-mode home still differ.
// M3 lane 6 r225 (H2M_FAST with the twin 0x1dbc80, 0x1dc790 and 0x1dc8c0, siblings MATCH unless noted; control 812,
// aligned 578, masked 74): the three output stores moved after the found block 1037 (2846 B, diagnostic); the per-pass
// candidate declared at the top of the do-while body 980 (2837 B); no candidate, the result reset with `result =
// c_type_709360();` and set under `if (named)` 1008 (2837 B); a redundant `if (0 < graph->inheritance_count)` guard around
// the request helper's inheritance loop 823 (2805 B, both twins; 0x1dc8c0 2); the entry pointer declared at its iterate
// call in the loop body 812 (same code). Reading: ours gives found_mode's dead home to iterator_mode and keeps the candidate
// at F+0xc, retail gives that home to the candidate and keeps iterator_mode at F+0; retail also carries the loop's result
// in ECX past the output stores (its NULL exit reloads it, hence its `jne exit; jmp top` loop tail).
// M3 lane 7 r210 (h2m fast with the twin, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH each run; control 812, the
// same forms applied to both twins with the same counts): `NONE != weapon_class` 812 (same code); the iterator set by one
// aggregate initializer at its declaration 810 (two points, not kept: retail stores the three output defaults from a fresh
// `or eax, -1` after loading the iterator's mode, ours reuses the compare's NONE); that with the output defaults chained
// after it 810 (same code); the candidate folded into `result = named ? named->animation_id : animation_id;` 934; the
// first request fed the iterator's own three key fields 943 (2839 B); the candidate declared after the lookup
// 1011 (2837 B). Body unchanged.
// Separate optional-output destination bindings in their publication conditions, all seven subsets and a
// const-pointer binding for all three, 812 each. The candidate and the resolved-mode home still differ.
// M3 lane 2 r135 (H2M_FAST with the twin, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH unless noted; control 812; each
// form applied to both twins with the same counts): the second request's three keys bound by `long const &` locals 812
// (same code: the references coalesce with the outputs' homes); the first request handed `iterator.graph` in place of
// `this` 1016 (2805 B); the 0x1dd9d0 call handed `iterator.graph` 983 (2837 B); the found block tested on the entry pointer
// (`if (weapon_type_entry)`) 960 (2825 B: the first difference moves from +0x4 to +0x1c, the entry's class/NONE pair then
// retail's, but the frame homes move away; retail tests the result after the loop); the do-while test as `NONE ==
// result.index` 812 (same code). Body unchanged.
// M3 lane 3 r294 (h2m fast, both twins together with 0x1dc790/0x1dc8c0/0x1dd9d0, all MATCH; control 812 each): 0x1dd9d0
// and both requests called on the iterator's graph field 958; the inner `return result;` dropped (one return) 1040 (2857 B);
// the three outputs declared bare and set to NONE after the iterator's fields 810 (two points, a store order, not kept);
// on that the iterator's fields in the siblings' order 812, the outputs set type, class, mode 810, by one chained
// assignment 810; the second request's graph through a const reference to a copy of `this` 812 (same code); the result
// bound by a const reference for the 0x1dd9d0 call 812 (same code).
// M3 lane 11 r153 (H2M_FAST with 0x1dc790 and 0x1dc8c0, both MATCH; control 812; the record forms re-measured on the twin
// 0x1dbc80 with the same counts): the siblings' found-flag loop re-measured 755 (aligned 297); lane 9's record (the three
// outputs and the id as one local) on it re-measured 732 (aligned 84, match-only). On the record: `bool found` declared at
// the block top 732 (same code); the post-loop block tested on `found` 1065 (2873 B); the loop test as `entry && !found`
// 1104 (2905 B); the id as the record's first member 746 (aligned 286); diagnostic, the three output stores disabled 973
// (2831 B: LTCG then drops the output parameters). Read from matched 0x1dc8c0 (its request inside the loop): its fifth kind
// keeps `test` and its inheritance setup takes a scratch `xor ecx, ecx` across the zero-trip `jle`, as our second request
// does; only the twins' retail promotes the zero to EBP from the fifth kind's first test. Body unchanged.
// M3 lane 5 r235 (h2m fast with 0x1dc790, 0x1dc8c0 and 0x1dd9d0, all MATCH each time; control 812): the lookup declared
// ahead of the per-pass candidate re-measured 1011 (2837 B); the candidate declared once ahead of the do-while and reset each
// pass with `animation_id = c_type_709360();` 947 (2837 B), with the loop tested on the candidate's index 947 (same code);
// the result copied member by member from the candidate 963 (2825 B); the three output stores in reverse order (the type
// first, the mode last) 813. Body unchanged.
// M3 lane 6 r234 (h2m fast; control 812): the do-while as a label before the iterate call and a `goto` back when the
// result is NONE 812 (identical listing: the same flow graph, so the do-while's `je` back edge is not a source choice
// between these two); the first iterate ahead of `while (weapon_type_entry)` with `break` on a found result and the
// next iterate at the bottom, no flag, 1022 (2853 B: the two calls stay apart, the loop is rotated like `for (;;)`);
// the entry pointer declared at the iterate call inside the do-while 812 (same code); `while (result.index == NONE &&
// (weapon_type_entry = iterate(...)) != NULL)` 812 (same code); the request helper's inheritance loop under a redundant
// `if (0 < graph->inheritance_count)` 823 (2805 B; it costs matched 0x1dc8c0 two, so it is out); diagnostic, `for
// (;;)` with both breaks under a favour-size pragma 2035 (1794 B, nothing inlines). Retail's `jne 0x1db22a; jmp
// 0x1db1d3` is `for (;;)`'s graph without the header copy our build makes at the latch. Body unchanged.
// M3 lane 3 r303 (h2m fast with the twin 0x1dbc80, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH unless noted; control 812,
// aligned 578): the three request helpers as member functions of the graph type, called on the caller's own object, 812
// (same code); the body's locals renamed (the candidate as a, zz_candidate, candidate, one more spelling; the mode output as a_mode,
// zz_mode, z_mode, resolved_mode, found_mode_value; result and named renamed) 812 each (same code: same-size homes do not
// follow names here); the outputs, 0x1dd9d0 and both requests in the loop's found pass with its own return and the outputs
// repeated on the not-found exit 1075 (2884 B, no zero register); on the single-return form (1040 re-measured, aligned 153)
// a single-iterate found flag 1040 (same code) and `for (;;)` with both breaks 1049 (aligned 150). Diagnostics, removed:
// only the first request kept 2221 (1557 B) and only the second 2285 (1543 B) both use `test` and two immediate counter
// stores (no zero register although EBP is free at the fifth kind; the kept body's second request, with EBX and EBP busy,
// makes a scratch zero in ECX for the count test and both stores); one extra zero store beside the inheritance counter's
// initialiser (a local 783, a file global 784; 0x1dc8c0 lost) gives retail's `xor ebp, ebp` from the fifth kind's first test
// with its five compares and the counter store, but the stride store behind the zero-trip branch stays an immediate; the
// extra store in the loop's preheader instead 812 (a scratch zero for that block only). Read from matched 0x1dc790's retail:
// with its flag loop the result's dword stays in a register and the test after the outputs is `cmp word [result + 2]`, as
// in the twins' retail; this body's do-while tests a reloaded dword shifted right. Retail's frame is the three outputs,
// the result and the iterator in that order with every other value in a dead parameter home; ours differs only by the mode
// output taking found_mode's home, which follows the second request's registers (retail: `this` in EBX reloaded once at
// the first loop's exit, the mode copied once into EBP, the +0x34 table pointer left in its home). Body unchanged.
// M3 lane 8 r233 (h2m fast with 0x1dc790, 0x1dc8c0 and 0x1dd9d0, all MATCH; control 812). Allocator reading: the found
// mode (11 home references) takes found_mode's dead home because the second request gives EBX to the shared mode-table
// temp and EBP to `this`, and the found mode's piece over the root kinds ranks below both and stays in memory; the entry
// ECX/EDX pair is the class (priority 30) colouring before the NONE constant (27), whose piece also covers the three
// output defaults (a forced class-in-EDX pick alone gives 958). Forms: the outputs declared ahead of the iterator with
// the iterator stored graph, step, entries, then keys (retail's store order) 812 (both twins); that on the siblings'
// found-flag loop with the inner return kept 994 (2837 B), without it 755 (match-only, as listed); the iterator declared
// at the top of the function 812 (both twins); on the 755 form the first request keyed by the iterator's own key fields
// 1020 (2875 B). Body unchanged.
// Class/NONE allocation, iterator output homes and second-request mode and graph registers still differ.
// Early disabled-request return in the per-type, per-kind, inheritance helper or any combination;
// early missing-type return in the per-type helper: 812 each.
// NOT kept: the inlined code keeps the original mode-table and mode lifetimes.
// M3 lane 12 r185 (h2m fast with the twin, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH unless noted; control 812;
// body unchanged; each form measured on both twins with the same counts). The three optional outputs stored through one
// inline setter 812 (same code); that on the siblings' flag loop with the outputs and the result as one record 732 (same
// code); 0x1dd9d0 and both requests through one shared inline helper 3541 (294 B: it stays a call), the helper forced
// inline 812 (same code); on the 732 form the per-pass candidate assigned and read through a pointer local 732, the
// lookup through an inline helper with an out-pointer 732 (same code each). Diagnostics on the 732 form, removed at
// once: one extra zero store beside the inheritance counter 735 (a scratch zero for that block only; 0x1dc8c0 lost,
// 231); the candidate in a one-element array 732 (same code); the candidate and the named pointer as one per-pass
// record 778; the candidate's address handed to an undefined function 1011 (2857 B). Allocator reading on the 732 form
// (337 of 352 register webs then sit where retail has them): the zero constant is one value for the whole function, cut
// into pieces wherever no register is left for it; a piece is worth a register only when its memory stores of zero
// outnumber its one set-up, and compares against it count nothing. Retail's EBP zero is the piece from the fifth
// kind's first test to the two counter stores (two stores, one set-up). With only the second request compiled that
// piece exists here too: the zero's piece is cut after the output stores, restarts at the first kind with EBP free,
// loses kinds one to four to the mode and keeps the rest. With both requests the zero's piece runs unbroken from the
// search loop, where the found-mode pointer holds EBP, so it only ever has ESI (free until the NONE constant is
// coloured, which happens last), and the first kind's list pointer then takes that: the piece is cut down to the
// counter store's block alone (one store, one set-up, not worth a register). Without the zero in EBP the graph
// pointer's second-request piece runs on through the second inheritance loop with EBP free, ranks below the
// mode-table address (-313 against -74) and loses EBX to it. One cause is left on the 732 form: what takes ESI between
// the search loop and the first request early enough to cut the zero's piece there.
// The entry class/NONE registers and candidate and resolved-mode homes still differ.
// Direct or copy construction of a read-only found candidate, with present first, miss
// first, miss continuation or a condition-scoped lookup: 991 each. NOT kept: splitting
// construction by lookup result adds a frame word and grows to 2837/2825 bytes.
// M3 lane 8 r237 (h2m fast with 0x1dc8c0, MATCH; control 812). Frame packer reading: the dead found_mode home goes to the
// first 4-byte object in packing order that fits; ours packs the found mode first (11 memory references, eight of them
// the second request's per-kind reads), retail packs the first request's +0x34 table temp there (one store, nine reads)
// with the per-pass candidate beside it, so the found mode keeps its own cell; the homes follow from the second
// request's registers. Forms on the found-flag loop with the three outputs and the id as one record (grouping, match-only):
// the id set to the default ahead of the weapon_class NONE test and the outputs' defaults after it 1024 (2840 B); the id left to the
// record's default construction 742 (2825 B, first difference +0x43, the iterator's zero stores); that with the
// iterator stored graph, step, entries, then keys 732 (first difference +0x2d1, the first request's fifth-kind zero);
// on the 742 form the candidate dropped (the id reset each pass, then set from the named entry) 1028 (2856 B); on the
// 732 form the id assigned by a ternary on the named entry 1032 (2859 B). Body unchanged.
// M3 lane GB r4 (fast with 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddb90, 0x1ddc70, 0x1ddd00, 0x1dd560, 0x2963f0, 0x1cb230 and
// 0x1cc3f0, all 10 MATCH unless noted; control 812, al 453; 30 trials): s_graph_weapon_type_iterator constructor with
// initializer list 810 (al 455; under bar), body assignments 812, inline `iterator.next(...)` member 810; inline member
// `s_graph_weapon_type::named_animation_get(set)` 812 (same code), on siblings' loop 755, with ctor 769, with inner
// return 994; `c_type_709360::is_valid()` 812; dropping inner `if (urgent || other)` from graph_kinds_resources_request
// 812; helper wrapping both requests 1252 (2573 B; loses 0x1cb230/0x1cc3f0); named `inherited` pointer in inheritance
// loop 812. New non-grouping lead (saved build/gb4/1db170-early-no-result-750.cpp; NOT kept: siblings' found-flag /
// repeating-guard loop is match-only): `if (result.index == NONE) return result;` inside `if (weapon_class != NONE)`
// with one trailing `return result;` scores 750 at 2825 B (al 221, direct lookup or member or `while (result.index ==
// NONE && entry)` all 750, old iterator store order 754) and recovers all five retail homes (+0x10/+0x14/+0x18 outputs,
// +0x1c result, candidate+table at +0x54, both inheritance counters/offsets in dead argument slots) plus retail's second-
// request EBP=iterator_mode / EBX=this roles without aggregate grouping (228 consecutive matching lines, 39-266), because
// sharing the epilogue pushes EBX at entry so `this` keeps EBX; adding an inner return restores shrink-wrapping and
// loses those homes (772, 2805 B, +0x1c), early class return 1008, `return c_type_709360()` 1020. Flag-free loops with
// that single-trailing-return early-no-result exit recover the same homes and second-request roles but shift at the loop
// tail: do-while 1016 (al 328, member 1015 al 326, early class 1012, found-return 1011), `while (result.index == NONE &&
// (entry = iterate(...)) != NULL)` 1015 (al 326; with `if (result.index != NONE)` 1040), `while (entry)`/`for` with break
// 1056 (2-ret 1052), `while (entry && (result = ...).index == NONE)` 1056 (if-found 1-ret 1049, 2-ret 1022). Body unchanged.
// M3 lane 8 r237 (h2m fast with 0x1dc8c0, MATCH; control 812). Frame packer reading: the dead found_mode home goes to the
// first 4-byte object in packing order that fits; ours packs the found mode first (11 memory references, eight of them
// the second request's per-kind reads), retail packs the first request's +0x34 table temp there (one store, nine reads)
// with the per-pass candidate beside it, so the found mode keeps its own cell; the homes follow from the second
// request's registers. Forms on the found-flag loop with the three outputs and the id as one record (grouping, match-only):
// the id set to the default ahead of the weapon_class NONE test and the outputs' defaults after it 1024 (2840 B); the id left to the
// record's default construction 742 (2825 B, first difference +0x43, the iterator's zero stores); that with the
// iterator stored graph, step, entries, then keys 732 (first difference +0x2d1, the first request's fifth-kind zero);
// on the 742 form the candidate dropped (the id reset each pass, then set from the named entry) 1028 (2856 B); on the
// 732 form the id assigned by a ternary on the named entry 1032 (2859 B). Body unchanged.
// Continue from the candidate or returned index, by assignment or explicit
// branches: 1005/1016/1011/812 in both do and while forms. NOT kept: the only
// retail-length form ties, and the class/NONE and resolved-mode homes remain.
// Persistent candidate copied to result at the join, reset before lookup, on miss,
// by whole-id selection, or by graph-word reset on miss: 923/1036/1012/994 with
// candidate test, 1055/1071/1060/1031 with iterator test. NOT kept: frame grows
// to 0x30/0x34, the score rises, and five forms disturb callers.
// M3 lane GB r7 (fast with 0x1dbc80, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddb90, 0x1ddc70, 0x1ddd00, 0x1dd560, 0x2963f0,
// 0x1cb230 and 0x1cc3f0, all 10 peers MATCH unless noted; control 812, al=578; 24 trials on both twins; body unchanged):
// `long const *mode_reference = &mode;` (0x1dc8c0's form) 812, with 0x1dc8c0's iterator store order 812 (al=571), with
// two-caller inline `graph_named_entry_find` 812 (al=571); flag-free `while (entry)`/`for` with `break` and early
// no-result return 1056 (2871 B, al=134), single exit 1049 (2873 B), early weapon_class+no-result returns 998 (2839 B),
// `while ((entry = iterate(...)) != NULL)` with `graph_named_entry_find` and single exit 1049 (2873 B). On GB4's 750
// lead (al=83): `mode_reference`, `graph_named_entry_find`, and `bool searching = true` all 750 (same code). On lane 12
// r185's grouped 732 lead (+0x2d1, al=84): `mode_reference`, `animation_id.index != NONE`, `bool searching = true`,
// `long found = NONE`, `s_graph_tag *self = this`, `graph_named_entry_find`, and `out.id.index != NONE` as `urgent` all
// 732 (+0x2d1, al=84: the iterator's three zero stores still bridge into both requests' inheritance counters); `out.m/c/t`
// after iterator setup 749 (+0x29, al=95); combining 732 with `if (out.id.index == NONE) return out.id;` 750 (al=83);
// flag-free break/do-while/`while (out.id.index == NONE && entry)` on 732 1075/1034/1097; `if (graph->inheritance_count
// > 0)` in `graph_resources_request` 1012 (loses 0x1dc8c0 and 0x1ddd00).
// Resolved mode seeded from the requested mode, used to seed the iterator key, or copied from
// the iterator at its mode, final key, or final field: 814 each. Aggregate iterator with request
// seed, resolved seed, or seeded mode key: 812/812/814. Candidate and mode homes persist.
// Attempt index seeded from the unresolved result before lookup, after it or
// on a miss. Copy the unresolved id and clear its graph word at those three
// points. Compare the carried unresolved word at the latch with default or
// copied candidate: 973/978/1005/945/1003/918/988/927. NOT kept: all raise the score, and
// the latch forms grow the frame to 0x30. Class/NONE and candidate homes remain.
// Per-attempt default pointer by selection or redirection after or before lookup
// 934/976/975; shared default pointer selection or redirection 962/971; shared
// default by value selection, on miss or before a hit replacement 962/930/939.
// NOT kept: most forms grow the frame to 0x30. The default-first assignment
// restores the initial class register but grows the body. All disturb callers.
// M3 lane 7 r230 (h2m fast, both twins together with 0x1dc790, 0x1dc8c0 and 0x1dd9d0, all MATCH; control 812 each): the
// per-pass candidate declared after the lookup pointer 812; the lookup pointer declared once beside the entry pointer
// 812; the entry pointer declared ahead of the iterator and the outputs 812; the lookup pointer declared in the `if`
// condition 812 (same code each); the three output stores after 0x1dd9d0 and both requests 1037 (2846 B). A
// forced-ranking search (diagnostic, 16 decisions) found no single decision below 812. Body unchanged.
// AO r5 (fast, both twins with 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddb90, 0x1ddc70, 0x1ddd00, 0x2963f0, all MATCH): the result
// value-initialised 812; the per-pass candidate value-initialised 812 or copy-initialised from the result 987; the iterator
// stored graph/step/entries then keys on the do-while 812; the outputs declared after the entry pointer 812; the iterator
// declared after the outputs 812; the entry pointer declared at its iterate call 812 (same code each); one `return result;`
// after the block 1040 (2857 B).
// M3 lane 4 r266 (H2M_FAST, both twins with 0x1dc790, 0x1dc8c0, 0x1dd9d0 and 0x2963f0, MATCH unless noted; control 812
// each). Read from the frame packer: iterator_mode has 11 references (the two inlined requests read it at each use), so it
// is packed first and takes found_mode's dead argument home; the candidate (5) gets a frame cell. Retail's layout (mode,
// class, type outputs at F+0/+4/+8, result F+0xc, candidate in found_mode's home) needs the mode output lighter than the
// candidate. Lane 7 r146's capture of found_mode inside the iterate callee (its ANY_NAME store through the pointer's own
// address, a match-only form in that matched callee) re-measured 804 on both twins (2825 B): iterator_mode then has 4
// references, a copy of it carries the request's uses, but EBP takes found_weapon_class (retail: found_mode) and the
// candidate shares found_weapon_class's dead home; the outputs pack class, type, result, mode. The same capture of
// mode+class 830 (2853 B; 0x1dc8c0 56), mode+type 1009 (2806 B; 0x2963f0 106, 0x1dc790 93), all three 1043 (2854 B);
// the mode capture with the outputs declared type, class, mode 804, that order alone 812 (same code each). Body unchanged.
// M3 lane 5 r253 (fast screen with 0x2963f0, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, all MATCH; control 812 each). Read from
// the register allocator: the second request's mode reads form one candidate over the direct kinds and the inheritance
// loop (priority -369, never coloured, so `this` takes EBP there), where retail holds a separate mode value in EBP for
// kinds 1-4 and reads the output's home in the loop. With 0x2963f0 reading found_mode through its own address (lane 7
// r146's match-only probe, 804) the mode output drops to 4 references, but the found-mode test and store blocks then
// count one candidate fewer, so found_mode ranks -39 against found_weapon_class's -38 and loses EBP to it. Forms on the
// probe: the mode copied into a named local after the loop for the found_mode store and the second request 1008 (2837
// B: found_mode takes EBP again, but the copy outranks the request's table temp and takes found_mode's dead home); the
// copy for the second request only 1008; 0x1dc790's found-flag loop 997; with the copy 997. A forced-ranking search on
// the probe (16 decisions) found nothing below 804. Body unchanged.
// M3 lane 12 r197 (fast screen with the twin 0x1dbc80, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x2963f0, 0x1ddc70 and 0x1ddd00, all MATCH; control
// 812; body unchanged). Allocator reading of the second request's direct kinds: the found mode gets its own piece there
// (four reads, -52) and so does the shared mode-table address (-49, later tie); the table piece takes EBX first and `this`
// takes EBP (EBX is held from the inheritance loop's head by the inherited graph), so the mode piece stays in memory.
// Retail gives `this` EBX and the mode EBP there and reads the table from memory. That one ranking sets the frame: with
// the mode in a register its four reads become one and the table gains four, so the table (10 references) packs ahead of
// iterator_mode (8) into found_mode's dead home and the candidate joins it, which is retail's layout. A forced-ranking
// search that only lifts the mode piece above the table piece gives 789 (instruction distance 1049 -> 461). Forms: the
// matched siblings' found-flag loop with one return 755 (re-measured, first difference +0x1c: entry, loop and output
// stores then follow retail's code except the frame; a flag form, held as a lead); on it the three found keys copied
// into named locals before the 0x1dd9d0 call 755 (same code); the second request on the iterator's graph field 884;
// the kinds helper without its redundant flag test 755 (same code); the iterator set by an aggregate initialiser 769.
// On the flag form a forced-ranking search that leaves the table piece uncoloured gives 743 with retail's frame (distance
// 928 -> 401); left there: the EBP zero of both requests' fifth kind and inheritance start, and `this` and the mode
// exchanged between EBX and EBP in the second request.
// M3 lane GA r36 (`--fast` with twin 0x1dbc80 and 10 matched peers 0x1dc790..0x1cc3f0, all MATCH unless noted; control
// 812, 2825 B, al=140, mk=74; 43 valid trials on both twins): removing upfront `result = NULL` from graph_weapon_type_get
// and graph_inherited_get 810/767/758 on 812/750/732 (breaks 5 peers incl. 0x1dc8c0 472, 0x1ddd00 47); direct urgent-only
// request helper 1007/965/919 (2751-2785 B, breaks 5 peers; with `long found = NONE` 965/919; with early no-result 989);
// cached inheritance_count 818/781/788 (mk=52 on 732, breaks 0x1dc8c0 272, 0x1cc3f0 290); `i = 0` before kinds + while
// 993/967/800 (no EBP zero); paired request helper 812/750/732; explicit kinds + inheritance loop 750/732; inline named
// lookup helper 812/750; iterator_init helper 732; c_type_709360 body ctor 732; retail TU order 812; three returns on
// 750/812 772 (2805 B, +0x1c; with mode_reference + lookup helper 772)/1011; do-while + early no-result + lookup helper
// 1016; `bool found = (result.index != NONE)` 755/750/1104; no-flag while on 750/732 750/1097; non-const `other =
// (result.index == NONE)` 2528-3250 (unfolded `other` loops); diagnostic `memset` iterator zeros 1007/764 (no EBP zero;
// `<string.h>` shifts 0x1dc790/0x1dc8c0). Body unchanged.
// M3 lane 12 r200 (H2M_FAST with the twin, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x2963f0, 0x1ddc70 and 0x1ddd00, all MATCH;
// control 812 each, difflib-aligned 578). Retail ends in three epilogues (request path, `result.index == NONE` path and
// the `weapon_class == NONE` path, which reads the default result from its home) where ours has two, keeps the loop's
// result in ECX across the three output stores and compares `result.index` against memory. Forms, each on both twins
// with the same counts: an extra `return result;` closing the request block 1011 (2837 B); the per-pass candidate
// declared first in the do body 980 (2837 B), declared after the lookup call 1011 (2837 B); the three outputs declared
// ahead of the iterator 812 (same code); the lookup under `if (weapon_type_entry)` with `while (weapon_type_entry &&
// result.index == NONE)` 812 (same code). Body unchanged.
// M3 lane 11 r181 (fast screen, both twins with 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x2963f0, 0x1ddc70 and 0x1ddd00, all MATCH;
// control 812 each; body unchanged). On lane GB r4's lead (the found-flag loop and an early `return result;` when nothing
// is found, re-measured 750 at 2825 B): the flag declared first in the block 750, the iterator declared after the three
// outputs 750 (same code each); the early exit testing the flag instead of the result's index 1056 (2871 B); both of the
// first and third 1037 (2855 B). On main: the entry pointer declared at function scope 812 (same code).
// M3 lane 6 r261 (fast screen with the twin 0x1dbc80 and 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x2963f0, 0x1ddc70, 0x1ddd00, all
// MATCH; control 812 each). Frame packer reading: the argument homes are tried first; iterator_mode (11 references)
// takes found_mode's dead home and the per-pass candidate (5) a frame cell, where retail has them the other way round.
// Retail's loop exits on a found id with `jne` past a reload (the id stays in ECX across the three output stores and
// is pushed from there) and its break path reloads the id first. Forms on this function only: the loop as `do ... while
// (true)` with a break when the id is found 1022 (2853 B); the candidate dropped, `result` assigned only when the name
// is found 1002 (2805 B); the found break with `while (weapon_type_entry)` 812 (same code); the iterator's step and
// entry pointers set ahead of the three keys as matched 0x1dc790 does 812 (same code); that order with
// 0x1dc790's found-flag loop 994 (2837 B). The twin 0x1dbc80 stayed 812 in each. Body unchanged.
// M3 lane 4 r280 (H2M_FAST with the twin 0x1dbc80, 0x1dc790, 0x1dc8c0, 0x1dd9d0 and 0x2963f0, all MATCH but the twin;
// control 812): the per-pass candidate dropped and the result set by `named ? named->animation_id : c_type_709360()`
// 963, the candidate initialised by that ternary 963; the search as a while loop testing the result and then the
// iterate call's result 812 (same code); the default path as an early `return result;` with the block unindented 828
// (2807 B); the named-animation pointer to const 812 (same code). The twin stayed 812 in each. Body unchanged.
// Deferred rejected record on iterator exhaustion. Default candidate, conditional candidate, direct hit,
// three-way name test, with result- and entry-tested traversal: 1030/1086/1046/1035/1078/1109/1053/1077. The
// class/NONE registers and the candidate and resolved-mode homes differ.
// M3 lane 4 r281, HELD LEAD (held as a patch, this body unchanged): with the sorted-array search 0x1dd560
// (src/sorted_array.cpp) built with link-time code generation (/GL- dropped, its result in a local of its own, the
// search still matching) this function is 354 in the fast, plain and full checks, since it is then compiled knowing
// what the search writes and leaves alone; 0x113980 matches with it. The full check then loses the layout flipper
// 0x24cf66 (2) and 0x41640 (4), so the search's file is as on main and this function stays 812.
// Searching a value copy of the iterator returned the id at 1036, filled it at 1032,
// returned the record at 1036, or reported validity at 1033. Explicit expansion
// of the id search gave 1038. All five lost 0x1cb230 and 0x1cc3f0. One step
// writing the id tied 812 with all peers matching, or returning its record gave
// 1011. Carrying the last record or selecting the result per step gave 972/963
// and lost both peers. Seeking a named entry in an inner loop gave 1003.
// Walking each type range before testing the id gave 1048.
// @retail 0x1db170
c_type_709360 s_graph_tag::animation_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	c_type_709360 result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		iterator.graph = this;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		iterator.step = 0;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		do
		{
			weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
				&iterator_weapon_type);
			if (!weapon_type_entry)
				break;
			c_type_709360 animation_id;
			s_graph_named_animation *named = (s_graph_named_animation *)function_1dd560(
				(s_sorted_array *)&weapon_type_entry->named_animation_count, set, sizeof(s_graph_named_animation));

			if (named)
			{
				animation_id = named->animation_id;
			}
			result = animation_id;
		} while (result.index == NONE);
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
			function_1dd9d0(this, result);
			graph_resources_request(this, mode, weapon_class, weapon_type, true, false);
			graph_resources_request(this, iterator_mode, iterator_weapon_class, iterator_weapon_type, true, false);
		}
		return result;
	}
	return result;
}

// score 812 (was 812): The class and NONE registers are exchanged. The iterator mode output takes the candidate
// slot, and the second request reloads its mode. (828 before the count fell to 812.)
// MiniMax I (11-20): no new form, no lower score (812): this round only re-measured the body; the frame agrees (0x2c) and the iterator's seven words sit in the same slots, but retail's result sits four bytes higher than ours, retail's third resolved output is homed in the frame where ours rides in the incoming argument slot, and the NONE compare loads its argument into edx where this build loads it into ecx.
// MiniMax D (11-19): no new form, no lower score (828): the frame agrees (0x2c) and the iterator's seven words sit in the same slots, but retail's result sits four bytes higher than ours, retail's third resolved output is homed in the frame where ours rides in the incoming argument slot, and the NONE compare loads its argument into edx where this build loads it into ecx.
// Earlier at 812 (was 812): earlier 828 (was 828), r200 unchanged. Frame 0x2c agrees. The candidate and resolved mode use the wrong stack homes.
// The class and NONE registers are exchanged. The iterator mode output takes the candidate
// slot, and the second request reloads its mode.
// Earlier at 828 (was 828): r200 unchanged. Frame 0x2c agrees. The candidate and resolved mode use the wrong stack homes.
// MiniMax E (11-19): score 828 (was 828): no new form, no lower score. Read from the listing again: the two listings were
// compared side by side with this build's own image, and the difference is the frame's five homes. Both make a frame of
// 0x2c and both put the iterator's seven words in the same slots, and the call to the callee passes the iterator in ESI and
// the third output in EBX with two arguments on the stack in both. Retail keeps the animation id in the slot of the
// found-mode pointer, which dies after the prologue, and the three iterator outputs in the frame at -0x2c, -0x28 and
// -0x24 with the result's two words at -0x20; this body keeps one iterator output in that borrowed slot, the other two at
// -0x2c and -0x28, the result's two words at -0x24 and the id at -0x20, so every later displacement shifts with them.
// Two spellings of that swap were measured and dropped: the id declared at function scope and the id declared in the
// block that holds the iterator, both 926. The first of them gives a body of exactly retail's 2825 bytes with the
// iterator's words where retail has them, but it adds a four-byte zero fill and an extra argument load that retail has
// not. The loop's compare on the found index was measured with the other graph index instead (1002) and dropped. The
// argument order that follows from retail's own calls is a report-only item, as a declaration's order may not be changed.
// Earlier: Frame 0x2c agrees; class/NONE, result/output/candidate homes and later zero carrier remain.
// MiniMax H (11-11): no new form, no lower score (828); the six declaration orders of the mode, class and type out-locals all compile to the same code, so their frame homes are not set by the declaration order, and the first difference is still retail's compare of the weapon class against NONE with the operands the other way round.
// MiniMax G (11-12): the three resolved outputs now share one array whose entries are set after the class check, which moves the -1 stores past the compare and puts the per-attempt candidate in the found_mode argument home where retail has it; the class load still lands in ECX where retail uses EDX, the result sits at frame+0x00 where retail has frame+0x0c, and the resolved outputs sit at frame+0x04 where retail has frame+0x00.
// NOT kept (coordinator review, MiniMax G 11-13): 828 -> 807 came from grouping the three resolved outputs into one
// `long resolved[3]` array (an aggregate grouping locals: kept only with a byte match); the three named locals stay.
// MiniMax S (11-06): Measured from the frame base, retail keeps iterator_weapon_type at frame+0x04,
// iterator_weapon_class at frame+0x00 and iterator_mode at frame+0x08, while ours keeps iterator_weapon_type
// at frame+0x00, iterator_mode at frame+0x04 and iterator_weapon_class in the reused argument slot; our
// result shorts therefore land at frame+0x08 instead of frame+0x0c and the tail compares out of step.
// result/output homes and initial ECX/EDX differ;
// original mode/class/type via iterator 837/991/837; mode assigned only
// by iterator 828; graph pointer initialized last 828 (fast counts).
// Retained native selected index 838; library candidate copy 828; shared graph receiver 828;
// requested-class snapshot 828; immutable class/type keys together 993. Frame 0x2c agrees; homes remain.
// class/NONE registers, result/output/candidate homes and later zero carrier differ.
// Named-entry latch 828; direct result with entry latch 1000; iterator mode/class keys 1016;
// iterator mode/type keys 837; combined continuation while 828.
// frame 0x2c agrees; result/output homes and initial ECX/EDX remain. Existing complete
// helper for original request 2287; resolved request 2208; both 3530; immutable requested mode/type 828/828.
// Shared iterator and helper bodies unchanged.
// Frame 0x2c agrees; class/NONE and result/output/candidate homes plus later zero
// carrier remain. Candidate before iterator 967; post-search result copy 998; earlier candidate/native
// iterator 965; post-search copy with saved mode 998; with saved type 998 (fast).
// Frame 0x2c agrees; result/output/candidate homes remain. Entry iterator after result 1004; missing-name continue 991; returned-object library copy 828; entry iterator before result 993; shared success predicate 992 (fast).
// Loop-scoped returned entry 828; entry resolved outputs after result 979; all requested keys via iterator 1016;
// native candidate field copies 922 at retail length; exhausted-result exit 1012 (fast).
// Round 349: Explicit returned copy 828; reverse output defaults 828; shorter candidate scope 828; scope plus return copy 828; defaults plus return copy 828 (fast).
// Per-attempt constructor expression 828; native candidate reset 980; candidate reset/latch 980; paired native
// transfers 988; result constructed after outputs 1004. Native reset aligns initial result home at +0x14, but
// iterator-output/candidate homes and later zero carrier remain.
// Pre-lookup native default conditional 951; class key first 828; type key first 978; index-first
// native transfers 846; type/class/mode output defaults 828; sorted lookup noinline 828.
// Result/output/candidate homes and later zero carrier remain; original body/declaration restored.
// Entry-owned optional mode/class/type output pointers, all three pairs and all
// three jointly 828 each; immutable joint pointers 828. All aliases restored.
// Optional-output formal permutations 828/824/824/829/829; native iterator on three formal-home contexts 826/822/827.
// Closest six-point gain 822 remains above 30 and fails the eight-point floor; original formals and iterator restored.
// Round 225: ordered original/resolved request tuples and native records, mutable/const
// with long/dword ordinals, 2174 each (1657/2825 bytes). All eight table forms restored;
// preserve the original two resource calls, native iterator and identifier workspaces.
// Round 243: Immutable complete candidate, readonly named source, both, readonly iterator entry,
// candidate/entry, both readonly sources, all three and one final result exit:
// 978/828/978/828/978/828/978/1011. Complete original body and declarations restored.
// Round 228: flat class rejection to the final return, with member/native iterator
// and original/early iterator/output-default lifetimes 1011/1009/1016/1016/1011/1011/1016/1016. All restored.
// Round 267: Complete named-identifier producer, native value/caller output, default before
// lookup/after lookup/on failure, ordinary/forced expansion 828/828/932/932/996/996/998/998.
// Original candidate, iterator, resource requests and all helpers restored.
// Round 392: Actual iterator output receivers in mode/class/type input slots, all three pairs and all,
// then all with native iterator initialization: 982/1026/982/1023/1001/1023/1001/1024. Original parameter and output lifetimes restored.
// Round 394: Native resolved-name output record, member/aggregate construction, guarded/entry
// declaration and direct/record set key: 837/984/837/964/993/993/993/999. Grouped forms require a match; all restored.
// Round 176: Independently tested entry candidate before returned object, complete/native-word
// resets, member/native iterator and retained/producer-written mode defaults:
// 932/986/932/986/932/893/932/895 at 2825 bytes. Initial result home/class roles improve with native
// reset, but entry candidate stores and traversal homes remain. Original constructors and body restored.
// Round 268: One retained selection-success or selection-absence test, bool/byte/short/long, shared by
// loop and requests: 1023/1023/998/1000/991/991/999/999. Original body restored.
// Round 417: existing native resource hierarchy expanded through one/two/three levels,
// original/resolved/both requests: 2101/2157/3335, 1989/1988/2978, 828/828/828. Full
// expansion ties but changes matched helper controls; unsigned class key/set key/both/
// all four input-key domains 828 each. All declarations and executable source restored.
// Round 191: Persistent-result admission 828; with immutable candidate 978, late candidate 996,
// paired native transfers 988, iterator-owned request keys 1016, native iterator 826, direct result
// 978, retained lookup name 828. Two-point gain rejected; original body restored.
// DL199: Member stdcall, fastcall and inline with member/native iterator give 828/826 each; cdecl
// gives 839/839 and loses twelve checked matches. Two-point reductions rejected. Inline trials
// recover all controls. Return/candidate/output homes and late zero carrier remain; original body
// and declaration restored.
// T47: Full native iterator memset before key publication, with requested-key ownership
// subsets 0..7: 996/999/1021/1042/999/999/1023/1042. Native clear reaches retail
// length in some forms but does not recover the homes; original complete body restored.
// Round 459: Resolved-output defaults after corresponding key stores,
// mode/class/both/type/mode-type/class-type/all 828/828/828/828/828/828/828; all after traversal defaults
// 826. Original initialization restored. All executable trial forms restored.
// Round 471: Separate selected graph/index short/short, short/long, long/short, long/long,
// materialized before/after outputs 1024/1002/1017/1000/1018/1001/1014/1002.
// All selected-component carriers and original constructor lifetimes restored.
// Round 43 (lane 14, fast, both bodies): single exit as the matched 0x1dc790 1040 (2857 bytes); 0x1dc790's
// iterator field order 828 (code changes); both 1040; iterator outputs declared after the iterator initialisation
// 826 (two-point gain rejected); that with 0x1dc790's field order 828. Retail gives found_mode's dead parameter home
// to the per-attempt candidate (ours to iterator_mode) and the no-result path its own epilogue.
// Round 489: chained candidate/result assignment in the named branch, native iterator, late constant
// candidate and missing name branch first, combinations 978/976/984/982/991/989/984/982.
// All reach 2825 bytes but regress; original complete producer, iterator and body restored.
// Round 211: native resolved-key array in six fixed mode/class/type layouts 823 each;
// entry-before-result array 978; array initialized after iterator setup 821.
// Best gain seven is below the keep floor; grouped storage also requires a match.
// Original separate outputs and complete body restored; result/class/NONE homes remain.
// Round 53 (m3 lane 1; zero-carrier/argument-home analysis in the note above 0x1db170): `for (;;)`
// with both breaks 998; early `return c_type_709360();` with result scoped in the block 988 (2825
// bytes); the sibling 0x1dc8c0's iterator store order (graph, step, entries, keys) 828 (stores
// reorder only); the body inside `if (weapon_class != NONE)` 1040; the iterator declared after its
// outputs 828 (same code).
// Round 68: class test as an enclosing `if (weapon_class != NONE)` block 1040 (2857 bytes: retail's three
// exit blocks and result kept in ECX to the 0x1dd9d0 push, exact LCS 113 unmatched against 136, but the
// first request's loop heads take the alignment retail gives their joins); with a while/break loop 1049
// (LCS 106); with the candidate after the lookup 1031; outputs declared after the iterator setup 826, with
// the enclosing if 1038; entry pointer declared in the loop body 828.
// Round 119 (lane 8, fast): retail gives found_mode's dead home (+0x4c) to the per-attempt candidate,
// ours to iterator_mode. The three outputs initialized before the class test 979 (stored before the
// branch, home unchanged); outputs and candidate renamed to sort after `result` 828 (same code: names do
// not move these slots); the candidate declared at the loop-body top 967 (2825 bytes, constructed before
// the iterate call); a pre-tested `while (result.index == NONE)` 828 (same code); that with the outputs
// set after the iterator fields 826.
// Round 216: Complete selected identifier through optional outputs and return copy
// after outputs/after requests, with member/native iterator and before/after-lookup reset:
// 998/998/998/998/1017/1017/1017/1017. Original constructor and publication lifetimes restored.
// Round 234: Downstream request eligibility as the actual urgent argument, bool/byte/short/long after
// outputs 996/995/1008/1009; before outputs 996/995/1009/1010. Original search and request guards
// restored.
// Round 43 (lane 15, fast): retail keeps the three iterator outputs contiguous in mode, class, type order and gives the
// per-attempt candidate found_mode's dead parameter home; the three outputs as one `long found[3]` do the same (807, not kept: locals packed into an array are against the lane rules; the
// global alignment falls 163 -> 141, candidate stores now at retail's [esp+0x60]); with the iterator stored graph, zeros, keys as
// retail and matched 0x1dc790 807, not kept (no gain). On that: initialised array 823, anonymous struct 823, memset of the array 807, any array/result names
// or array declared first 807 (renaming the locals on the old form 828: names do not move this home). Outputs and id as one named
// struct: 972 (2807 bytes), retail's first 11 instructions and frame, with loop forms for/while/flag all the same code (for or
// while with a break 997, 2839 bytes; flag 972); a second id set on both loop exits gives retail's reload path and jump shape 979
// (2825 bytes; on the array form 988), the store-order permutations of the iterator 818-972. Left: retail's NONE reloaded after
// the je (`or eax, -1`), ECX carrying the id from the loop to the 0x1dd9d0 call, the second request's EBX/EBP roles and the late
// zero carrier.
// DL229: unsigned resolved mode/class/type storage in seven subsets 828 each;
// all with native iterator aggregate 826. Exact-only API casts and every key type restored;
// class/NONE, result/candidate/output homes and later zero carrier remain.
// DL239: Optional mode/class/type output publication via memcpy subsets 1..7, then all memmove:
// 828/828/828/828/828/828/828/1059. Original complete body, output order, native identifier and
// iterator restored; frame 0x2c agrees, class/NONE and result/candidate/output homes plus late
// zero carrier remain.
// N308: Shared resource base/native list metadata/empty-request return, seven subsets,
// 1098/1436/1546/828/1098/1436/1546; complete graph with readonly metadata 1546. Several
// shared users regress; all helpers and original body restored. Result/output/candidate homes,
// class/NONE roles and persistent zero carrier remain.
// Round 78 (m3 lane 12, fast; aligned counts are stack-masked): the found outputs as one three-long key struct 823 (2807 bytes, retail's
// frame homes for the outputs; not kept, gain under 8). On that: the candidate at function scope 925 (2825 bytes), the candidate as a ternary
// 952, `while (true)` with a break 997 (2839). `if (weapon_class != NONE)` around the body for the early return 1040 (2857 bytes) but
// aligned 984 -> 125: the result stays in ECX across the outputs and retail's jne/jmp loop exit appears; iterator stores in 0x1dc8c0's order on
// it 1040, aligned 119 (not kept: positional rise while the padding jumps shift). Left there: result takes found_mode's home where retail gives it to
// the candidate, no zero carrier in EBP, `this` in EBP and the mode in memory for the second request. On it: names of the result, key or iterator 1040
// (no move); candidate at function scope 1030 (2856), loop condition on the candidate 1030, break form 1076, a reset candidate 1042; the second mode in a local 1040.
// 0x1dd560 or 0x1236f0 marked inline on it 1040 each (no move).
// N325: Resolved-key sentinel chain/iterator null chain/complete optional-publication
// results, seven subsets and all with class-rejection result: 828 each. Original
// initialization, conditions, helpers and complete body restored; homes and zero carrier remain.
// Round 546: Alias-safe named/returned/both identifier transfers 986/977/992;
// mixed library boundaries 977/986; alias-safe with native returned/named words
// 1012/988; both with late candidate 1007. All regress; original complete body restored.
// Lane 14 r55 (fast): the iterator fields in 0x1dc790's store order 828 (same code). The matched siblings' shape
// (0x1dc790, 0x1dc8c0): `if (weapon_class != NONE)` around the body, the first lookup before
// `while (!found && entry)` and the next in the else arm 755 at retail's 2825 B (not kept: a flag set inside a test
// needs a byte match); on it the lookup in an inline helper 755, the candidate renamed 755, three declaration orders of
// the outputs 755/755/755, a break in place of the flag 1049 (2873 B). Left on that form: retail homes the per-pass
// candidate id in found_mode's dead parameter slot where ours puts iterator_mode there, so the frame shifts by four.
// Round 42 (m3 lane 2, fast): the iterator outputs declared class/type/mode and type/class/mode 828/828 (no slot
// moves); the three in one declaration 828; the result set in both arms of the named test (no candidate) 977 (2825
// bytes); matched 0x1dc790's found-flag loop (iterate before the loop and in the miss arm) 995 (2825 bytes, first
// difference +0x1c). Original body restored.
// Round 63 (m3 lane 10, plain-confirmed): the matched siblings' form (0x1dc790/0x1dc8c0: `if (weapon_class
// != NONE)` block, iterator stores graph/step/entries then mode/class/type, first iterate before `while (!found
// && entry)`, `found = true` or re-iterate in the else arm) 755 at 2825 bytes (twin 0x1dbc80 the same); without
// the flag as `while (result.index == NONE && entry)` with `if (result.index == NONE)` re-iterate 755 (same code).
// Not kept: a flag set in a test / a guard repeating the loop test, kept only on a match. On it: the loop as
// `while (entry && result.index == NONE)` 1104; `while (entry) {...; if (found) break; iterate}` 1049; original
// iterator store order 765; candidate renamed after the iterator outputs 755; existing 0x1ddd00 called (stays out of
// line) 3494; early return in place of the block 995; `while (entry && !found)` 1132. Left on the 755 form: found_mode's
// dead home goes to iterator_mode (retail: the candidate), and retail's `xor ebp, ebp` zero for the fifth type request
// and the inheritance init (matched 0x1dc8c0 has `xor ecx, ecx` there; ours `test`, immediates and a jmp over padding).
// Round 61 (m3 lane 11, fast; aligned in brackets): round 78's guard re-measured 1040 (2857 bytes) [126]; the guard with the three-long key 1040 [125], plus the
// iterator stores in 0x1dc8c0's order 1040 [119]; on that the candidate declared ahead of the iterate call 1034 (2857) [124]; the key and that store order without the guard
// 823 (2807) [983]. Left on the guard form: 32 bytes of extra jumps and padding around the shared loops, no zero carrier in EBP, `this` in EBP (retail EBX), result in found_mode's home.
// On the 823 form (same code each, 823): the key declared before the iterator; the iterator's entries cleared first; the key set last to first; the entry pointer declared in the loop;
// the candidate initialised at its declaration.
// Round 67 (m3 lane 10, fast): diagnostic, the second resource request removed: the result takes found_mode's dead
// home and the three outputs go contiguous (retail's output layout), so the outputs' later reads decide that home.
// The lookup in an inline helper on this do-while 828; the candidate at block scope with the loop testing it 926
// (2825 bytes); the outputs declared bare and set by one chained `= NONE` 828; the iterator as an aggregate
// initializer 828; no candidate, `if (named) result = named->animation_id;` 1020 (2791 bytes).
// N361: Existing iterator/sorted-lookup/registration/resource inline call visibility, four
// individuals, three iterator pairs and all four: 828 each. Original declarations and full body
// restored. NOT kept: no result/candidate/output home or class/NONE/zero-carrier recovery.
// Lane 9 r87 (fast; masked = registers and stack homes masked, sequence aligned; base 828, masked 48): the siblings' body (`if
// (weapon_class != NONE)`, iterator stores graph/step/entries then keys, first iterate before `while (!found && entry)`, `found` or
// re-iterate in the else arm) 755 at 2825 bytes, masked 36, then the three outputs and the result as one record `{ long mode, weapon_class,
// weapon_type; c_type_709360 result; }` 732: the candidate and the mode-table temp then take the dead home, and the first 255 lines are
// byte-identical to retail. Not kept, a flag set in a test and grouped storage need a match. Outputs alone as a record, in either member
// order, or an array 755 (the result takes the dead home instead); the record with the members reversed 738. The one structural cause
// left is the zero: retail's `xor ebp, ebp; cmp eax, ebp` from the fifth type request on, ours `test` and immediates. On the 732 form:
// the real 0x1ddd00 with `inline` on it alone 3273 (558 bytes, out of line), on all three 732 (same code, all three still match);
// `bool other = false` as a local 825 (2809). Diagnostics: only the second request kept, or the output stores removed, and the zero
// appears in that request (`xor ebp, ebp` plus five `cmp reg, ebp`); only the first request kept, no zero; requests swapped 964 (2873);
// no 0x1dd9d0 call 978, no loop 1019. Also on the old body: a while with a break 998 (2839 bytes); early `return result` for a NONE id 828.
// w14A (r718 base, fast 828/828): statement walk of both twins against retail, block by block. Their retail bodies are identical
// but for the named-animation array at entry+4 (0x1db170) versus the overlay array at entry+0xc (0x1dbc80). Iterator setup and
// zero stores, per-pass candidate reset to NONE, the 8-byte lookup keyed by `set`, the NULL-entry break, found-id loop exit, the three
// optional output stores, the NONE test, 0x1dd9d0, both resource requests (first keyed by the arguments, second by the iterator's
// outputs) with five kinds each in retail's order, and the inheritance loops all agree: no behaviour difference. All remaining
// instruction differences are register homes/scheduling, the EBP zero (about 736 shifted lines) and epilogue layout: retail returns
// through four epilogues (early NONE class 0x1dbc6b, no result 0x1dbc47, empty second inheritance loop 0x1dbc57, loop end), ours
// through one (part of the 2807 against 2825 byte gap). No source change kept.
// DL261: Actual iterator/sorted-search/registration definitions and every declaration inline, seven subsets then explicit iterator expansion: 828/828/828/828/828/828/828/1265.
// NOT kept: no exact native form; original complete body and all temporary contracts/types restored.
// DL263: Const complete value-return interface with original producer, explicit return copy,
// single exit, loop-lived candidate, immutable candidate, native result words, iteration entry and
// direct result producer: 828/828/1011/932/978/979/828/977. NOT kept: no exact return-contract
// keeper; original interface and complete body restored. Frame 0x2c agrees; class/NONE,
// output/candidate homes and late zero remain.
// Round 65 (m3 lane 14, fast, on the siblings' body plus record, 732 at 2825, masked 55; without the record 755, masked 57): `this` named
// for both requests 732; the found keys named for the second request 732; the first request from the iterator's stored keys 1019 (2875);
// the requests guarded on the found flag 1019 (2841); the keys through a local table 732. Retail keeps `this` in EBX and the found mode in
// EBP through the second request; ours gives EBX the +0x34 table pointer and EBP `this`, and no zero register forms.
// m3 lane 12 r103 (fast, both bodies; 0x1dc8c0/0x1dd9d0 matched throughout): the entry pointer declared in the loop 828;
// the candidate as `named ? named->animation_id : c_type_709360()` 978; mode read through its own address as 0x1dc8c0
// does 828; that with the outputs declared after the iterator's stores 826; the outputs there with the candidate declared
// at the top of the loop body 965 (2825 B, the candidate reset leaves the lookup's argument pushes). Retail's three
// epilogues (early NONE, the no-result/loop end pair through ECX, the empty second inheritance loop through EDX) stay one.
// MiniMax I (11-10): no new form, no lower score; this twin of 0x1db170 differs from ours in the same two places, the third found local's home (E-0x24 in retail, the dead found_mode argument slot at E+0x18 in ours) and the per-attempt candidate's home, with retail's EBP zero carrier still shifting the request block.
// m3 lane 7 r146 (fast, both twins, 0x2963f0/0x1dc790/0x1dc8c0 matched unless stated; aligned/masked = difflib counts with addresses /
// registers and stack offsets masked, base 828 [580/74]): retail reads the second request's mode once into EBP (`mov ebp, [esp+0x10]`), so its
// iterate callee lets the mode output's pointee escape and the inline argument becomes a copy. The iterate body reading `found_mode` through
// its own address at the ANY_NAME store gives that copy: 821 on both twins [583/76] (match-only form, gain under 8; the copy spills into the
// input mode's dead home, EBP takes found_weapon_class and the candidate takes that parameter's dead home); with the single-exit guard 1034;
// with the siblings' found-flag body 777 at 2841 bytes [544/44] (siblings' body alone re-measured 755 [297/55]); on that body the class
// output's escape 774 (0x1dc8c0 0 -> 56), the type's 1034 (iterate, 0x1dc790 and 0x1dc8c0 lost), mode+class 785, mode+type 1034, class+type
// 1077, all three 1099; mode escape with the outputs declared type/class/mode 776 (EBP still on found_weapon_class). Diagnostic: the second request
// keyed by the input mode 829 (EBP again takes found_weapon_class). Left: retail has found_mode in EBP and the candidate plus the +0x34 table
// temp in its dead home; every form that lightens iterator_mode moves EBP to found_weapon_class instead.
// Then, on the mode escape plus siblings' body (777): no candidate, the result set in both named arms 1041 (2857 bytes); the found
// flag declared before the outputs 777 (same code); the iterator stored in declaration order 787; `while (entry && !found)`
// 1131 (2925 bytes); the escape read at the copied-mode store instead 777 (same code).
// m3 lane 10 r87 (fast with 0x1db170/0x1dc8c0/0x1dd9d0/0x1dd560/0x2963f0; al = aligned count): re-measured the
// `if (weapon_class != NONE)` block 1040 (2857 bytes, al 580 -> 153), the sibling's iterator store order 828, both 1040
// (al 146), the while/break loop 998 (2839) and all three 1049 (2873). New: `this` through a named graph pointer 828
// (same code); on the block form the same 1040; the block form with `if (result.index == NONE) return result;` ahead
// of the requests 1016 (2839 bytes, al 134), with the graph pointer 1016, with the sibling's iterator store order 1015
// (2839 bytes, al 113). Retail has three epilogues (the early exit for a NONE
// weapon_class, with two pops; the loop end and no-result exit; a copy for the empty second inheritance loop); ours
// merges them into one.
// m3 lane 13 r79 (fast, 0x1dc790/0x1dc8c0 matched throughout): re-measured, the entry pointer declared first in the
// block 828 (round 47's form) and the siblings' form with `found` declared first 755 (r227's form), used as the base
// below. New: the siblings' form with the result scoped in the block and `return c_type_709360();` after it 999 (2838
// bytes); on the 755 form the entry pointer initialised at its declaration 755, the three outputs declared bare at
// function scope ahead of `result` and set to NONE in the block 755 (same code: no home moves), the outputs declared
// after the iterator's stores 769, the candidate declared after the lookup 995 (2841). On the 755 form only stack homes differ before the
// requests: ours gives found_mode's dead slot (E+0x18) to iterator_mode and the +0x34 table temp found_weapon_class's
// slot, retail gives found_mode's slot to the per-pass candidate and the table temp and keeps the outputs and result
// contiguous below the iterator. Declaration order, scope and names do not move that choice.
// m3 lane 15 r74 (fast; 0x1db170/0x1dc790/0x1dc8c0/0x1dd9d0 unchanged): the siblings' found-flag body re-measured 755 at
// 2825 B (register-masked aligned 57: left are retail's EBP zero from the fifth type request of the first request, which
// retail can form because it reloads the mode from memory for the inheritance loop where ours keeps it in EBP, the
// inheritance counters stored from that zero into dead parameter homes, and loop-head padding jumps). On it, mode read
// once through its own address as 0x1dc8c0 does, at the iterator store or at the first request 755/755 (same code each:
// the plain read through the address does not keep mode out of EBP).
// On the 755 body: the first request keyed by `iterator.mode` (the iterate helper only reads the iterator's keys) 808 at
// 2841 B (aligned 924 -> 84, masked 57 -> 49: the registers mostly agree, but iterator_mode takes a dead parameter slot,
// frame 0x28 against 0x2c, and still no EBP zero); all three first-request keys from the iterator 1020 (2875 B); the
// iterator as an aggregate initializer 769; the candidate as a ternary, or the result set by that ternary with no
// candidate, 1024/1024 (2841 B). Lane 9's record (outputs and result as one local) re-measured 732; with the
// `iterator.mode` first request 762 (2841 B, aligned 78, masked 43).
// MiniMax D (11-11): no new form, no lower score (828): the third iterator output still takes the dead `found_mode`
// argument slot instead of a frame slot, so retail's result shorts sit at +0xc/+0xe and ours at +0x8/+0xa, and retail's
// EBP zero carrier in the second resource request is still missing; declaring the three NONE locals ahead of the early
// return gives retail's sentinel register but reorders the prologue and scores 979.
// M3 lane 12 r120: see 0x1db170's note of this round (same code but for the array offset); the same three trials and the
// diagnostic measured 828 on this body in the same checks.
// m3 lane 1 r102 (fast, 0x1dc790/0x1dc8c0/0x2963f0 matched throughout; masked = aligned count with registers and offsets
// masked, base 72): the three output stores after the two resource requests 1009 (2849 B, masked 218); the iterate call in a
// `for` init and step with `break` on a found id 1015 (2839 B, masked 196); the bare inner block's braces dropped 828 (same
// code); the output stores in type, class, mode order 829 (masked 72); `while ((entry = iterate(..)) != NULL)` with a break
// on a found id 998 (2839 B, masked 92). Left as before: our frame gives iterator_mode the dead found_mode slot and the
// candidate a frame slot (retail the other way round), then one inheritance counter lands in the frame and the EBP zero is
// not formed.
// MiniMax G (11-14): no new form, no lower score (828): re-measured in the batch; the frame agrees at 0x2c, but the
// third iterator output still takes the dead `found_mode` argument slot instead of a frame slot, so retail's result
// shorts sit at +0xc/+0xe where ours sit at +0x8/+0xa, and retail's EBP zero carrier in the second resource request
// is still missing.  The opening compare also still takes the other way round (ours loads the compared argument into
// ecx and holds -1 in edx, retail the other way round); the iterator fields initialised in retail's store order score
// 828 again and the compare written as `!= NONE` in a block scores 1040, so both stay reverted.
// is still missing.
// P503: Existing resource truth parameters byte/short/long, independently at each expansion layer:
// 828/1016/1016/1016/1016/1016/927/927/927. NOT kept: inner byte ties; other domains shorten away from retail,
// and inner short/long plus middle domains also lose matched shared users. Native candidate/output packing
// and late EBP zero remain. Original helper domains and complete body restored.
// m3 lane 12 r127 (fast, both twins, with 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddd00, 0x1ddc70, 0x1ddb90, 0x1dd560, 0x2963f0,
// 0x1236f0, 0x1ce180 and 0x1cb230; control 828): the siblings' flag loop with no per-pass candidate (`if (named) result =
// named->animation_id;`) 917 (2825 B; matched 0x1cb230 then 42); that with the early `return result;` for the block 1018
// (2791 B; 0x1cb230 42); that with this body's iterator store order 917 (0x1cb230 42); the do-while with no candidate and
// `if (named) result = ...` 1020 (2791 B); 0x1dd9d0 in its own `if (result.index != NONE)` ahead of the output stores, the
// requests after them 990 (2825 B). Retail's frame (listing): result at F+0xc, the three outputs at F+0/+4/+8, the iterator
// from F+0x10, the per-pass candidate in found_mode's dead home F+0x44 (found_mode itself lives in EBP from entry).
// m3 lane 9 r124 (fast, 0x1dc790 matched throughout): one to seven unused locals ahead of `result` (diagnostic
// phase scan) 828 at every count; the lookup's result pointer (`named`) declared at block scope 828; the per-pass lookup
// nested under `if (weapon_type_entry)` with `while (weapon_type_entry && result.index == NONE)` 828; the
// second request keyed on `iterator.graph` alone 962 (2791 B); the entry pointer initialised to NULL 828.
// Retail's second request copies the found mode into EBP once (an inline-argument copy of the mode alone; the other
// two found keys are read from their homes), the sign that retail's mode output was treated as escaping.
// P533: Consistent own-input mode/class/type key-home reads, seven subsets,
// then set-key home: 828/828/828/828/828/828/828/977. NOT kept: no byte match
// or native candidate/output-home and late-zero repair; original complete body restored.
// M3 lane 11 r106 (fast with 0x1dc790 and 0x1dc8c0 matched; base 828): the three found outputs stored type, class, mode
// 829; the iterator declared after the three outputs 828 (same code); the early exit returning a fresh `c_type_709360()`
// with `result` declared after it 988 at retail's 2825 bytes (the early exit then gets its own epilogue writing through
// the return pointer, where retail jumps to the shared exit), with `result` declared inside the block 988; the NONE test
// written `NONE == weapon_class` 828 (same code: the compare's registers do not follow the operand order).
// P549: Full identifier named/result transfers through standard copy and copy_backward
// boundaries (each/both), then named/result fill: 989/976/992/989/976/992/922/928.
// NOT kept: native extent returns but candidate/output homes and EBP zero remain;
// original complete body, constructors and header set restored.
// Round 96 (m3 lane 2, fast): retail's frame, read from its iterate call and output stores, holds the found mode at F+0,
// the found weapon_class output at F+4, the weapon_type output at F+8, the result at F+0xc and the iterator at F+0x10, and
// gives the per-pass candidate the found-mode argument's dead home; ours gives that home to the found-mode output and puts
// the other two outputs, the result and the candidate at F+0..F+0xc. Tried: the iterator and its loop in an inner
// block (outputs outside) 828; the candidate and lookup in their own block in the loop body 828; the outputs renamed to
// sort after the candidate and result 828; the candidate renamed to sort after the outputs 828 (all the same code); the
// candidate declared at the block's scope and reset per pass 932 (2825 B, frame 0x30: the candidate gets its own slot).
// MiniMax D (11-17): no new form, no lower score (828): the first difference is still the pair of found
// outputs, where retail writes the third iterator output into the home of the incoming argument and ours
// into the home of the first found output, so the two stores land in the opposite order; the calls, the
// argument order and the two requests are unchanged, and the remaining difference follows from where that
// third output is written.
// AC570: Resolved mode/class/type snapshots for publication and resource request,
// seven subsets then snapshots at each output test: 828/828/828/828/828/828/828/828. NOT kept: the
// snapshots coalesce, leaving the candidate and iterator homes and late zero.
// B458: Search-exit copies of the resolved mode/class/type, then mode+class/mode+type/class+type/all
// for both optional stores and the second request. Last form ends the iterator scope at search exit.
// Scores 828/828/828/828/828/828/828/828. The resolved-mode spill and candidate/result homes remain.
// Late reuse of requested mode, class, type, or any combination for the resolved request 828 each.
// Requested tuple from the iterator and resolved keys rebound for output and request 1016.
// NOT kept: late assignments preserve the same homes; the iterator-tuple form shrinks the frame
// to 0x28 and lengthens the body.
// Function-scope mode/class/mode-class/type/mode-type/class-type with guarded defaults:
// 828/828/828/828/828/828. Mode alone or all three defaulted after iterator setup: 828/826.
// NOT kept: two points fall below the keep threshold. The early class/NONE registers and
// the result and candidate homes still differ at the original frame and length.
// M3 lane 13 r108 (fast with 0x1db170, 0x1dc790, 0x1dc8c0, 0x1dd560, 0x1dd9d0, 0x2963f0, 0x1236f0 and the twelve matched
// callers, all matched each time; aligned 580, register-masked 74): the loop as `while (result.index == NONE)` with the
// call and the break inside 828; the per-pass lookup through a file-local inline id getter taking the sorted block (as
// 0x1dc790's per-type helper) 828; the outputs declared type, class, mode 828; the outputs declared bare and set by one
// chained NONE assignment 828; the found mode copied into a local before the requests and that local passed 828 (all the
// same code). Diagnostic (reverted at once): with the second resource request removed the three outputs sit together in
// mode, class, type order and the result takes found_mode's dead home, so the request's mode reads are what put the found
// mode there. Retail copies the found mode into EBP once for that request (the inlined argument kept as its own value),
// where ours reads the output's home at every use even through an explicit copy (propagated), so retail treats the
// output as possibly changed by the request's calls.
// M3 lane 11 r117 (fast with 0x1db170, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1dd560, 0x2963f0, 0x1236f0, 0x1ddd00, 0x1ddc70 and
// 0x1ddb90, all but the twin matched each time; aligned 580, register-masked 76). Readings: from the loop's found exit
// retail keeps the id in ECX (the NULL-entry exit reloads it in a block between the loop's `jne exit; jmp top` and the
// output stores) through the three output stores, which use only EAX/EDX, to the `push ecx` for 0x1dd9d0 and to the
// no-result return, which jumps into the middle of the main epilogue; its index test after the outputs is a 16-bit memory
// compare against SI where ours loads the dword and shifts, twice. Retail's second request is the first one over again:
// `this` into EBX and the found mode into EBP both loaded at its start, the other two keys from their homes, the table pointer
// reused from the first request's home, the inheritance counters in the dead mode / weapon_class argument homes. Forms:
// `for (;;)` with the NULL break and a break testing the per-pass candidate's index 998 (2839 B, masked 98: retail's first
// eight instructions, the NONE reloaded after the je and a memory index compare after the outputs, but the iterate call
// is copied to the loop bottom and the id is still reloaded for 0x1dd9d0); the same testing result.index 998 (same code);
// `do { } while (true)` with both breaks 998 (same code); `for (;;)` with the lookup under `if (weapon_type_entry)` and
// `else break` 998 (same code); `for (;;)` ending `if (animation_id.index == NONE) continue; break;` 828 (same code as
// this body); `do { } while (weapon_type_entry && result.index == NONE)` with the lookup under `if (weapon_type_entry)`
// 828 (same code); the candidate at block scope, reset per pass, with the do-while testing it 932 (2825 B, frame 0x30,
// masked 95; the index test after the outputs stays a dword load and shift). The loop shapes give two codes, the
// do-while's and the for's; neither carries the id in a register out of the loop.
// The class and NONE registers, candidate and iterator-output homes, and later zero carrier still differ.
// Tried direct result with a fresh default on lookup failure 977; default-first direct result branch 977;
// found-only candidate lifetime 977; default-first branch with a found-only candidate 977;
// direct result fields and a constructed default 997; direct result value and explicit default fields 1017;
// direct result and default written by fields 990;
// default-first result branches with the success test in the named branch 995.
// NOT kept: All scores rise. The forms at retail length change the frame, and the conditional loop still misplaces the result.
// M3 lane 11 r121 (fast, both twins measured alike, 0x1dc790/0x1dc8c0 matched each time; control 828): the second request's
// mode through a `long const &` bound to the found mode 828 (same code); the found mode copied into a named local before the
// output stores, used for the store and the second request 828 (same code: the copy coalesces); the second request's mode as
// `found_mode ? *found_mode : iterator_mode` 819 at 2825 B (diagnostic, not kept: a re-read that only steers; the copy is then
// a separate value, but it takes EBX with its own spill slot and the frame grows to 0x30); the second request's graph from
// `iterator.graph` 962 (2791 B); the search as `while ((entry = iterate(...)) != NULL)` with a break on a found id 998 (2839 B).
// Round 264 (m3 lane 3, fast with 0x1db170, 0x1dc790, 0x1dc8c0 (both matched throughout), 0x2963f0, 0x1dd560, 0x1236f0;
// control 828, aligned 580, register/offset-masked 74): 0, 2, 4 or 6 dead initialised long locals 828 each (same code: no
// symbol-count window); the second request keyed by `iterator.graph` in place of `this` 962 (2791 bytes); the per-pass
// candidate dropped (`if (named) result = named->animation_id;`, the result being NONE whenever the lookup runs) 1020
// (2791 bytes); the loop as `while ((entry = iterate(...)) != NULL)` with that direct result and a found break 1015 (2839
// bytes); the iterator set up by an aggregate initializer 826 (aligned 581, masked 76; two points, not kept). Body unchanged.
// Mode supplied by the initialized iterator 826; late chained defaults for all or for class/type 826/826.
// Conditional complete candidate copy 951; default then overwrite at hit 989; head-tested branch copies 840.
// Implicit cursor zero initialization 828; zero or graph initializer before key stores 996/996;
// candidate initialized from lookup outcome 978. NOT kept: best gain 2, candidate and mode homes remain.
// M3 lane 8 r194: the five forms of 0x1db170's note of this round, applied to both twins, give the same scores here (1043, 755,
// 990, 755, 816). Body unchanged.
// M3 lane 6 r200 (fast, both twins at once, control 828/828): the three iterator outputs declared `register` 828 (same
// score); the outputs as dword with long-pointer casts at the iterate call 828 (the NONE constant is still shared by the
// compare, the result and the outputs, where retail makes a second NONE for the outputs); the per-pass candidate declared
// ahead of the do-while, reset at each pass and the loop tested on it 932 (2825 B, frame 0x30); the found outputs stored
// type, class, mode 829; the three outputs declared after the iterator's stores 826 (two points, a declaration move: not
// kept). Retail's post-loop test reads the result's index as a word from memory (`cmp word ptr [esp + 0x1e], si`) and
// pushes the result from ECX; ours loads the dword, shifts and reloads it for the push.
// M3 lane 7 r186 (fast with the twin, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddd00, 0x1ddc70, 0x1ddb90, 0x1dd560, 0x2963f0, 0x1236f0,
// 0x1ce180, 0x1cb230; control 828, aligned/masked 580/76): the siblings' loop (first iterate ahead of `while (!found && entry)`,
// `found = true` or re-iterate in the else arm) with the early return kept 995 (2825 B; the weapon_class argument now
// in EDX and the NONE in ECX as retail, first difference +0x1c); on it the lookup through an inline helper returning the
// id 995 (same code); a copy of the
// found mode taken after the search for the found_mode store and the second request 995 (same code: the copy folds, so the
// calls are known not to write the found mode and its per-kind reads are an allocation choice); the iterator stored graph,
// step, entries, then keys (retail's store order) 995 (575/93); diagnostic, the three output stores dropped 1032 (2791 B:
// LTCG then drops the output parameters). Reading: in the second request ours gives EBX/EBP to the shared mode-table temp and
// `this` (reloaded per kind) and reads the found mode from memory; retail gives them to `this` (once) and the found mode, and
// leaves the table temp spilled in found_mode's dead home.
// M3 lane 10 r131 (fast with 0x1db170 (828 throughout), 0x1dc790, 0x1dc8c0, 0x1dd560, 0x1dd9d0, 0x2963f0, 0x1236f0, 0x1ce180,
// 0x1cb230; control 828, aligned 580, register/offset-masked 74). Masked, the differences are the first request's zero
// register (retail `xor ebp, ebp` then `cmp reg, ebp` and stores of EBP from the fifth kind on, ours `test` and immediate
// zeros), the inheritance counters (retail stores both into dead parameter homes, ours one into a frame slot), the
// post-loop index test (retail `cmp word ptr [result + 2], si`, ours a dword reload and shift) and the epilogues. Forms:
// the post-loop test and the 0x1dd9d0 argument through `c_type_709360 const &found_id = result` 828 (same code); the
// test as `!(result == c_type_709360())` 991 (2825 B); the first request keyed by `iterator.mode`, `iterator.weapon_class`
// and `iterator.weapon_type` 1016 (2839 B); the candidate dropped for `result = named ? named->animation_id :
// animation_id` 951; the output stores after the requests 1009 (2849 B).
// M3 lane 5 r216 (fast; [masked, exact] aligned, base 828 [49, 321]): animation_id, result and the iterator outputs
// renamed to sort first or last 828 each (same code); the iterator fields in the matched 0x1dc790's order 828 [50, 319];
// 0x1dc790's single exit (`if (weapon_class != NONE) { ... } return result;`) 1040 [53, 125] (2857 B; lead: every
// instruction is retail's but the homes, ours result at +8 and an iterator output in the borrowed parameter slot where
// retail has the outputs at +8/+0xc/+0x10, result at +0x14 and animation_id in that slot, and the loop-alignment padding
// that follows the prologue's length); on it: the sibling's iterator order 1040 [52, 122], the outputs declared ahead of
// result at function scope 1040 [55, 126] (uninitialised there 1040 [53, 125]), animation_id declared once at the block's
// top 1028 [61, 144].
// Direct found identifier with graph-index-only missing-name reset, found-first/missing-first/change-only/before-found:
// 1008/1008/990/990 with whole value, 985/985/983/983 with field stores. NOT kept: every form raises
// the score at 2807 bytes. The candidate slot, resolved output slots and class/NONE allocation still differ.
// M3 lane 14 r131 (fast with 0x1db170, 0x1dc790, 0x1dc8c0, 0x1dd560, 0x1dd9d0, 0x2963f0; control 828/828): the per-pass
// candidate declared after the overlay lookup 996 (2825 B: its NONE reset then follows the call, where retail resets it
// before the call from ESI); the request helper's outer `if (urgent || other)` guard dropped (diagnostic, shared with
// 0x1db170 and 0x1dc8c0, which stays MATCH) 828 (same code); the early exit returning a fresh id with the result
// constructed after the weapon_class test 988 (2825 B); NONE on the left of the loop test and the post-loop test 828, of the
// opening weapon_class test 828 (same code). Re-measured, the named urgent flag (lead above) 801 at 2791 B: it moves the first
// request's kind blocks (retail jumps back to the next kind after each type loop), not a source shape.
// MiniMax A (11-20): no new form, no lower score (828); the frame and the whole stack layout differ, the post-loop test still loads the result's index as a dword and shifts it where retail reads the word from memory, and the earlier rounds' forms (the candidate grouped into a resolved array, the three outputs declared after the iterator's stores, the iterator's store order) all measure 826 or more.
// r924 (stand-in image) 812 (was 828): the search runs inside `if (weapon_class != NONE) { ... return result; }`
// Earlier at 812 (was 828) (r924 stand-in image): the search runs inside `if (weapon_class != NONE) { ... return result; }`
// with the final `return result;` kept for the NONE path (size 2825 = retail's); a plain nested block without the inner
// return is 1040.
// M3 lane 7 r202 (fast with the twin 0x1db170, 0x1dc790, 0x1dc8c0, 0x1dd560, 0x2963f0, 0x1236f0, all but the twin MATCH
// each time; control 812, aligned 578, masked 74): the three iterator outputs as one aggregate local (a three-long type)
// 807 (aligned 561): they then stay together in the frame and both inheritance counters take the dead argument homes as
// retail's, but the result sits below them (retail above) and the zero register and second request do not change; the
// aggregate declared at function scope ahead of the result 807 (same code); three plain longs declared there 812 (same
// code as this body). Diagnostics: the request's urgent flag in a named local re-measured 787 (2805 B); the other flag in
// a named local 913 (2789 B). Reading: retail's entry takes NONE in ECX and the compared argument in EDX (ours the reverse) and
// makes a second NONE in EAX for the outputs once ECX is reused for the mode. Body unchanged.
// M3 lane 13 r134 (fast with the twin 0x1db170, 0x1dc790 and 0x1dc8c0; control 812): the five-kinds helper assigning
// the wildcard to its own mode parameter ahead of the fifth request 812 (same code). The round's other forms and
// diagnostics were run on the twin 0x1db170 and are listed with their scores in its note (this body stayed 812 in
// each): what the second request lacks is a use of the graph pointer at its start.
// Class predicate before result 812; active result after iterator setup with separate inactive
// default 812; iterator class before admission 961; persistent candidate reset on a miss with a
// default object or two word stores 1013/1020; candidate-word loop test before the whole result copy
// 812; iterator-controlled exit and candidate test 1005; signed index before optional output stores
// 812. NOT kept: split result construction moves the first difference into the prologue at the
// same score, and the other forms tie or regress.
// M3 lane 7 r210 (h2m fast with the twin, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH each run; control 812, the
// same forms applied to both twins with the same counts): `NONE != weapon_class` 812 (same code); the iterator set by one
// aggregate initializer at its declaration 810 (two points, not kept: retail stores the three output defaults from a fresh
// `or eax, -1` after loading the iterator's mode, ours reuses the compare's NONE); that with the output defaults chained
// after it 810 (same code); the candidate folded into `result = named ? named->animation_id : animation_id;` 934; the
// first request fed the iterator's own three key fields 943 (2839 B); the candidate declared after the lookup
// 1011 (2837 B). Body unchanged.
// M3 lane 6 r222 (H2M_FAST with the twin 0x1db170, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1dd560, 0x2963f0, 0x1236f0, 0x1db120,
// all but the twin matched each time; control 812, aligned 578, register-masked 71; body unchanged). Diagnostics for
// the found mode's reads (retail copies it into EBP once for the second request; ours reads its home at each kind,
// which makes it the heaviest value and gives it found_mode's dead home; every named copy listed above folds back):
// `(short)iterator_mode` as the second request's argument, a conversion the compiler cannot fold, 803 (2825 B, aligned
// 354, masked 149; a steering cast with a `movsx` retail lacks, so not kept), the same in both twins 803 each; all
// three keys cast 812 (aligned 355); the first request's mode cast 1050 (2869 B). With the cast the entry is
// unchanged: the iterator mode keeps found_mode's home and the outputs stay at +8/+0xc, so the copy alone does not
// move the frame. `if (NONE != weapon_class)` 812 (same code, alone, in both twins, and with the cast): the class
// and -1 keep ECX and EDX.
// M3 lane 6 r225 (H2M_FAST with 0x1dc790 and 0x1dc8c0, both MATCH; control 812): the candidate initialised with
// `= c_type_709360()` 812 (same code); a redundant `else { animation_id = c_type_709360(); }` arm 1013 (2837 B); the
// outputs set by one chained `= NONE` 812 (same code); the found id copied into a const local for 0x1dd9d0 812 (same
// code); the first request's keys read from the iterator's input fields 943 (2839 B). The twin's forms are in its note.
// M3 lane 7 r210 (h2m fast with the twin, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH each run; control 812, the
// same forms applied to both twins with the same counts): `NONE != weapon_class` 812 (same code); the iterator set by one
// aggregate initializer at its declaration 810 (two points, not kept: retail stores the three output defaults from a fresh
// `or eax, -1` after loading the iterator's mode, ours reuses the compare's NONE); that with the output defaults chained
// after it 810 (same code); the candidate folded into `result = named ? named->animation_id : animation_id;` 934; the
// first request fed the iterator's own three key fields 943 (2839 B); the candidate declared after the lookup
// 1011 (2837 B). Body unchanged.
// M3 lane 2 r135 (H2M_FAST with the twin, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH unless noted; control 812; each
// form applied to both twins with the same counts): the second request's three keys bound by `long const &` locals 812
// (same code: the references coalesce with the outputs' homes); the first request handed `iterator.graph` in place of
// `this` 1016 (2805 B); the 0x1dd9d0 call handed `iterator.graph` 983 (2837 B); the found block tested on the entry pointer
// (`if (weapon_type_entry)`) 960 (2825 B: the first difference moves from +0x4 to +0x1c, the entry's class/NONE pair then
// retail's, but the frame homes move away; retail tests the result after the loop); the do-while test as `NONE ==
// result.index` 812 (same code). Body unchanged.
// M3 lane 3 r294 (h2m fast, both twins together with 0x1dc790/0x1dc8c0/0x1dd9d0, all MATCH; control 812 each): 0x1dd9d0
// and both requests called on the iterator's graph field 958; the inner `return result;` dropped (one return) 1040 (2857 B);
// the three outputs declared bare and set to NONE after the iterator's fields 810 (two points, a store order, not kept);
// on that the iterator's fields in the siblings' order 812, the outputs set type, class, mode 810, by one chained
// assignment 810; the second request's graph through a const reference to a copy of `this` 812 (same code); the result
// bound by a const reference for the 0x1dd9d0 call 812 (same code).
// M3 lane 6 r230 (H2M_FAST with 0x1dc790, 0x1dc8c0, 0x1dd9d0, all MATCH; control 812, difflib-aligned 578, register-
// and offset-masked 74). Reading: retail gives the dead parameter homes to the candidate (found_mode's) and to the
// inheritance loop's counter and offset (found_weapon_class's and found_weapon_type's), and in the second request holds
// the graph in EBX and the iterator mode in EBP with the cached mode-table address in memory; ours holds the graph in
// EBP and the table address in EBX, so the iterator mode's copy takes found_mode's home. Tried: the iterator's fields
// in the sibling's order (graph, step, entries, keys) 812 (same code); the type entry declared inside the loop 812
// (same code); the second request on the iterator's graph field 948 (2805 B); the loop as a while tested on the
// iterator's result with a break on a found id 1022 (2853 B); an early return on a NONE class 828 (2807 B). Body
// unchanged.
// M3 lane 11 r153 (H2M_FAST with 0x1dc790 and 0x1dc8c0, both MATCH; control 812): the twin 0x1db170's forms of this round
// measured the same here (the record 732, the id as its first member 746); the list is in 0x1db170's note. Body unchanged.
// M3 lane 15 r136 (h2m fast with the twin 0x1db170, 0x1dc8c0, 0x1ddb90 and 0x1ddd00; control 812 each, the rest MATCH): the
// iterator declared at function scope ahead of the result 812 (same code, the twin too); the request helper reading the
// graph's inheritance count once into a local ahead of its loop 818 (0x1dc8c0 lost, 272); the type helper's urgent
// resource index named before the resource pointer 812; its streamed test written `!= 0` 812; the request helper's outer
// test as an early `return` 812 (same code each, the siblings stay matched). Body unchanged.
// M3 lane 2 r142 (H2M_FAST with 0x1db170, 0x1dc790, 0x1dc8c0, 0x1ddb90, 0x1ddc70, 0x1ddd00 and 0x1db120; control 812; body
// unchanged). Re-measured, the siblings' found-flag loop with the outputs and the result as one record 732 (2825 B): its
// first 255 lines and its three epilogues are retail's. Left on it are the zero register from the fifth kind to the
// inheritance setup of each request, and the second request's roles: retail has the graph in EBX (reloaded from its home
// on the first inheritance loop's exit edge only), the found mode copied into EBP at the join and the table address read
// from its spill home at each kind; ours reloads the table address into EBX at the join, loads the graph into EBP at the
// first resource loop and reads the mode from memory at each kind. New forms on the 732 form: the urgent flag in a named
// local as well 697 (2825 B: the padding jump after the first kind's loop goes, no zero register); the request helper's
// counter initialised at its declaration ahead of the kinds request 800 (0x1dc8c0 lost, 474: the counter's zero store
// moves ahead of the first kind); both requests written out in the body as the kinds call and the inheritance loop with
// one counter 737 (same roles); the three-level lookup helper with early returns 732 (same code, 0x1db120 lost, 29); its
// result declared after the first lookup 732 (same code, 0x1db120 2). Diagnostics on the 732 form, each reverted at once:
// the second request alone compiles to retail's request (graph EBX, mode EBP, `xor ebp, ebp` after the fifth kind's first
// lookup, five `cmp reg, ebp`, both counter stores from EBP); the first request alone has a zero in ECX at the
// inheritance setup only, and gets the EBP zero once its mode or its weapon_class argument is a found key instead of the
// parameter (the weapon_type argument makes no difference); with both requests the first inheritance setup stores
// immediates whatever the keys (first request on the found keys, second on the parameters, one found key in the first),
// also with the second request's inheritance loop removed or its graph read from the iterator (no shared table address).
// The first request without its inheritance loop: the whole second request is retail's (graph kept in EBX, mode in EBP,
// EBP zero), so the loop between the requests is what costs the graph its register. The second request without its loop:
// mode in EBP at the join and the table address read from memory as retail, the graph in EBX but loaded at the first
// resource loop. No source form found yet that keeps the graph in EBX across the first inheritance loop.
// M3 lane 12 r183 (h2m fast with the twin, 0x1dc790, 0x1dc8c0, 0x1ddb90, 0x1ddc70 and 0x1ddd00, all but the twins MATCH;
// control 812; body unchanged). Frame reading: the 4-byte homes are packed most-referenced first and each tries the dead
// argument homes first. Retail's shared mode-table address has 10 home references (one store, nine reads by the two
// requests) and the found mode 8, so the table address takes found_mode's dead home, the outputs get new slots mode,
// class, type with the result above, and the candidate joins the table address; ours has the found mode at 11 (read at
// all eight kinds) and the table address at 7, so the found mode takes that home. Both counts follow from the second
// request: retail holds the graph in EBX and the found mode in EBP and reads the table address from memory; ours gives
// EBX to the table address (kinds 2 to 5) and EBP to the graph, whose piece runs into the second inheritance loop where
// EBX is the inherited graph's. The allocator ranks that table-address piece just above the point where the found mode
// would take a register. Forms: the request helper taking its mode by `long const &` 812; all three keys by `long const
// &` 812; the kinds helper's mode by `long const &` 812; the graph by `s_graph_tag *const &` 812; the second request in
// its own `if (result.index != NONE)` block after the first 812 (same code each).
// Class/NONE allocation and the result, candidate and iterator output homes still differ.
// Iterator defaults from the invalid result index for mode, class, mode/class, type,
// mode/type, class/type, all three and a chained assignment: 812 each.
// NOT kept: each form folds to the existing entry constant and leaves the same homes.
// M3 lane 12 r185 (h2m fast with the twin, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, siblings MATCH; control 812; body
// unchanged; the forms and the allocator reading are in 0x1db170's note). The three optional outputs stored through
// one inline setter 812 (same code); 0x1dd9d0 and both requests through one shared inline helper 3541 (294 B: it stays
// a call), forced inline 812 (same code); the siblings' flag loop with the outputs and the result as one record
// re-measured here 732 (first difference +0x2d1), on it the per-pass candidate through a pointer local 732 and the
// lookup through an inline helper with an out-pointer 732 (same code each).
// MiniMax S (11-15): no new form kept, no lower score (828): the request's urgent flag held in a named local that only
// carries a constant drops the score to 801 (2791 bytes) and makes the first resource request match retail instruction
// for instruction, but a local holding nothing but a constant is not a shape retail's source can have, so it is not
// kept; the same flag taken from the found entry pointer (983), from the weapon class (1011) or from the result index
// (3574, reading a value never set) are worse.  The second request's mode copied into a named local and the mode read
// through its own address both give 828 (same code), the per-pass candidate declared at function scope gives 926 (2825
// bytes), and the permuter's best (774) swaps the lookup's key and size arguments, so it is not kept either.  The frame
// still gives iterator_mode the dead found_mode slot (F+0x44) where retail puts the per-pass candidate and keeps
// iterator_mode at F+0x00, so retail's result shorts sit at F+0xc and F+0xe while ours sit at F+0x08 and F+0x0a, and
// retail's EBP zero carrier in the second request is still missing.
// MiniMax D (11-15): no new form, no lower score (828): the first difference is still the NONE compare, where retail loads
// the compared argument into edx and keeps the computed -1 in ecx while this build loads the argument into ecx and keeps
// -1 in edx; that rides on the frame homes, where retail's result sits four bytes higher than ours and retail's third
// resolved output sits in the frame while ours is homed in the incoming argument slot, so every later row pairs with the
// wrong row; the iterator call, the sorted lookup and the two resource requests are unchanged.
// MiniMax G (11-14): no new form, no lower score (828): the NONE compare still loads the compared argument into ecx
// where retail loads it into edx and keeps the computed -1 in ecx, and the result's and the three resolved outputs'
// frame homes still differ from retail's.
// M3 lane 4 r260 (h2m fast with the twin, 0x1dc790, 0x1dc8c0, 0x1ddb90, 0x1ddc70, 0x1ddd00, 0x1dd9d0 and 0x1db120, all
// but the twins MATCH; control 812, aligned 318; body unchanged; the three MiniMax paragraphs that sat above the score
// line are the ones just above this entry, moved, nothing removed). Entry reading from the allocator's ledger: the
// weapon_class argument is one candidate over the entry and the setup block (30: its compare 2 x 9 candidates, its store 2 x 6) and
// the NONE constant another over the same two blocks (27: one counted store in the entry, the compare and the second
// word store count nothing, the three output defaults 3 x 6), so the argument colours first and takes ECX; retail has
// the constant in ECX in the entry only, the argument in EDX, the mode key loaded into ECX at the top of the setup block
// and a second `or eax, -1` for the output defaults. A forced EDX for the argument moves the first difference to +0x18
// but raises the count (958), so the pair is not the root by itself. Forms: the iterator's mode from a block-local copy
// of the parameter 812 (same code); the iterator's zero stores first and its keys in class, type, mode order 961; the
// entry test written `NONE != weapon_class` 812 (same code); the result declared with an explicit default value 812
// (same code); the first request's mode read from the iterator's field 822.
// Class/NONE allocation and the resolved-mode and candidate homes still differ.
// Read-only record, fixed pointer, both, each of the four lookup bindings in its test,
// and an untyped lookup result until the record read: 812 each. NOT kept: the pointer
// forms collapse to the same allocation at retail length.
// Resolved mode, class and type initialized beside their own requested keys, seven
// subsets, then all three after cursor initialization: 812 each. The class and NONE
// registers still exchange, and the resolved-mode and candidate homes still differ.
// Clear step and cache together after keys, after graph, before graph or before
// resolved defaults: 812/811/812/812. Clear only the two cache entries with a
// separate step assignment at those points: 919 each. NOT kept: the first
// difference stays +0x4, the best form gains one, and the pair clear adds 12 bytes.
// On a missing name clear the graph word and retain the already invalid index.
// Whole id, miss-first continuation, member stores, or conditional graph word:
// 993/993/968/991 with result test, 1020/1029/1053/1053 with iterator test.
// NOT kept: scores rise, candidate and mode homes differ, and five forms disturb callers.
// M3 lane GB r7 (fast with 0x1db170 and 10 matched peers, all MATCH unless noted; control 812, al=578; 24 twin trials;
// body unchanged): `mode_reference = &mode` 812, + 0x1dc8c0 iterator order 812 (al=571), + two-caller `graph_named_entry_find`
// 812 (al=571); flag-free `while`/`for` with `break` + early no-result return 1056, single exit 1049, early weapon_class+
// no-result returns 998, `while ((entry = iterate(...)) != NULL)` with `graph_named_entry_find` 1049. On GB4's 750 lead
// (al=83): `mode_reference`, `graph_named_entry_find`, `bool searching = true` all 750. On grouped 732 lead (+0x2d1,
// al=84): `mode_reference`, `animation_id.index != NONE`, `bool searching = true`, `long found = NONE`, `self = this`,
// `graph_named_entry_find`, `urgent = (out.id.index != NONE)` all 732; `out.m/c/t` after iterator 749; + early no-result
// return 750; flag-free break/do-while/`while (out.id.index == NONE && entry)` 1075/1034/1097; guarded inheritance loop
// in `graph_resources_request` 1012 (loses 0x1dc8c0/0x1ddd00).
// Shared resolved key captures for output stores and second request: mode, class, mode/class,
// type, mode/type, class/type, all at their stores, and all before the first store: 812 each.
// The resolved mode still takes the expired argument home.
// Attempt index seeded from the unresolved result before lookup, after it or on a
// miss. Copy the unresolved id and clear its graph word at those three points.
// Compare the carried unresolved word at the latch with default or copied
// candidate: 973/978/1005/945/1003/918/988/927. NOT kept: all raise the score. The latch
// forms reserve 0x30, and the candidate and resolved-mode homes still differ.
// Last attempt retained through search with a single result copy at search exit or after optional
// outputs, reset before lookup, only on miss, or by conditional selection: 923/1036/1012/923/1036/1012/992/992.
// The final two forms construct the result from that attempt with a do-while or pretest.
// NOT kept: the frame grows and every form exceeds retail's length and the opening score.
// The class/NONE registers, resolved-key homes and candidate slot remain open.
// M3 lane 7 r230 (h2m fast, both twins together with 0x1dc790, 0x1dc8c0 and 0x1dd9d0, all MATCH; control 812 each): the
// per-pass candidate declared after the lookup pointer 812; the lookup pointer declared once beside the entry pointer
// 812; the entry pointer declared ahead of the iterator and the outputs 812; the lookup pointer declared in the `if`
// condition 812 (same code each); the three output stores after 0x1dd9d0 and both requests 1037 (2846 B). A
// forced-ranking search (diagnostic, 16 decisions) found no single decision below 812. Body unchanged.
// AO r5 (fast, both twins with 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x1ddb90, 0x1ddc70, 0x1ddd00, 0x2963f0, all MATCH): the result
// value-initialised 812; the per-pass candidate value-initialised 812 or copy-initialised from the result 987; the iterator
// stored graph/step/entries then keys on the do-while 812; the outputs declared after the entry pointer 812; the iterator
// declared after the outputs 812; the entry pointer declared at its iterate call 812 (same code each); one `return result;`
// after the block 1040 (2857 B).
// M3 lane 4 r266 (H2M_FAST, both twins with 0x1dc790, 0x1dc8c0, 0x1dd9d0 and 0x2963f0, MATCH unless noted; control 812
// each). Read from the frame packer: iterator_mode has 11 references (the two inlined requests read it at each use), so it
// is packed first and takes found_mode's dead argument home; the candidate (5) gets a frame cell. Retail's layout (mode,
// class, type outputs at F+0/+4/+8, result F+0xc, candidate in found_mode's home) needs the mode output lighter than the
// candidate. Lane 7 r146's capture of found_mode inside the iterate callee (its ANY_NAME store through the pointer's own
// address, a match-only form in that matched callee) re-measured 804 on both twins (2825 B): iterator_mode then has 4
// references, a copy of it carries the request's uses, but EBP takes found_weapon_class (retail: found_mode) and the
// candidate shares found_weapon_class's dead home; the outputs pack class, type, result, mode. The same capture of
// mode+class 830 (2853 B; 0x1dc8c0 56), mode+type 1009 (2806 B; 0x2963f0 106, 0x1dc790 93), all three 1043 (2854 B);
// the mode capture with the outputs declared type, class, mode 804, that order alone 812 (same code each). Body unchanged.
// M3 lane 5 r253 (fast screen with 0x2963f0, 0x1dc790, 0x1dc8c0 and 0x1dd9d0, all MATCH; control 812 each). Read from
// the register allocator: the second request's mode reads form one candidate over the direct kinds and the inheritance
// loop (priority -369, never coloured, so `this` takes EBP there), where retail holds a separate mode value in EBP for
// kinds 1-4 and reads the output's home in the loop. With 0x2963f0 reading found_mode through its own address (lane 7
// r146's match-only probe, 804) the mode output drops to 4 references, but the found-mode test and store blocks then
// count one candidate fewer, so found_mode ranks -39 against found_weapon_class's -38 and loses EBP to it. Forms on the
// probe: the mode copied into a named local after the loop for the found_mode store and the second request 1008 (2837
// B: found_mode takes EBP again, but the copy outranks the request's table temp and takes found_mode's dead home); the
// copy for the second request only 1008; 0x1dc790's found-flag loop 997; with the copy 997. A forced-ranking search on
// the probe (16 decisions) found nothing below 804. Body unchanged.
// M3 lane 12 r197 (fast screen with the twin 0x1db170, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x2963f0, 0x1ddc70 and 0x1ddd00, all MATCH; control
// 812; body unchanged). Allocator reading of the second request's direct kinds: the found mode gets its own piece there
// (four reads, -52) and so does the shared mode-table address (-49, later tie); the table piece takes EBX first and `this`
// takes EBP (EBX is held from the inheritance loop's head by the inherited graph), so the mode piece stays in memory.
// Retail gives `this` EBX and the mode EBP there and reads the table from memory. That one ranking sets the frame: with
// the mode in a register its four reads become one and the table gains four, so the table (10 references) packs ahead of
// iterator_mode (8) into found_mode's dead home and the candidate joins it, which is retail's layout. A forced-ranking
// search that only lifts the mode piece above the table piece gives 789 (instruction distance 1049 -> 461). Forms: the
// matched siblings' found-flag loop with one return 755 (re-measured, first difference +0x1c: entry, loop and output
// stores then follow retail's code except the frame; a flag form, held as a lead); on it the three found keys copied
// into named locals before the 0x1dd9d0 call 755 (same code); the second request on the iterator's graph field 884;
// the kinds helper without its redundant flag test 755 (same code); the iterator set by an aggregate initialiser 769.
// On the flag form a forced-ranking search that leaves the table piece uncoloured gives 743 with retail's frame (distance
// 928 -> 401); left there: the EBP zero of both requests' fifth kind and inheritance start, and `this` and the mode
// exchanged between EBX and EBP in the second request.
// M3 lane GA r36 (`--fast` with twin 0x1db170 and 10 matched peers 0x1dc790..0x1cc3f0, all MATCH unless noted; control
// 812, 2825 B, al=140, mk=74; 43 valid twin trials, identical counts to 0x1db170): removing upfront `result = NULL` from
// graph_weapon_type_get and graph_inherited_get 810/767/758 on 812/750/732 (breaks 5 peers); direct urgent-only request
// helper 1007/965/919 (breaks 5 peers; with `long found = NONE` 965/919; with early no-result 989); cached
// inheritance_count 818/781/788 (mk=52 on 732, breaks 0x1dc8c0/0x1cc3f0); `i = 0` before kinds + while 993/967/800 (no
// EBP zero); paired request helper 812/750/732; explicit kinds + inheritance loop 750/732; inline named lookup helper
// 812/750; iterator_init helper 732; c_type_709360 body ctor 732; retail TU order 812; three returns on 750/812 772
// (2805 B, +0x1c)/1011; do-while + early no-result + lookup helper 1016; `bool found = (result.index != NONE)`
// 755/750/1104; no-flag while on 750/732 750/1097; non-const `other = (result.index == NONE)` 2528-3250; diagnostic
// `memset` iterator zeros 1007/764. Body unchanged.
// M3 lane 12 r200 (H2M_FAST with the twin, 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x2963f0, 0x1ddc70 and 0x1ddd00, all MATCH;
// control 812 each, difflib-aligned 578). Retail ends in three epilogues (request path, `result.index == NONE` path and
// the `weapon_class == NONE` path, which reads the default result from its home) where ours has two, keeps the loop's
// result in ECX across the three output stores and compares `result.index` against memory. Forms, each on both twins
// with the same counts: an extra `return result;` closing the request block 1011 (2837 B); the per-pass candidate
// declared first in the do body 980 (2837 B), declared after the lookup call 1011 (2837 B); the three outputs declared
// ahead of the iterator 812 (same code); the lookup under `if (weapon_type_entry)` with `while (weapon_type_entry &&
// result.index == NONE)` 812 (same code). Body unchanged.
// M3 lane 11 r181 (fast screen, both twins with 0x1dc790, 0x1dc8c0, 0x1dd9d0, 0x2963f0, 0x1ddc70 and 0x1ddd00, all MATCH;
// control 812 each; body unchanged). On lane GB r4's lead (the found-flag loop and an early `return result;` when nothing
// is found, re-measured 750 at 2825 B): the flag declared first in the block 750, the iterator declared after the three
// outputs 750 (same code each); the early exit testing the flag instead of the result's index 1056 (2871 B); both of the
// first and third 1037 (2855 B). On main: the entry pointer declared at function scope 812 (same code).
// M3 lane 5 r261 (H2M_FAST with the twin 0x1db170, 0x1dc790, 0x1dc8c0, 0x1dd9d0 and 0x2963f0, all but the twins MATCH each
// run; control 812 each). Allocator reading re-taken on this body: in the first request `this` has a piece that ends
// ahead of that request's inheritance loop and takes EBX, with the mode in EBP; in the second request `this`'s piece
// runs on into the entry test of the inheritance loop, where the inherited graph's result already holds EBX, so `this`
// takes EBP there, the shared mode-table address takes EBX and the mode stays in memory. Forms: the 0x1dd9d0 call
// after both requests (a diagnostic for a later use of `this`; retail calls it first) 986 at 2851 B on both twins; one
// inline body for both twins behind thin members, the per-type sorted array picked by a member pointer 812, by its
// byte offset 812, by a selector flag 812, with the graph taken by reference 812, and with only this function through
// the shared body 812 (each the same code as the two written-out bodies). Body unchanged.
// M3 lane 8 r256 (fast screen with 0x1dc790, 0x1dc8c0 and 0x2963f0, all MATCH; control 812). Retail's search loop is
// not rotated (the found test `jne` to the exit and a `jmp` back to the iterate call) and keeps the animation id in
// found_mode's dead argument home. Forms: the iterator filled in the matched 0x1dc790's order (graph, step, both
// entries, then the three keys) 812 (same code); the animation id declared ahead of the loop and reset each
// pass 947 (2837 B); the id picked by a ternary straight into the result 963; the id declared after the lookup call
// 1011 (2837 B); the entry pointer declared at its iterate call inside the loop 812 (same code). Body unchanged.
// Deferred rejected graph on iterator exhaustion. Default candidate, conditional candidate, direct hit,
// three-way name test, with result- and entry-tested traversal: 1029/1058/1020/1020/1059/1103/1051/1051. The
// class/NONE registers and the candidate and resolved-mode homes differ.
// M3 lane 4 r281, HELD LEAD (held as a patch, this body unchanged): with the sorted-array search 0x1dd560
// (src/sorted_array.cpp) built with link-time code generation (/GL- dropped, its result in a local of its own, the
// search still matching) this function is 354 in the fast, plain and full checks, since it is then compiled knowing
// what the search writes and leaves alone; 0x113980 matches with it. The full check then loses the layout flipper
// 0x24cf66 (2) and 0x41640 (4), so the search's file is as on main and this function stays 812.
// Isolating the type search on an initialized iterator returned the id at 1029,
// filled it at 1029, returned the record at 1021, or reported validity at 1054.
// Constructing the iterator in those searches gave 1062/1086/1062/1068.
// All eight lost 0x1cb230. Expanding both id searches gave 989 and expanding
// the validity search gave 1011. Seeking the next named entry in the body
// gave 1003 and scanning each type range separately gave 1048.
// @retail 0x1dbc80
c_type_709360 s_graph_tag::overlay_get(long mode, long weapon_class, long weapon_type, long set, long *found_mode,
	long *found_weapon_class, long *found_weapon_type)
{
	c_type_709360 result;

	if (weapon_class != NONE)
	{
		s_graph_weapon_type_iterator iterator;
		long iterator_mode = NONE;
		long iterator_weapon_class = NONE;
		long iterator_weapon_type = NONE;
		s_graph_weapon_type *weapon_type_entry;

		iterator.graph = this;
		iterator.mode = mode;
		iterator.weapon_class = weapon_class;
		iterator.weapon_type = weapon_type;
		iterator.step = 0;
		iterator.mode_entry = NULL;
		iterator.class_entry = NULL;
		do
		{
			weapon_type_entry = graph_weapon_type_iterate(&iterator, &iterator_mode, &iterator_weapon_class,
				&iterator_weapon_type);
			if (!weapon_type_entry)
				break;
			c_type_709360 animation_id;
			s_graph_named_animation *named = (s_graph_named_animation *)function_1dd560(
				(s_sorted_array *)&weapon_type_entry->overlay_count, set, sizeof(s_graph_named_animation));

			if (named)
			{
				animation_id = named->animation_id;
			}
			result = animation_id;
		} while (result.index == NONE);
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
			function_1dd9d0(this, result);
			graph_resources_request(this, mode, weapon_class, weapon_type, true, false);
			graph_resources_request(this, iterator_mode, iterator_weapon_class, iterator_weapon_type, true, false);
		}
		return result;
	}
	return result;
}

// @retail 0x1dc8c0
c_type_709360 s_graph_tag::transition_find(long mode, long weapon_class, long weapon_type, long name, char a, char b,
	long c, long d, char e, char f, char g)
{
	c_type_709360 result;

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
				function_1dd9d0(this, result);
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
