// @flags /O2 /Gr /arch:SSE
/* Reads what an animation stores beside its node transforms: how the whole object moves and turns in each
   frame, its position keys, and the nodes that it moves. This file also holds the sound permutation
   history. */
#include "base_definitions.h"
#include <xtl.h>
#include <string.h>
#include "crc.h"
#include "game_state_memory.h"
#include "globals.h"
#include "real_math_types.h"
#include "animation_frame_motion.h"
#include "animation_sampling.h"
#include "layout_checks.h"
#include "animation_graph_lookups.h"

enum { k_sound_permutation_history_size = 0x1880 };

byte *g_sound_permutation_history;
dword g_sound_permutation_history_saved_address;
void *g_sound_permutation_history_allocation;

CHECK_SIZE(s_animation_data_sizes, 0x10);
CHECK_OFFSET(s_animation_data_sizes, animated_data_size, 0xc);
CHECK_SIZE(s_animation_motion_data, sizeof(s_animation_data));
CHECK_OFFSET(s_animation_motion_data, frame_info_type, 9);

struct s_animation_xy_turn
{
	point2f movement;
	real turn;
};
CHECK_SIZE(s_animation_xy_turn, 0xc);

struct s_animation_xyz_turn
{
	vector3f movement;
	real turn;
};
CHECK_SIZE(s_animation_xyz_turn, 0x10);

// Copy the three components as whole dwords to keep the original loads and stores.
PRIVATE __forceinline void animation_copy_movement_vector(vector3f *destination, byte const *source)
{
	((dword *)destination)[0] = ((dword const *)source)[0];
	((dword *)destination)[1] = ((dword const *)source)[1];
	((dword *)destination)[2] = ((dword const *)source)[2];
}

// Reads the translation and turn of one frame. Missing components stay zero.
// Movement records follow both pose data blocks and both sets of node flags.
// @retail 0x20aa70
void s_animation_motion_data::movement_get(vector3f *out, long frame, real *turn)
{
	short index = (short)frame;
	s_animation_data_sizes *header;
	byte *movement;

	*out = *g_real_math_zero_vector3d;
	*turn = 0.0f;
	switch (frame_info_type)
	{
	case _animation_movement_xy:
		header = sizes;
		movement = data + header->static_data_size + header->animated_node_flags_size
			+ index * (long)sizeof(point2f) + header->animated_data_size + header->static_node_flags_size;
		((dword *)out)[0] = ((dword *)movement)[0];
		((dword *)out)[1] = ((dword *)movement)[1];
		break;
	case _animation_movement_xy_turn:
		header = sizes;
		movement = data + header->static_data_size + header->animated_node_flags_size
			+ index * (long)sizeof(s_animation_xy_turn) + header->animated_data_size + header->static_node_flags_size;
		((dword *)out)[0] = ((dword *)movement)[0];
		((dword *)out)[1] = ((dword *)movement)[1];
		*turn = ((s_animation_xy_turn *)movement)->turn;
		break;
	case _animation_movement_xyz_turn:
		header = sizes;
		movement = data + header->static_data_size + header->animated_node_flags_size
			+ index * (long)sizeof(s_animation_xyz_turn) + header->animated_data_size + header->static_node_flags_size;
		animation_copy_movement_vector(out, movement);
		*turn = ((s_animation_xyz_turn *)movement)->turn;
		break;
	}
}

// Averages the movement of all frames. The translation is divided by the frames less one,
// but the turn by all of them. The movement of a single frame stays as it is.
// @retail 0x20ab60
void animation_compute_average_movement(s_animation_motion_data *clip, vector3f *average_movement, real *turn)
{
	byte *movement;
	long i;
	short frame;

	*average_movement = *g_real_math_zero_vector3d;
	*turn = 0.0f;
	// Missing turns and vertical movement count as zero.
	switch (clip->frame_info_type)
	{
	case _animation_movement_xy:
		for (i = 0; i < clip->frame_count; i++)
		{
			s_animation_data_sizes *const &header = clip->sizes;
			signed char flags_size = header->animated_node_flags_size;
			short static_size = header->static_data_size;
			frame = (short)i;
			movement = clip->data + static_size + flags_size
				+ frame * (long)sizeof(point2f) + header->animated_data_size + header->static_node_flags_size;
			average_movement->i = ((point2f *)movement)->x + average_movement->i;
			average_movement->j = ((point2f *)movement)->y + average_movement->j;
		}
		break;
	case _animation_movement_xy_turn:
		for (i = 0; i < clip->frame_count; i++)
		{
			s_animation_data_sizes *const &header = clip->sizes;
			signed char flags_size = header->animated_node_flags_size;
			short static_size = header->static_data_size;
			frame = (short)i;
			movement = clip->data + static_size + flags_size
				+ frame * (long)sizeof(s_animation_xy_turn) + header->animated_data_size + header->static_node_flags_size;
			average_movement->i = ((s_animation_xy_turn *)movement)->movement.x + average_movement->i;
			average_movement->j = ((s_animation_xy_turn *)movement)->movement.y + average_movement->j;
			*turn = ((s_animation_xy_turn *)movement)->turn + *turn;
		}
		break;
	case _animation_movement_xyz_turn:
		for (i = 0; i < clip->frame_count; i++)
		{
			s_animation_data_sizes *const &header = clip->sizes;
			signed char flags_size = header->animated_node_flags_size;
			short static_size = header->static_data_size;
			frame = (short)i;
			movement = clip->data + static_size + flags_size
				+ frame * (long)sizeof(s_animation_xyz_turn) + header->animated_data_size + header->static_node_flags_size;
			average_movement->i += ((s_animation_xyz_turn *)movement)->movement.i;
			average_movement->j += ((s_animation_xyz_turn *)movement)->movement.j;
			average_movement->k += ((s_animation_xyz_turn *)movement)->movement.k;
			*turn += ((s_animation_xyz_turn *)movement)->turn;
		}
		break;
	}

	// Average movement over frame intervals and turn over all frames.
	if (clip->frame_count - 1 > 0)
	{
		average_movement->i /= (real)clip->frame_count - 1.0f;
		average_movement->j /= (real)clip->frame_count - 1.0f;
		average_movement->k /= (real)clip->frame_count - 1.0f;
		*turn /= (real)clip->frame_count;
	}
}

// Reads the position of a frame and its change to the next frame. The change is zero at the
// last frame, and both are zero for an animation without position keys.
// @retail 0x20ad40
void animation_sample_position_key(s_animation_motion_data *clip, vector3f *position_out, vector3f *delta_out, long index)
{
	s_animation_data_sizes *sizes;

	position_out->xyz = *g_real_math_origin3d;
	*delta_out = *g_real_math_zero_vector3d;
	sizes = clip->sizes;
	if (sizes->position_data_size != 0)
	{
		vector3f *keys = (vector3f *)(clip->data + (sizes->movement_data_size + sizes->static_data_size
			+ sizes->animated_node_flags_size + sizes->animated_data_size + sizes->static_node_flags_size));
		*position_out = keys[index];
		if (index + 1 < clip->frame_count)
		{
			delta_out->i = keys[index + 1].i - keys[index].i;
			delta_out->j = keys[index + 1].j - keys[index].j;
			delta_out->k = keys[index + 1].k - keys[index].k;
		}
	}
}

// Add one bit per affected node to dest, preserving the nodes marked by earlier animation layers.
// Static masks contribute only when the animation also contains static data.
// @retail 0x20adf0
void animation_merge_node_flags(s_animation_motion_data *clip, byte *dest)
{
	if (clip->sizes->animated_node_flags_size)
	{
		byte *masks = clip->data + clip->sizes->static_data_size + clip->sizes->animated_data_size
			+ clip->sizes->static_node_flags_size;
		long mask_bytes = clip->sizes->animated_node_flags_size / (long)k_animation_component_count;

		for (long i = 0; i < mask_bytes; i++)
		{
			dest[i] |= masks[i];
			dest[i] |= masks[mask_bytes + i];
			dest[i] |= masks[(long)_animation_component_scale * mask_bytes + i];
		}
	}
	if (clip->sizes->static_node_flags_size)
	{
		if (clip->sizes->static_data_size)
		{
			byte *masks = clip->data + clip->sizes->static_data_size + clip->sizes->animated_data_size;
			long mask_bytes = clip->sizes->static_node_flags_size / (long)k_animation_component_count;

			for (long i = 0; i < mask_bytes; i++)
			{
				dest[i] |= masks[i];
				dest[i] |= masks[mask_bytes + i];
				dest[i] |= masks[(long)_animation_component_scale * mask_bytes + i];
			}
		}
	}
}

// Includes the history size in the game state's allocation size and checksum and saves the address
// of the reserved space. The history itself uses a separate allocation.
// @retail 0x20aee0
void sound_permutation_history_initialize(void)
{
	long size = k_sound_permutation_history_size;
	dword reserved_address = (dword)g_game_state_globals.base_address + g_game_state_globals.cpu_allocation_size;
	g_game_state_globals.cpu_allocation_size += k_sound_permutation_history_size;
	crc32_add_bytes(&g_game_state_globals.allocation_size_checksum, &size, sizeof(size));
	g_sound_permutation_history_saved_address = reserved_address;
	void *memory = VirtualAlloc(NULL, k_sound_permutation_history_size, MEM_COMMIT | MEM_TOP_DOWN, PAGE_READWRITE);
	if (!memory)
	{
		GetLastError();
	}
	g_sound_permutation_history_allocation = memory;
	g_sound_permutation_history = (byte *)memory;
}

// Frees the sound permutation buffer and clears its pointers and game state location.
// @retail 0x20af50
void sound_permutation_history_dispose(void)
{
	if (!VirtualFree(g_sound_permutation_history_allocation, 0, MEM_RELEASE))
	{
		GetLastError();
	}
	g_sound_permutation_history_allocation = NULL;
	g_sound_permutation_history_saved_address = 0;
	g_sound_permutation_history = NULL;
}

// Forgets the permutations that were tried, the last choices and the sound timers, for a new map.
// @retail 0x20af90
void sound_permutation_history_reset(void)
{
	memset(g_sound_permutation_history, 0, k_sound_permutation_history_size);
}
