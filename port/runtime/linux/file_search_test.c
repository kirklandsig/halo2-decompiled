/* Check the longest folder and entry a search can return together.
   Linux file systems commonly limit names to 255 bytes, so supply the
   directory entry directly and check the path used to read its attributes.
   clang -O1 -Wno-ignored-attributes -Iport/platform -ffunction-sections -Wl,--gc-sections \
       port/runtime/linux/file_search_test.c -o build/file_search_test && build/file_search_test */
#include "../file_search.c"
#include <assert.h>

static struct port_find search;
static WIN32_FIND_DATA result;
static char entry[sizeof(result.cFileName) + 1];
static int lookups;

/* Offer one entry per search. */
const char *port_disc_folder_next(struct port_disc_folder *folder)
{
	static int offered;
	if (offered)
	{
		offered = 0;
		return NULL;
	}
	offered = 1;
	return entry;
}

/* Check the path before returning the attributes of a folder. */
int port_disc_look(const char *path, struct port_disc_status *status)
{
	size_t length = strlen(search.folder);
	assert(!strncmp(path, search.folder, length));
	assert(path[length] == '/' && !strcmp(path + length + 1, entry));
	*status = (struct port_disc_status){.is_folder = 1};
	lookups++;
	return 0;
}

DWORD port_attributes_of(int is_folder) { return is_folder ? FILE_ATTRIBUTE_DIRECTORY : FILE_ATTRIBUTE_NORMAL; }
uint64_t port_file_time_from_unix(int64_t seconds, long nanoseconds) { return 0; }
void port_file_time_store(FILETIME *time, uint64_t value) {}

int main(void)
{
	strcpy(search.pattern, "*");
	memset(search.folder, 'f', sizeof(search.folder) - 1);
	memset(entry, 'x', sizeof(entry) - 1);
	assert(!port_find_next(&search, &result) && !lookups);
	entry[sizeof(result.cFileName) - 1] = 0;
	assert(port_find_next(&search, &result) && lookups == 1);
	assert(!strcmp(result.cFileName, entry) && result.dwFileAttributes == FILE_ATTRIBUTE_DIRECTORY);
	return 0;
}
