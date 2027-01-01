/* port/graphics/graphics_files.c: file and hash routines shared by the graphics device's caches,
   frame writer and checks. Builds paths in the port's data folder, replaces files
   after writing them and hashes blocks of bytes. */

#define _GNU_SOURCE
#include <stdio.h>
#include <string.h>

#include "graphics_core.h"
#ifndef _WIN32
#include <unistd.h>
#endif

/* port/runtime/paths.c returns 0 when the folder path fits. */
int port_root_folder(char *folder, size_t size);

/* Write the path to name in the port's data folder. Return 1 on success. */
int port_own_file(char *out, size_t room, char const *name)
{
	size_t length;
	if (port_root_folder(out, room) != 0)
		return 0;
	length = strlen(out);
	return (size_t)snprintf(out + length, room - length, "/%s", name) < room - length;
}

/* Each process has one writer per cache. Another process must never truncate
   the file between our close and rename. */
int port_cache_path(char *out, size_t room, char const *path)
{
#ifdef _WIN32
	unsigned long id = port_host_process_id();
#else
	unsigned long id = (unsigned long)getpid();
#endif
	return (size_t)snprintf(out, room, "%s.new.%lu", path, id) < room;
}

/* Rename the completed temporary file to path. Return 1 on success.
   On failure, try to remove the temporary file and return 0. */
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

/* Continue the supplied hash, mixing eight bytes at a time and then
   each remaining byte. The grouping starts afresh on every call. */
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
