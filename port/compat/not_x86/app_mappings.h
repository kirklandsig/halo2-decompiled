/* Tracks the game's mappings so the app can release them at shutdown.
   A MAP_FIXED request may replace pages only inside a listed mapping.
   The game can also borrow unused pages from the Java heap.
   Part of app_image.c. */
static struct mapping
{
	void *start;
	size_t size;
	int borrowed;
	struct mapping *next;
} *maps;
static pthread_mutex_t map_lock = PTHREAD_MUTEX_INITIALIZER;

#define PORT_LENDER_NAME "dalvik-free list large object space"
#ifdef __ANDROID__
#include <sys/prctl.h>
#define PORT_LENDER_MAPPING "[anon:" PORT_LENDER_NAME "]\n"
#else
/* The Linux tests use a named memory file for the Java heap. */
#define PORT_LENDER_MAPPING "/memfd:" PORT_LENDER_NAME " (deleted)\n"
#endif
/* The Java runtime allocates large objects from the start of the range.
   The game assumes its few Java objects stay within the first 64 MB. */
#define PORT_LENDER_KEEPS (64ul << 20)

/* Tells whether the requested range lies wholly in the part of the Java heap the game may borrow.
   It skips the beginning of the heap and requires the exact heap name throughout the range.
   A gap between matching mappings may belong to another allocator. */
static int port_in_lender(uintptr_t start, size_t size)
{
	FILE *file = fopen("/proc/self/maps", "r");
	char line[1024];
	uintptr_t first = 0, covered = start;
	while (file && covered < start + size && fgets(line, sizeof(line), file))
	{
		unsigned long low, high;
		int name_offset = 0;
		if (sscanf(line, "%lx-%lx %*s %*s %*s %*s %n", &low, &high, &name_offset) != 2 || !name_offset)
			continue;
		if (strcmp(line + name_offset, PORT_LENDER_MAPPING))
			continue;
		if (!first)
			first = low;
		if (low <= covered && high > covered)
			covered = high;
	}
	if (file)
		fclose(file);
	return first && start >= first + PORT_LENDER_KEEPS && covered >= start + size;
}

/* Treat the range as occupied if any page is resident or the check fails.
   mincore needs one byte per page. The smallest page is 4 KB. */
static int port_may_have_resident_pages(uintptr_t start, size_t size)
{
	size_t count = size / 4096;
	unsigned char *pages = calloc(count, 1);
	int touched = !pages || mincore((void *)start, size, pages);
	for (size_t i = 0; i < count && !touched; i++)
		touched = pages[i] & 1;
	free(pages);
	return touched;
}

static int port_can_borrow(uintptr_t start, size_t size)
{
	/* Heap blocks and stacks look for free room elsewhere instead. */
	if (start < PORT_GAME_PLACE || start + size > PORT_GAME_PLACE_END)
		return 0;
	for (struct mapping *mapping = maps; mapping; mapping = mapping->next)
		if (start < (uintptr_t)mapping->start + mapping->size && (uintptr_t)mapping->start < start + size)
			return 0;
	return port_in_lender(start, size) && !port_may_have_resident_pages(start, size);
}

/* Return borrowed pages to the Java heap as zeroed, writable memory.
   Release other mappings outright. */
static int port_unmap(const struct mapping *mapping)
{
	if (!mapping->borrowed)
		return munmap(mapping->start, mapping->size);
	if (mmap(mapping->start, mapping->size, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0) == MAP_FAILED)
		return -1;
#ifdef __ANDROID__
	prctl(PR_SET_VMA, PR_SET_VMA_ANON_NAME, mapping->start, mapping->size, PORT_LENDER_NAME);
#endif
	return 0;
}

/* Return false and set EACCES if the pages would be both writable and executable. */
static int port_allows_protection(int prot)
{
	if ((prot & PROT_WRITE) && (prot & PROT_EXEC))
	{
		errno = EACCES;
		return 0;
	}
	return 1;
}

int port_app_mprotect(void *start, size_t size, int prot)
{
	if (!port_allows_protection(prot))
		return -1;
	return mprotect(start, size, prot);
}

void *port_app_mmap(void *start, size_t size, int prot, int flags, int fd, off_t offset)
{
	if (!port_allows_protection(prot))
		return MAP_FAILED;
	pthread_mutex_lock(&map_lock);
	void *result = MAP_FAILED;
	if (flags & MAP_FIXED)
	{
		errno = EINVAL;
		for (struct mapping *mapping = maps; mapping; mapping = mapping->next)
			if (mapping->size >= size &&
				(uintptr_t)start - (uintptr_t)mapping->start <= mapping->size - size)
			{
				result = mmap(start, size, prot, flags, fd, offset);
				break;
			}
	}
	else
	{
		struct mapping *mapping = malloc(sizeof(*mapping));
		if (mapping)
		{
			/* Check that mmap returns the requested address. A kernel that ignores MAP_FIXED_NOREPLACE
			   treats the address as a hint. Undo a mapping elsewhere and report EEXIST.
			   Keep the flag for the test emulator. Without it, the emulator looks elsewhere if the
			   address is taken. With 16 KB pages it finds no space in about one process in fifty
			   and reports ENOMEM instead of EEXIST. */
			result = mmap(start, size, prot, flags, fd, offset);
			if (result != MAP_FAILED && (flags & MAP_FIXED_NOREPLACE) && result != start)
			{
				munmap(result, size);
				result = MAP_FAILED;
				errno = EEXIST;
			}

			int borrowed = result == MAP_FAILED && errno == EEXIST &&
				port_can_borrow((uintptr_t)start, size);
			if (borrowed)
				result = mmap(start, size, prot, (flags & ~MAP_FIXED_NOREPLACE) | MAP_FIXED,
					fd, offset);
			if (result == MAP_FAILED)
				free(mapping);
			else
			{
				*mapping = (struct mapping){result, size, borrowed, maps};
				maps = mapping;
				pthread_mutex_lock(&session->lock);
				session->progress.mappings++;
				pthread_mutex_unlock(&session->lock);
			}
		}
	}
	pthread_mutex_unlock(&map_lock);
	return result;
}

/* Release only a whole mapping, with the address and size recorded at creation. */
int port_app_munmap(void *start, size_t size)
{
	pthread_mutex_lock(&map_lock);
	struct mapping **link = &maps;
	while (*link && ((*link)->start != start || (*link)->size != size))
		link = &(*link)->next;
	int error = *link ? port_unmap(*link) : -1;
	if (error == 0)
	{
		struct mapping *mapping = *link;
		*link = mapping->next;
		free(mapping);
		pthread_mutex_lock(&session->lock);
		session->progress.mappings--;
		pthread_mutex_unlock(&session->lock);
	}
	pthread_mutex_unlock(&map_lock);
	return error;
}
