/* port/graphics/graphics_files.c: the small files the device keeps for itself: where they lie, how a new
   one takes an old one's place, and the sums that say whether one is whole. */

#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>

#include "graphics_core.h"

/* port/runtime/paths.c: the port's own folder, 0 when it has a name */
int port_root_folder(char *folder, size_t size);

int port_own_file(char *out, size_t room, char const *name)
{
	size_t length;
	if (port_root_folder(out, room) != 0)
		return 0;
	length = strlen(out);
	return (size_t)snprintf(out + length, room - length, "/%s", name) < room - length;
}

int port_file_replace(char const *written, char const *path)
{
	if (rename(written, path) == 0)
		return 1;
	remove(written);
	return 0;
}

uint32_t port_hash32(uint32_t hash, void const *bytes, size_t count)
{
	unsigned char const *at = bytes;
	for (; count; count--, at++)
		hash = (hash ^ *at) * 16777619u;
	return hash;
}

uint64_t port_hash64(uint64_t hash, void const *bytes, size_t count)
{
	unsigned char const *at = bytes;
	for (; count >= 8; count -= 8, at += 8)
	{
		uint64_t word;
		memcpy(&word, at, 8);
		hash = (hash ^ word) * 0x100000001b3ull;
		hash ^= hash >> 29;
	}
	for (; count; count--, at++)
		hash = (hash ^ *at) * 0x100000001b3ull;
	return hash;
}
