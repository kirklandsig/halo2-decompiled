// @flags /O2 /GL- /GX
// A change to the collision filter can enable or disable a child without changing which
// bounds overlap. The tree agent keeps the same keys and updates the agent for each one.
// The sort and the temporary array below serve the merge of old and new children,
// physlib_child_agents_rebuild in physlib_tree_agent.cpp.
#include "physlib_bounded_pair_agent.h"
#include "physlib_tree_agent_filter.h"
#include "physlib_empty_agent_singleton.h"

// The tree agent creates agents for newly accepted children and refreshes those still accepted.
// Each new agent shares the pair's contact manager. Rejected children use the shared empty agent.
// @retail 0x2e9210
void c_physlib_bounded_pair_agent::physlib_tree_agent_update_filter(s_physlib_tree_type_view **other, s_physlib_tree_body_view const *tree_body, s_physlib_tree_filter_context const *context)
{
	s_physlib_tree_child_buffer buffer;
	s_physlib_tree_child_body child;
	s_physlib_tree_child_collection const *collection =
		(s_physlib_tree_child_collection const *)tree_body->shape->inner;
	for (long i = 0; i < elements.size; i++)
	{
		s_physlib_tree_type_view const *child_shape = collection->child(elements.data[i].key, &buffer);
		child.parent = tree_body;
		child.placement = tree_body->placement;
		child.key = elements.data[i].key;
		child.shape = (long)child_shape;
		if (context->filter->accept(context, other, tree_body, collection, elements.data[i].key).value)
		{
			s_physlib_tree_child_agent *agent = (s_physlib_tree_child_agent *)elements.data[i].agent;
			if ((s_physlib_empty_agent_storage *)agent == physlib_get_empty_pair_agent())
			{
				long child_contact_manager = contact_manager;
				s_physlib_tree_agent_dispatcher *table = context->dispatcher;
				long other_type = (*other)->type();
				long child_type = ((s_physlib_tree_type_view *)child.shape)->type();
				s_physlib_tree_child_factory handler = table->handlers[other_type][child_type];
				s_physlib_child_agent_entry *destination = &elements.data[i];
				destination->agent = handler(other, &child, context, child_contact_manager);
			}
			else
			{
				agent->refresh(other, &child, context);
			}
		}
		else
		{
			s_physlib_tree_child_agent *agent = (s_physlib_tree_child_agent *)elements.data[i].agent;
			if ((s_physlib_empty_agent_storage *)agent != physlib_get_empty_pair_agent())
			{
				agent->release();
				s_physlib_child_agent_entry *destination = &elements.data[i];
				destination->agent = (long)physlib_get_empty_pair_agent();
			}
		}
	}
}

// Sorts keys[low] to keys[high] in ascending order, as the merge with the old agent list needs.
// Both ends of the range are inclusive.
// @retail 0x2e9360
void __cdecl physlib_child_keys_sort_range(unsigned long *keys, int low, int high, s_physlib_child_key_order order)
{
	int j = high;
	int i = low;
	unsigned long pivot = keys[(low + high) >> 1];
	do
	{
		while (keys[i] < pivot)
		{
			i++;
		}
		while (pivot < keys[j])
		{
			j--;
		}
		if (j >= i)
		{
			if (j != i)
			{
				// The alignment gives the function the stack frame of the original.
				__declspec(align(16)) unsigned long swap = keys[j];
				keys[j] = keys[i];
				keys[i] = swap;
			}
			j--;
			i++;
		}
	} while (i <= j);
	if (low < j)
	{
		physlib_child_keys_sort_range(keys, low, j, order);
	}
	if (i < high)
	{
		physlib_child_keys_sort_range(keys, i, high, order);
	}
}

// Reserves size bytes on the allocator's temporary stack and returns the start of the block.
// If the stack has too little space, allocate_stack_overflow supplies a block elsewhere.
inline void *physlib_stack_area_allocate(long size)
{
	c_physlib_memory_allocator *memory = g_physlib_block_allocator;
	long free = memory->stack_free;
	if (size > free)
	{
		return memory->allocate_stack_overflow(size);
	}
	char *block = memory->stack_cursor;
	memory->stack_cursor = block + size;
	memory->stack_free = free - size;
	return block;
}

// Reserves the temporary array of child agents in which the merge builds the new list.
// The stack allocation rounds the space for 12-byte entries up to a multiple of 16 bytes.
// The unowned flag keeps the base array from freeing the stack block.
// @retail 0x2e93e0
s_physlib_stack_child_agents::s_physlib_stack_child_agents(long capacity)
{
	void *block = physlib_stack_area_allocate((capacity * sizeof(s_physlib_child_agent_entry) + k_physlib_stack_alignment_mask) & ~k_physlib_stack_alignment_mask);
	data = (s_physlib_child_agent_entry *)block;
	capacity_and_flags = capacity | k_physlib_array_unowned_flag;
	stack_block = (s_physlib_child_agent_entry *)block;
	stack_capacity = capacity;
}

// Gives the block back to the allocator's stack. It belongs there even if the array has grown into
// a larger block, which the base destructor frees.
// @retail 0x2e9480
s_physlib_stack_child_agents::~s_physlib_stack_child_agents()
{
	g_physlib_block_allocator->release_stack(stack_block, (stack_capacity * sizeof(s_physlib_child_agent_entry) + k_physlib_stack_alignment_mask) & ~k_physlib_stack_alignment_mask);
}
