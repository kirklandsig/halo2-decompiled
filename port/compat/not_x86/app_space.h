/* Finds space below 4 GB for the app's game image, heap and stacks.
   It skips the game's fixed physical and graphics addresses and prefers the upper half
   so the game can allocate virtual memory in the lower half.
   It also describes the mappings below 4 GB for reports when the search fails. */
#ifndef PORT_APP_SPACE_H
#define PORT_APP_SPACE_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>

/* Grow on demand. Even the largest allocation may need the next
   power of two for the block header. */
#define PORT_HEAP_GRAIN (1ul << 20)
#define PORT_HEAP_BLOCK_MAX (512ul << 20)
#define PORT_STACK_MIN 0x20000ul
#define PORT_STACK_MAX (4ul << 20)
#define PORT_STACK_DEFAULT (1ul << 20)
#define PORT_STACK_STEP 0x10000ul

/* The game's physical memory and the first view of the graphics memory */
#define PORT_GAME_PLACE 0x80060000ul
#define PORT_GAME_PLACE_END 0x84000000ul

/* The second view of graphics memory, rounded out to 16 KB pages. */
#define PORT_GRAPHICS_SECOND_VIEW 0xf3144000ul
#define PORT_GRAPHICS_SECOND_VIEW_END 0xf4000000ul

/* Rounds the usable stack size up to a whole step or returns the default for requests
   outside the limits. Callers allow a separate guard step. */
static inline size_t port_stack_size(size_t requested)
{
	if (requested < PORT_STACK_MIN || requested > PORT_STACK_MAX)
		return PORT_STACK_DEFAULT;
	return (requested + PORT_STACK_STEP - 1) & -PORT_STACK_STEP;
}

/* Return 1 if mmap reserves inaccessible pages at the requested address.
   Release any mapping elsewhere and return 0 on failure.
   An address hint works even on kernels that lack MAP_FIXED_NOREPLACE.
   Never replace a neighboring mapping, even in the test. */
static inline int port_reserve_exact(uintptr_t at, size_t size)
{
	void *room = mmap((void *)at, size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
	if (room == (void *)at)
		return 1;
	if (room != MAP_FAILED)
		munmap(room, size);
	return 0;
}

typedef int port_reserve_at(uintptr_t, size_t);

/* Return the first address that take reserves, or zero if none fits.
   take returns nonzero when it reserves size bytes at the proposed address. */
static inline uintptr_t port_find_space(size_t size, port_reserve_at *take)
{
	static const uintptr_t ranges[][2] = {
		{PORT_GAME_PLACE_END, PORT_GRAPHICS_SECOND_VIEW},
		{PORT_GRAPHICS_SECOND_VIEW_END, 0x100000000},
		{0x10000, PORT_GAME_PLACE}
	};
	/* Try at 1 MB intervals first, then look in the gaps at each
	   16 KB boundary. Both passes work without reading /proc. */
	static const uintptr_t steps[] = {0x100000, 0x4000};
	for (unsigned pass = 0; pass < sizeof(steps) / sizeof(*steps); pass++)
		for (unsigned i = 0; i < sizeof(ranges) / sizeof(*ranges); i++)
			for (uintptr_t at = ranges[i][0]; at + size <= ranges[i][1]; at += steps[pass])
				if (take(at, size))
					return at;
	return 0;
}

/* Copies the Java mapping's name after "[anon:dalvik-" from a /proc/self/maps line.
   It accepts only lowercase letters, spaces and hyphens to keep paths out of the log. */
static inline int port_java_range(const char *line, char *name, size_t size)
{
	static const char owner[] = "[anon:dalvik-";
	const char *from = strstr(line, owner);
	if (!from)
		return 0;
	from += sizeof(owner) - 1;
	size_t length = strspn(from, "abcdefghijklmnopqrstuvwxyz -");
	if (from[length] != ']' || length >= size)
		return 0;
	memcpy(name, from, length);
	name[length] = 0;
	return 1;
}

#define PORT_JAVA_NAME_MIN_BYTES (16ul << 20)

/* Write the start address and byte count of each mapping below 4 GB in hex.
   Include the Java heap name for large Java mappings. Omit paths, file offsets
   and permissions from the report sent to the app. Keep enough room for the
   reason and the end of the run. */
static inline void port_low_map_text(char *text, size_t size)
{
	FILE *maps = fopen("/proc/self/maps", "r");
	char line[1024], name[48];
	/* Eight address digits, up to nine for 4 GB and the separators.
	   sizeof(name) includes the terminating zero. */
	const size_t entry_bytes = sizeof(" ffffffff+100000000()") - 1 + sizeof(name);
	size_t used = snprintf(text, size, "\nlow map (hex start+bytes)%s", maps ? "" : " unavailable");
	if (!maps)
		return;
	while (used < size && fgets(line, sizeof(line), maps))
	{
		unsigned long start, end;
		if (sscanf(line, "%lx-%lx", &start, &end) != 2 || start > UINT32_MAX || end <= start)
			continue;
		if (size - used < entry_bytes)
		{
			snprintf(text + used, size - used, " ...");
			break;
		}
		if (end > 0x100000000ul)
			end = 0x100000000ul;
		used += snprintf(text + used, size - used, " %lx+%lx", start, end - start);
		if (end - start >= PORT_JAVA_NAME_MIN_BYTES && port_java_range(line, name, sizeof(name)))
			used += snprintf(text + used, size - used, "(%s)", name);
	}
	fclose(maps);
}
#endif
