/* port/graphics/graphics_code.c: keep the driver's pipeline cache between
   runs. Compiling a pipeline can stall the game for tens of milliseconds.

   The port supports two ways to keep the cache in its own folder
   (port/runtime/paths.c).

   - driver-code.bin holds the bytes of the Vulkan pipeline cache.
     vulkan/driver_code.h gets them from the driver and returns them at
     the next start. On a Mac this file is opt-in because MoltenVK's
     cache holds Metal source.

   - driver-code is a private cache folder for Mesa drivers. Other
     programs can evict the game's code from Mesa's shared cache.
     Before the driver loads, port_code_folder requests a separate folder
     unless the player has already set a cache option.

   The port's own folder must already exist. HALO2_PORT_DRIVER_CODE=0
   leaves the file untouched and the driver's cache settings alone.

   Invalid cache data can end the program. The file header identifies
   the card and driver version, records the byte count and holds a hash
   covering the header fields and cache data. We discard files that fail
   these checks. A new file replaces the old one only after a successful
   write and close, so an interrupted write leaves the old cache intact. */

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

#include "graphics_shapes.h"

#define PORT_CODE_NAME "halo2 port code\n"
#define PORT_CODE_VERSION 1u
#define PORT_CODE_DRIVER_VERSION 1u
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

static void port_code_hash(struct port_code_head const *head, void const *bytes, uint32_t out[2])
{
	uint64_t hash = port_hash64(PORT_HASH64, head, offsetof(struct port_code_head, hash));
	hash = port_hash64(hash, bytes, head->bytes);
	out[0] = (uint32_t)hash;
	out[1] = (uint32_t)(hash >> 32);
}

/* Returns 1 if the driver's cache data is fit for CARD, 0 if not.
   Its header must have the expected version and the card's vendor, device
   and cache identifier. The data must fit the file limit and extend past
   the driver's header. */
int port_code_whole(struct port_code_card const *card, void const *bytes, size_t size)
{
	struct
	{
		uint32_t bytes, version, vendor, device;
	} head;
	if (size <= PORT_CODE_DRIVER_HEAD || size > PORT_CODE_BYTES)
		return 0;
	memcpy(&head, bytes, sizeof(head));
	return head.bytes >= PORT_CODE_DRIVER_HEAD && head.bytes < size && head.version == PORT_CODE_DRIVER_VERSION &&
		head.vendor == card->vendor && head.device == card->device &&
		!memcmp((unsigned char const *)bytes + sizeof(head), card->mark, sizeof(card->mark));
}

/* Returns the saved cache bytes for this card and driver and sets *SIZE to their length.
   The caller frees them. On failure it returns NULL with *SIZE zero.
   Discards invalid files and short reads, but keeps the file if allocation fails. */
void *port_code_read(struct port_code_card const *card, size_t *size)
{
	char path[PORT_CODE_PATH];
	struct port_code_head head;
	uint32_t hash[2];
	void *bytes = NULL;
	int kept = 0, allocation_failed = 0;
	FILE *file;
	*size = 0;
	if (!port_code_wanted() || !port_own_file(path, sizeof(path), PORT_CODE_FILE) || (file = fopen(path, "rb")) == NULL)
		return NULL;
	if (fread(&head, 1, sizeof(head), file) == sizeof(head) &&
		!memcmp(head.name, PORT_CODE_NAME, sizeof(PORT_CODE_NAME)) &&
		head.version == PORT_CODE_VERSION && !memcmp(&head.card, card, sizeof(*card)) && head.bytes <= PORT_CODE_BYTES)
	{
		/* (one more is asked for: a longer file is not whole either) */
		bytes = malloc((size_t)head.bytes + 1);
		allocation_failed = !bytes;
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
	if (!allocation_failed)
		remove(path);
	return NULL;
}

/* Try to delete the saved cache so the next run starts without it.
   Leave the file alone if caching is disabled or its path is unavailable. */
void port_code_forget(void)
{
	char path[PORT_CODE_PATH];
	if (port_code_wanted() && port_own_file(path, sizeof(path), PORT_CODE_FILE))
		remove(path);
}

/* Saves the pipeline cache for this card and driver. Returns 1 if the new
   file replaces the old one. Returns 0 on failure and leaves the old file intact. */
int port_code_write(struct port_code_card const *card, void const *bytes, size_t size)
{
	char path[PORT_CODE_PATH], beside[PORT_CODE_PATH];
	struct port_code_head head;
	FILE *file;
	int put;
	if (!port_code_wanted() || !port_code_whole(card, bytes, size) || !port_own_file(path, sizeof(path), PORT_CODE_FILE) ||
		!port_own_file(beside, sizeof(beside), PORT_CODE_FILE ".new"))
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
	if (fclose(file) == 0 && put)
		return port_file_replace(beside, path);
	remove(beside);
	return 0;
}

/* ---- the driver's own folder ----

   Set Mesa's cache folder and size limit for this process.
   Do this before opening the loader because the driver reads its
   settings when it loads. Leave the settings alone if the player
   sets a cache folder, a size limit or an option to disable the cache.

   The Windows build skips this step. It encounters no such driver
   on Windows. Under Wine the host's driver reads the host's settings
   instead of the program's. */
#ifndef _WIN32
#define PORT_CODE_FOLDER_PREFIX "MESA_SHADER_CACHE_DIR="
extern char **environ;

/* Adds both cache settings to a copy of the environment and publishes it in one step.
   Other threads may still be reading the old list, so it leaves that list allocated
   and keeps the new one for the life of the process. */
static void port_code_settings(char *first, char *second)
{
	size_t count = 0;
	char **list;
	while (environ && environ[count])
		count++;
	list = malloc((count + 3) * sizeof(*list));
	if (!list)
		return;
	if (count)
		memcpy(list, environ, count * sizeof(*list));
	list[count] = first;
	list[count + 1] = second;
	list[count + 2] = NULL;
	__atomic_store_n(&environ, list, __ATOMIC_RELEASE);
}
#endif

void port_code_folder(void)
{
#ifndef _WIN32
	static char const *const own[] = {
		"MESA_SHADER_CACHE_DIR", "MESA_SHADER_CACHE_MAX_SIZE", "MESA_SHADER_CACHE_DISABLE",
		"MESA_GLSL_CACHE_DIR", "MESA_GLSL_CACHE_MAX_SIZE", "MESA_GLSL_CACHE_DISABLE"
	};
	static char folder[PORT_CODE_PATH + 32] = PORT_CODE_FOLDER_PREFIX,
		most[] = "MESA_SHADER_CACHE_MAX_SIZE=" PORT_CODE_FOLDER_MOST;
	static int asked;
	size_t const name = sizeof(PORT_CODE_FOLDER_PREFIX) - 1;
	struct stat folder_info;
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
	if (!port_own_file(folder + name, sizeof(folder) - name, PORT_CODE_FOLDER) || folder[name] != '/')
		return;
	if ((mkdir(folder + name, 0700) != 0 && errno != EEXIST) ||
		stat(folder + name, &folder_info) != 0 || !S_ISDIR(folder_info.st_mode) ||
		access(folder + name, R_OK | W_OK | X_OK) != 0)
		return;
	port_code_settings(folder, most);
#endif
}
