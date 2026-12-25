/* Keep a list of the low image's mappings for teardown. MAP_FIXED
   may change the backing only inside an existing reservation. The
   host owns everything outside these spans. */
static struct mapping
{
	void *start;
	size_t size;
	int borrowed;
	struct mapping *next;
} *maps;
static pthread_mutex_t map_lock = PTHREAD_MUTEX_INITIALIZER;

#ifdef __ANDROID__
#include <sys/prctl.h>
#endif
#define PORT_LENDER_NAME "dalvik-free list large object space"
#define PORT_LENDER_KEEPS (64ul << 20)

/* Android's Java runtime sets aside a range below 4 GB for large Java
   objects, as long as its largest heap: 256 or 512 MB. On most phones it
   lies across the game's own addresses. The runtime fills it from its
   start, and the app's few objects never get as far as the game's place.
   So the game borrows the part it needs, and gives back empty pages with
   the name they had. The range can lie in several pieces side by side; a
   gap between two of them can belong to another allocator. */
static int port_in_lender(uintptr_t start, size_t size)
{
	FILE *file = fopen("/proc/self/maps", "r");
	char line[1024];
	uintptr_t first = 0, covered = start;
	while (file && covered < start + size && fgets(line, sizeof(line), file))
	{
		unsigned long low, high;
		if (!strstr(line, PORT_LENDER_NAME) || sscanf(line, "%lx-%lx", &low, &high) != 2)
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

/* Whether any page of the range is resident. A page has 4 KB or
   more, so a byte for every 4 KB is enough on each system. */
static int port_range_touched(uintptr_t start, size_t size)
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
	return port_in_lender(start, size) && !port_range_touched(start, size);
}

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

int port_app_mprotect(void *start, size_t size, int prot)
{
	if ((prot & PROT_WRITE) && (prot & PROT_EXEC))
	{
		errno = EACCES;
		return -1;
	}
	return mprotect(start, size, prot);
}

void *port_app_mmap(void *start, size_t size, int prot, int flags, int fd, off_t offset)
{
	if ((prot & PROT_WRITE) && (prot & PROT_EXEC))
	{
		errno = EACCES;
		return MAP_FAILED;
	}
	pthread_mutex_lock(&map_lock);
	void *result = MAP_FAILED;
	if (flags & MAP_FIXED)
	{
		errno = EINVAL;
		for (struct mapping *mapping = maps; mapping; mapping = mapping->next)
			if (mapping->size >= size && (uintptr_t)start - (uintptr_t)mapping->start <= mapping->size - size)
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
			result = mmap(start, size, prot, flags & ~MAP_FIXED_NOREPLACE, fd, offset);
			if (result != MAP_FAILED && (flags & MAP_FIXED_NOREPLACE) && result != start)
			{
				munmap(result, size);
				result = MAP_FAILED;
				errno = EEXIST;
			}
			int borrowed = result == MAP_FAILED && errno == EEXIST && port_can_borrow((uintptr_t)start, size);
			if (borrowed)
				result = mmap(start, size, prot, (flags & ~MAP_FIXED_NOREPLACE) | MAP_FIXED, fd, offset);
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

int port_app_munmap(void *start, size_t size)
{
	pthread_mutex_lock(&map_lock);
	struct mapping **link = &maps;
	while (*link && ((*link)->start != start || (*link)->size != size))
		link = &(*link)->next;
	int error = -1;
	if (*link && !(error = port_unmap(*link)))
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
