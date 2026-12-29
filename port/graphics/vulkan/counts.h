/* port/graphics/vulkan/counts.h: counts of the backend's work, for the notes beside a frame file and for the tests
   (graphics_test_calls.h and graphics_vulkan.h say what each number of a list is).
   port_vulkan_computes reports queue support for compute shaders.
   Part of graphics_vulkan.c. */

/* Copy a complete counter array while the backend holds its values steady. */
PORT_VK_INLINE void port_vk_copy_counts(void *counts, void const *source, size_t bytes)
{
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, source, bytes);
	pthread_mutex_unlock(&port_vulkan_lock);
}

void port_vulkan_submit_counts(unsigned long counts[3])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_submits_unwaited;
	counts[1] = port_vk_fence_waits;
	counts[2] = port_vk_window_frames;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* In order, texture comparisons, differences found, comparisons skipped because the
   texture is current in this epoch, and bytes held in the saved copies. */
void port_vulkan_texture_compare_counts(unsigned long counts[4])
{
	int i;
	pthread_mutex_lock(&port_vulkan_lock);
	memcpy(counts, port_vk_compare_count, sizeof(port_vk_compare_count));
	counts[3] = 0;
	for (i = 0; i < port_vk_texture_top; i++)
		counts[3] += port_vk_textures[i].kept_size;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* In order, byte images created, four-float images created, byte images filled and
   failed attempts to stage texels as bytes. The lighter path can retry with rounded bytes. */
void port_vulkan_texture_byte_counts(unsigned long long counts[4])
{
	port_vk_copy_counts(counts, port_vk_byte_counts, sizeof(port_vk_byte_counts));
}

/* In order, texture table capacity, highest slot reached plus one,
   peak image bytes and textures evicted to make room. */
void port_vulkan_texture_room_counts(unsigned long long counts[4])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = (unsigned long long)port_vk_texture_rooms();
	counts[1] = (unsigned long long)port_vk_texture_top;
	counts[2] = port_vk_room_counts[0];
	counts[3] = port_vk_room_counts[1];
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* In order, images of fours created and the number of times such images were filled.
   Each texel of an image of fours packs the bytes of the four neighboring texels used for
   a filtered read (texel_formats.h). */
void port_vulkan_texture_four_counts(unsigned long long counts[2])
{
	port_vk_copy_counts(counts, port_vk_four_counts, sizeof(port_vk_four_counts));
}

/* Combined shader and pipeline counts, in order, for lookups, entries skipped
   because their hashes differ and entries with matching hashes. */
void port_vulkan_lookup_counts(unsigned long long counts[3])
{
	port_vk_copy_counts(counts, port_vk_lookups, sizeof(port_vk_lookups));
}

/* counts[0..1] give texture comparisons and bytes compared.
   counts[2..5] give target comparisons, depth comparisons among them,
   target comparisons that found changes and total target bytes compared. */
void port_vulkan_memory_compare_counts(unsigned long long counts[PORT_COMPARED_COUNTS])
{
	port_vk_copy_counts(counts, port_vk_memory_compares, sizeof(port_vk_memory_compares));
}

/* target_copies.h indexes port_vk_depth_reads_of by whether the draw asks for raw depths. */
enum { PORT_VK_PACKED_DEPTH = 0, PORT_VK_RAW_DEPTH = 1 };

/* Depth buffers converted to colour textures on the card, then reads left to video memory. */
void port_vulkan_depth_colour_counts(unsigned long counts[2])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_depth_read_counts[PORT_VK_READ_WORDS].made;
	counts[1] = port_vk_depth_read_counts[PORT_VK_READ_WORDS].left;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* whether the host device's queue runs compute shaders: not every one does */
int port_vulkan_computes(void)
{
	return port_vulkan_state > 0 && port_vk_queue_computes;
}

/* depth images parked with their words carried on the host
   device (no copy back) */
unsigned long port_vulkan_depth_carried(void)
{
	unsigned long count;
	pthread_mutex_lock(&port_vulkan_lock);
	count = port_vk_depth_carried;
	pthread_mutex_unlock(&port_vulkan_lock);
	return count;
}

/* Reports how the backend supplies depth textures.
   counts[0] counts conversions to raw shadow map depths on the host device.
   counts[1] counts raw depth reads that go through video memory.
   counts[2] counts reads that reuse raw depths from an earlier draw because
   the shadow map is unchanged.
   counts[3] counts reads that reuse depth buffer words from an earlier draw. */
void port_vulkan_shadow_raw_counts(unsigned long counts[4])
{
	pthread_mutex_lock(&port_vulkan_lock);
	counts[0] = port_vk_depth_read_counts[PORT_VK_READ_RAW].made;
	counts[1] = port_vk_depth_read_counts[PORT_VK_READ_RAW].left;
	counts[2] = port_vk_depth_read_counts[PORT_VK_READ_RAW].again;
	counts[3] = port_vk_depth_read_counts[PORT_VK_READ_WORDS].again;
	pthread_mutex_unlock(&port_vulkan_lock);
}

/* The seven counts follow the PORT_CARRY_ enum in carried_ranges.h, from PARKED through TURNS. */
void port_vulkan_carry_counts(unsigned long counts[PORT_CARRY_COUNTS])
{
	port_vk_copy_counts(counts, port_vk_carry_count, sizeof(port_vk_carry_count));
}
