/* Keep a list of the low image's mappings for teardown. MAP_FIXED
   may change the backing only inside an existing reservation. The
   host owns everything outside these spans. */
static struct mapping
{
	void *start;
	size_t size;
	struct mapping *next;
} *maps;
static pthread_mutex_t map_lock = PTHREAD_MUTEX_INITIALIZER;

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
			if (result == MAP_FAILED)
				free(mapping);
			else
			{
				*mapping = (struct mapping){result, size, maps};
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
	if (*link && !(error = munmap(start, size)))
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
