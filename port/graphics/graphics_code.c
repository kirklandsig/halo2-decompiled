/* port/graphics/graphics_code.c: the finished code of the graphics driver,
   kept from one start of the game to the next.

   A pipeline is asked of the driver, and the driver compiles it: tens of
   milliseconds and more for each, and the first time on a computer the game
   stands still for some of them, whatever was made ahead. There are two
   places the finished code can be kept in, and a driver uses the one or the
   other:

   - a cache object of the interface, whose bytes the program reads out and
     hands back at its next start. graphics_vulkan.c does that; this file
     keeps the bytes in driver-code.bin;
   - a folder of the driver's own. The drivers of the Mesa project (on Linux
     nearly every one but Nvidia's, and the one that draws on the processor)
     keep all their code there and give the object nothing. By default it is
     one folder for every program of the player's, of 1 GB together, where
     another program's code pushes the game's out. port_code_folder gives the
     game a folder of its own, driver-code, before the driver is loaded.

   Both lie in the port's own folder (port/runtime/paths.c), where that is
   there already: this file makes no folder but the one in it.
   HALO2_PORT_DRIVER_CODE=0 turns both off: nothing is read or written, and
   the driver keeps its code where it always does.

   The file's bytes are the driver's own, and a driver handed bytes that are
   not may end the program. So they are given only to the card and the driver
   that made them, whole and unchanged: the head has the card's and driver's
   numbers, the bytes' count and a hash of all of it. A file that fails any
   of it is deleted without a word, since all it could have saved is time. A
   new one is written beside the old one and takes its name when it is
   whole, so a run that is stopped, or a disk that is full, leaves the old
   one. */

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#ifndef _WIN32
#include <unistd.h>
#endif

#include "graphics.h"

/* port/runtime/paths.c: the port's own folder, 0 when it has a name */
int port_root_folder(char *folder, size_t size);

#define PORT_CODE_NAME "halo2 port code\n"
#define PORT_CODE_VERSION 1u
#define PORT_CODE_PATH 1024

struct port_code_head
{
	char name[20];
	uint32_t version;
	struct port_code_card card;
	uint32_t bytes;
	uint32_t hash[2];                    /* of all before it and of the bytes */
};

int port_code_wanted(void)
{
	char const *value = getenv("HALO2_PORT_DRIVER_CODE");
	return !(value && value[0] == '0' && !value[1]);
}

/* a name in the port's own folder, 0 where that has none or it is too long */
static int port_code_place(char out[PORT_CODE_PATH], char const *name)
{
	size_t length;
	if (port_root_folder(out, PORT_CODE_PATH) != 0)
		return 0;
	length = strlen(out);
	return (size_t)snprintf(out + length, PORT_CODE_PATH - length, "/%s", name) < PORT_CODE_PATH - length;
}

static uint64_t port_code_hash_more(uint64_t hash, void const *bytes, size_t count)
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

static void port_code_hash(struct port_code_head const *head, void const *bytes, uint32_t out[2])
{
	uint64_t hash = port_code_hash_more(0xcbf29ce484222325ull, head, offsetof(struct port_code_head, hash));
	hash = port_code_hash_more(hash, bytes, head->bytes);
	out[0] = (uint32_t)hash;
	out[1] = (uint32_t)(hash >> 32);
}

/* whether the bytes begin as the interface says every driver's do, with
   this card's numbers, and hold more than that beginning */
int port_code_whole(struct port_code_card const *card, void const *bytes, size_t size)
{
	uint32_t head[4];
	if (size <= PORT_CODE_DRIVER_HEAD || size > PORT_CODE_BYTES)
		return 0;
	memcpy(head, bytes, sizeof(head));
	return head[0] >= PORT_CODE_DRIVER_HEAD && head[0] < size && head[1] == 1 && head[2] == card->vendor &&
		head[3] == card->device && !memcmp((unsigned char const *)bytes + sizeof(head), card->mark, sizeof(card->mark));
}

/* the bytes kept for this card and its driver, the caller's to free; NULL
   with none, and a file that is not theirs or not whole is gone */
void *port_code_read(struct port_code_card const *card, size_t *size)
{
	char path[PORT_CODE_PATH];
	struct port_code_head head;
	uint32_t hash[2];
	void *bytes = NULL;
	int kept = 0, unread = 0;
	FILE *file;
	*size = 0;
	if (!port_code_wanted() || !port_code_place(path, PORT_CODE_FILE) || (file = fopen(path, "rb")) == NULL)
		return NULL;
	if (fread(&head, 1, sizeof(head), file) == sizeof(head) && !memcmp(head.name, PORT_CODE_NAME, sizeof(PORT_CODE_NAME)) &&
		head.version == PORT_CODE_VERSION && !memcmp(&head.card, card, sizeof(*card)) && head.bytes <= PORT_CODE_BYTES)
	{
		/* (one more is asked for: a longer file is not whole either) */
		bytes = malloc((size_t)head.bytes + 1);
		unread = !bytes;
		if (bytes && fread(bytes, 1, (size_t)head.bytes + 1, file) == head.bytes)
		{
			port_code_hash(&head, bytes, hash);
			kept = !memcmp(hash, head.hash, sizeof(hash)) && port_code_whole(card, bytes, head.bytes);
		}
	}
	fclose(file);
	if (kept)
	{
		*size = head.bytes;
		return bytes;
	}
	free(bytes);
	/* (no memory for it: it may be read next time) */
	if (!unread)
		remove(path);
	return NULL;
}

/* the file goes: the next start begins with none */
void port_code_forget(void)
{
	char path[PORT_CODE_PATH];
	if (port_code_wanted() && port_code_place(path, PORT_CODE_FILE))
		remove(path);
}

/* the bytes of this card and its driver in place of those kept; 0 when they
   are not (the old ones stay) */
int port_code_write(struct port_code_card const *card, void const *bytes, size_t size)
{
	char path[PORT_CODE_PATH], beside[PORT_CODE_PATH];
	struct port_code_head head;
	FILE *file;
	int put;
	if (!port_code_wanted() || !port_code_whole(card, bytes, size) || !port_code_place(path, PORT_CODE_FILE) ||
		!port_code_place(beside, PORT_CODE_FILE ".new"))
		return 0;
	memset(&head, 0, sizeof(head));
	memcpy(head.name, PORT_CODE_NAME, sizeof(PORT_CODE_NAME));
	head.version = PORT_CODE_VERSION;
	head.card = *card;
	head.bytes = (uint32_t)size;
	port_code_hash(&head, bytes, head.hash);
	file = fopen(beside, "wb");
	if (!file)
		return 0;
	put = fwrite(&head, 1, sizeof(head), file) == sizeof(head) && fwrite(bytes, 1, size, file) == size;
	put = fclose(file) == 0 && put && rename(beside, path) == 0;
	if (!put)
		remove(beside);
	return put;
}

/* ---- the driver's own folder ----

   Before the loader is opened, as a driver reads its settings when it is
   loaded. Nothing is touched when the player has any word of their own on
   that store: a folder, a size, or that there is to be none. (Windows: no
   such driver is met there, and under Wine the host's driver reads the
   host's own settings, not the program's.) */
#ifndef _WIN32
extern char **environ;

/* two settings more in the program's environment, in one step: other
   threads read it meanwhile (each file the game opens looks up its folder),
   and the C library's own call may let go of the list they are reading. This
   one is never let go of */
static int port_code_settings(char *first, char *second)
{
	size_t count = 0;
	char **list;
	while (environ && environ[count])
		count++;
	list = malloc((count + 3) * sizeof(*list));
	if (!list)
		return 0;
	if (count)
		memcpy(list, environ, count * sizeof(*list));
	list[count] = first;
	list[count + 1] = second;
	list[count + 2] = NULL;
	__atomic_store_n(&environ, list, __ATOMIC_RELEASE);
	return 1;
}
#endif

void port_code_folder(void)
{
#ifndef _WIN32
	static char const *const own[] = {
		"MESA_SHADER_CACHE_DIR", "MESA_SHADER_CACHE_MAX_SIZE", "MESA_SHADER_CACHE_DISABLE",
		"MESA_GLSL_CACHE_DIR", "MESA_GLSL_CACHE_MAX_SIZE", "MESA_GLSL_CACHE_DISABLE"
	};
	static char folder[PORT_CODE_PATH + 32] = "MESA_SHADER_CACHE_DIR=", most[] = "MESA_SHADER_CACHE_MAX_SIZE=" PORT_CODE_FOLDER_MOST;
	static int asked;
	size_t const name = sizeof("MESA_SHADER_CACHE_DIR=") - 1;
	struct stat what;
	unsigned i;
	if (asked || !port_code_wanted())
		return;
	asked = 1;
	for (i = 0; i < sizeof(own) / sizeof(own[0]); i++)
		if (getenv(own[i]))
			return;
	/* (the whole path: the driver may read it after the program has gone to
	   another folder. And a folder that cannot be written in would leave the
	   driver with no store at all) */
	if (!port_code_place(folder + name, PORT_CODE_FOLDER) || folder[name] != '/')
		return;
	if ((mkdir(folder + name, 0700) != 0 && errno != EEXIST) || stat(folder + name, &what) != 0 || !S_ISDIR(what.st_mode) ||
		access(folder + name, R_OK | W_OK | X_OK) != 0)
		return;
	port_code_settings(folder, most);
#endif
}
