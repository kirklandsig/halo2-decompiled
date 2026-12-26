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

#define PORT_LENDER_NAME "dalvik-free list large object space"
#ifdef __ANDROID__
#include <sys/prctl.h>
#define PORT_LENDER_MAPPING "[anon:" PORT_LENDER_NAME "]\n"
#else
/* The Linux tests use a named memory file for the Java heap. */
#define PORT_LENDER_MAPPING "/memfd:" PORT_LENDER_NAME " (deleted)\n"
#endif
#define PORT_LENDER_KEEPS (64ul << 20)

/* The game can overlap the Java heap on Android. Only borrow pages
   covered by the exact heap name, at least 64 MB from its start.
   Adjacent pieces can cover the range together. A gap can belong to
   another allocator even if both sides carry the same name. */
static int port_in_lender(uintptr_t start, size_t size)
{
	FILE *file = fopen("/proc/self/maps", "r");
	char line[1024];
	uintptr_t first = 0, covered = start;
	while (file && covered < start + size && fgets(line, sizeof(line), file))
	{
		unsigned long low, high;
		int name = 0;
		if (sscanf(line, "%lx-%lx %*s %*s %*s %*s %n", &low, &high, &name) != 2 || !name)
			continue;
		if (strcmp(line + name, PORT_LENDER_MAPPING))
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
