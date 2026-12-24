/* Leave the two fixed graphics views and the game's physical addresses
   free until the runtime takes them. Prefer the upper half for everything
   that can use it. The game's signed block limit needs the lower half. */
#ifndef PORT_APP_SPACE_H
#define PORT_APP_SPACE_H
#include <stdint.h>
#include <stdio.h>
#include <sys/mman.h>

/* Grow on demand. Even the largest allocation may need the next
   power of two for the block header. */
#define PORT_HEAP_GRAIN (1ul << 20)
#define PORT_HEAP_BLOCK_MAX (512ul << 20)
#define PORT_STACK_MIN 0x20000ul
#define PORT_STACK_MAX (4ul << 20)
#define PORT_STACK_DEFAULT (1ul << 20)
#define PORT_STACK_STEP 0x10000ul

/* Both the standalone program and the app round low stacks to the
   same boundary and leave one step below or between stacks as a guard. */
static inline size_t port_stack_size(size_t requested)
{
	if (requested < PORT_STACK_MIN || requested > PORT_STACK_MAX)
		return PORT_STACK_DEFAULT;
	return (requested + PORT_STACK_STEP - 1) & -PORT_STACK_STEP;
}

typedef int port_reserve_at(uintptr_t, size_t);

static inline uintptr_t port_find_space(size_t size, port_reserve_at *take)
{
	static const uintptr_t ranges[][2] = {
		{0x84000000, 0xf3144000}, {0xf4000000, 0x100000000},
		{0x10000, 0x80060000}
	};
	/* First skip quickly across a large occupied range. Return for
	   the smaller gaps on the second pass, even without /proc. */
	static const uintptr_t steps[] = {0x100000, 0x4000};
	for (unsigned pass = 0; pass < sizeof(steps) / sizeof(*steps); pass++)
		for (unsigned i = 0; i < sizeof(ranges) / sizeof(*ranges); i++)
			for (uintptr_t at = ranges[i][0]; at + size <= ranges[i][1]; at += steps[pass])
				if (take(at, size))
					return at;
	return 0;
}

/* No paths, file offsets or permissions in the map sent back to the app.
   Keep enough room for the reason and the end of the run. */
static inline void port_low_map_text(char *text, size_t size)
{
	FILE *maps = fopen("/proc/self/maps", "r");
	char line[1024];
	size_t used = snprintf(text, size, "\nlow map (hex start+bytes)%s", maps ? "" : " unavailable");
	if (!maps)
		return;
	while (fgets(line, sizeof(line), maps))
	{
		unsigned long start, end;
		if (sscanf(line, "%lx-%lx", &start, &end) != 2 || start > UINT32_MAX || end <= start)
			continue;
		if (used + 20 >= size)
		{
			snprintf(text + used, size - used, " ...");
			break;
		}
		if (end > 0x100000000ul)
			end = 0x100000000ul;
		used += snprintf(text + used, size - used, " %lx+%lx", start, end - start);
	}
	fclose(maps);
}
#endif
