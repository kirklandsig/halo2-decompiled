/* Keep the game's heap and stacks below 4 GiB on AArch64 because
   the game stores addresses in four bytes. Start at malloc for the
   heap, __wrap_pthread_create for standalone threads and main for
   startup with low copies of the arguments and environment.
   In standalone builds PORT_LOW_HEAP selects the heap alone.
   PORT_LOW_IMAGE leaves the heap to the loader. The app shares
   this heap code but manages its stacks in app_threads.c. */
#define _GNU_SOURCE
#include <errno.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#ifdef PORT_APP
#include "app_internal.h"
#define BLOCK_LIMIT (PORT_HEAP_BLOCK_MAX - sizeof(struct port_low_block))
#else
#include "app_space.h"
#include <dlfcn.h>
#define HEAP 0x20000000u
#define STACKS 0x40000000u
#define STACKS_END 0x50000000u
#define BLOCK_LIMIT (STACKS - HEAP)
#endif

#ifndef PORT_APP
static void *port_low_map(uintptr_t at, size_t size)
{
	void *memory = mmap((void *)at, size, PROT_READ | PROT_WRITE,
		MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
	if (memory != MAP_FAILED && memory != (void *)at)
	{
		munmap(memory, size); /* Older kernels may treat the address as a hint. */
		memory = MAP_FAILED;
	}
	return memory == MAP_FAILED ? NULL : memory;
}

#endif

/* The loader must supply the heap from process start. Otherwise a
   strdup or fopen inside libc could give the game a high address. */
#if !defined(PORT_LOW_IMAGE) || defined(PORT_APP)
/* Each heap block holds 2^power bytes including its header.
   Each block size has its own free list. */

struct port_low_block
{
	struct port_low_block *next;
	size_t power; /* 0 marks a memalign header whose next points to the real block */
};

static char port_low_busy;
#ifdef PORT_APP
uintptr_t port_app_heap;
size_t port_heap_bytes;
static uintptr_t port_low_at, port_low_end;

static int reserve_heap(uintptr_t at, size_t size)
{
	return port_app_mmap((void *)at, size, PROT_READ | PROT_WRITE,
		MAP_FIXED_NOREPLACE | MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) != MAP_FAILED;
}

/* Small blocks share a mapping of PORT_HEAP_GRAIN bytes.
   Blocks at least that large get their own mapping. This lets the
   heap grow across separate gaps in the address space. */
static void *new_block(size_t bytes)
{
	if (bytes > port_low_end - port_low_at)
	{
		size_t size = bytes > PORT_HEAP_GRAIN ? bytes : PORT_HEAP_GRAIN;
		uintptr_t base = port_find_space(size, reserve_heap);
		if (!base)
			return NULL;
		if (!port_app_heap)
			port_app_heap = base;
		port_heap_bytes += size;
		if (bytes >= PORT_HEAP_GRAIN)
			return (void *)base;
		port_low_at = base;
		port_low_end = base + size;
	}
	void *result = (void *)port_low_at;
	port_low_at += bytes;
	return result;
}
#else
static uintptr_t port_low_at = HEAP, port_low_end = HEAP;

/* The standalone heap grows contiguously up to the stack area. */
static void *new_block(size_t bytes)
{
	uintptr_t end = port_low_at + bytes;
	if (end > port_low_end)
	{
		size_t more = (end - port_low_end + PORT_HEAP_GRAIN - 1) & ~(PORT_HEAP_GRAIN - 1);
		if (port_low_end + more <= STACKS && port_low_map(port_low_end, more))
			port_low_end += more;
	}
	if (end > port_low_end)
		return NULL;
	void *block = (void *)port_low_at;
	port_low_at = end;
	return block;
}
#endif
static struct port_low_block *port_low_spare[32];

static void port_low_lock(void)
{
	while (__atomic_test_and_set(&port_low_busy, __ATOMIC_ACQUIRE))
		__asm__ __volatile__("yield");
}

static struct port_low_block *port_low_block_of(void *memory)
{
	struct port_low_block *block = (struct port_low_block *)memory - 1;
	return block->power ? block : block->next;
}

static size_t port_low_room(void *memory)
{
	struct port_low_block *block = port_low_block_of(memory);
	return ((size_t)1 << block->power) - (size_t)((char *)memory - (char *)block);
}

void *malloc(size_t size)
{
	struct port_low_block *block = NULL;
	size_t power = 5; /* smallest block is 32 bytes including the header */
	if (size > BLOCK_LIMIT)
	{
		errno = ENOMEM;
		return NULL;
	}
	while (((size_t)1 << power) < size + sizeof(struct port_low_block))
		power++;
	port_low_lock();
	if (port_low_spare[power])
	{
		block = port_low_spare[power];
		port_low_spare[power] = block->next;
	}
	else
		block = new_block((size_t)1 << power);
	if (block)
		block->power = power;
	__atomic_clear(&port_low_busy, __ATOMIC_RELEASE);
	if (!block)
	{
#ifdef PORT_APP
		port_app_no_room("a low heap block");
#endif
		errno = ENOMEM;
	}
	return block ? block + 1 : NULL;
}

void free(void *memory)
{
	struct port_low_block *block;
	if (!memory)
		return;
	block = port_low_block_of(memory);
	port_low_lock();
	block->next = port_low_spare[block->power];
	port_low_spare[block->power] = block;
	__atomic_clear(&port_low_busy, __ATOMIC_RELEASE);
}

/* Allocate and zero count items. Return NULL if their total size
   overflows or allocation fails. The attribute keeps clang from
   turning malloc and memset into a recursive call to calloc. */
__attribute__((no_builtin)) void *calloc(size_t count, size_t size)
{
	size_t whole;
	void *memory = __builtin_mul_overflow(count, size, &whole) ? NULL : malloc(whole);
	return memory ? memset(memory, 0, whole) : NULL;
}

void *realloc(void *memory, size_t size)
{
	void *new;
	if (memory && size <= port_low_room(memory))
		return memory;
	new = malloc(size);
	if (new && memory)
	{
		memcpy(new, memory, port_low_room(memory));
		free(memory);
	}
	return new;
}

void *memalign(size_t alignment, size_t size)
{
	char *memory, *at;
	if (alignment <= 16)
		return malloc(size);
	if (alignment > BLOCK_LIMIT || size > BLOCK_LIMIT)
	{
		errno = ENOMEM;
		return NULL;
	}
	memory = malloc(size + alignment + sizeof(struct port_low_block));
	if (!memory)
		return NULL;
	/* Leave room for a second header that points back to the original block. */
	at = (char *)(((uintptr_t)memory + sizeof(struct port_low_block) + alignment - 1)
		& ~(uintptr_t)(alignment - 1));
	((struct port_low_block *)at - 1)->next = (struct port_low_block *)memory - 1;
	((struct port_low_block *)at - 1)->power = 0;
	return at;
}

void *aligned_alloc(size_t alignment, size_t size)
{
	return memalign(alignment, size);
}

/* Store the aligned address in *memory and return zero on success.
   The caller must supply a valid alignment. On failure set *memory
   to NULL and return ENOMEM. */
int posix_memalign(void **memory, size_t alignment, size_t size)
{
	*memory = memalign(alignment, size);
	return *memory ? 0 : ENOMEM;
}

#ifdef __ANDROID__
size_t malloc_usable_size(const void *pointer)
{
	return pointer ? port_low_room((void *)pointer) : 0;
}
#else
size_t malloc_usable_size(void *memory)
{
	return memory ? port_low_room(memory) : 0;
}
#endif

#endif

#ifndef PORT_LOW_HEAP
/* The game-side page allocator needs one host mutex. */
static pthread_mutex_t port_pages_mutex = PTHREAD_MUTEX_INITIALIZER;

void port_pages_lock(void)
{
	pthread_mutex_lock(&port_pages_mutex);
}

void port_pages_unlock(void)
{
	pthread_mutex_unlock(&port_pages_mutex);
}

#ifndef PORT_APP
/* ---- the stacks ---- */

#ifdef PORT_LOW_LINK
/* thread_start.c routes program and library threads through port_low_thread.
   Give each a low stack before port_link_real_thread calls libc. */
int port_link_real_thread(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
#define __real_pthread_create port_link_real_thread
#define __wrap_pthread_create port_low_thread
#else
int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attributes,
	void *(*function)(void *), void *argument);
#endif

/* The standalone Linux link supplies its own stacks. libc keeps the thread
   descriptor on the stack until join, even after the start routine returns.
   Keep detached threads joinable until a later creation needs their space. */
struct low_stack
{
	pthread_t thread;
	size_t size;
	int detached;
};

static pthread_mutex_t stack_lock = PTHREAD_MUTEX_INITIALIZER;
/* Only the slot at the bottom of a stack has a nonzero size. */
enum { STACK_SLOTS = (STACKS_END - STACKS) / PORT_STACK_STEP };
static struct low_stack stacks[STACK_SLOTS];

static struct low_stack *stack_for(pthread_t thread)
{
	for (size_t i = 0; i < STACK_SLOTS; i++)
		if (stacks[i].size && pthread_equal(stacks[i].thread, thread))
			return &stacks[i];
	return NULL;
}

static void release_stack(struct low_stack *slot)
{
	void *base = (void *)(STACKS + (slot - stacks) * PORT_STACK_STEP);
	if (munmap(base, slot->size))
		perror("cannot unmap a joined stack");
	slot->size = 0;
}

/* As for pthread_create in thread_start.c, a library can also call these
   entries. Leave a thread with a system stack to the system. */
int pthread_join(pthread_t thread, void **answer)
{
	int (*join)(pthread_t, void **) = dlsym(RTLD_NEXT, "pthread_join");
	if (!join)
		return EAGAIN;
	pthread_mutex_lock(&stack_lock);
	struct low_stack *slot = stack_for(thread);
	int detached = slot && slot->detached;
	pthread_mutex_unlock(&stack_lock);
	if (detached)
		return EINVAL;
	int error = join(thread, answer);
	if (slot && !error)
	{
		pthread_mutex_lock(&stack_lock);
		release_stack(slot);
		pthread_mutex_unlock(&stack_lock);
	}
	return error;
}

int pthread_detach(pthread_t thread)
{
	pthread_mutex_lock(&stack_lock);
	struct low_stack *slot = stack_for(thread);
	if (slot)
	{
		int error = slot->detached ? EINVAL : 0;
		slot->detached = 1;
		pthread_mutex_unlock(&stack_lock);
		return error;
	}
	pthread_mutex_unlock(&stack_lock);
	int (*detach)(pthread_t) = dlsym(RTLD_NEXT, "pthread_detach");
	return detach ? detach(thread) : EAGAIN;
}

/* Map a low stack of the requested size and return its base, or NULL
   if no mapping succeeds. Scan whole stacks and reclaim those of
   finished detached threads. Leave a guard step between neighbors.
   The caller holds stack_lock from reservation until it records the
   new thread ID or releases the mapping. */
static void *take_stack(size_t size)
{
	size_t gap = 0;
	for (size_t i = 0; i < STACK_SLOTS; i++)
	{
		struct low_stack *slot = &stacks[i];
		if (slot->size && slot->detached && !pthread_tryjoin_np(slot->thread, NULL))
			release_stack(slot);
		if (slot->size)
		{
			i += slot->size / PORT_STACK_STEP;
			gap = 0;
			continue;
		}
		gap += PORT_STACK_STEP;
		if (gap >= size + PORT_STACK_STEP)
		{
			uintptr_t at = STACKS + i * PORT_STACK_STEP - size;
			void *stack = port_low_map(at, size);
			if (stack)
				return stack;
		}
	}
	return NULL;
}

/* Start a thread on a low stack. Keep only the requested stack size
   and detach state from attributes. Create a joinable thread even
   when the caller requests detachment so take_stack can reclaim its
   stack after it finishes. */
int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes,
	void *(*function)(void *), void *argument)
{
	pthread_attr_t own;
	size_t size = 0;
	int state = PTHREAD_CREATE_JOINABLE;
	if (attributes && (pthread_attr_getstacksize(attributes, &size) || pthread_attr_getdetachstate(attributes, &state)))
		return EINVAL;
	size = port_stack_size(size);
	int result = pthread_attr_init(&own);
	if (result)
		return result;
	pthread_mutex_lock(&stack_lock);
	void *stack = take_stack(size);
	result = stack ? pthread_attr_setstack(&own, stack, size) : EAGAIN;
	if (!result)
		result = __real_pthread_create(thread, &own, function, argument);
	if (!result)
	{
		size_t index = ((uintptr_t)stack - STACKS) / PORT_STACK_STEP;
		stacks[index] = (struct low_stack){*thread, size, state == PTHREAD_CREATE_DETACHED};
	}
	else if (stack)
		munmap(stack, size);
	pthread_mutex_unlock(&stack_lock);
	pthread_attr_destroy(&own);
	return result;
}

/* ---- the start ---- */

/* The game's main gets four-byte argv entries. A native test driver
   such as arm64_test.c gets full-width pointers. */
#ifdef PORT_LOW_LINK
typedef uint32_t port_low_word;
#else
typedef char *port_low_word;
#endif
int port_low_main(int count, port_low_word *words);
extern char **environ;
/* The linker marks the bounds of the game's constructor table.
   These symbols are optional in programs without game constructors. */
extern const uint32_t __start_game_starts[] __attribute__((weak)), __stop_game_starts[] __attribute__((weak));

enum { PORT_LOW_START_FAILURE = 125 };
static int port_low_count, port_low_status;
static port_low_word *port_low_words;

static char **port_low_copies(char **texts)
{
	size_t count = 0, i;
	char **copies;
	while (texts[count])
		count++;
	copies = malloc((count + 1) * sizeof *copies);
	for (i = 0; copies && i < count; i++)
		if (!(copies[i] = strdup(texts[i])))
			return NULL;
	if (copies)
		copies[count] = NULL;
	return copies;
}

static void *port_low_start(void *unused)
{
	(void)unused;
	const uint32_t *start;
	for (start = __start_game_starts; start && start < __stop_game_starts; start++)
		if (*start) /* Skip zero padding between object files. */
			((void (*)(void))(uintptr_t)*start)();
	port_low_status = port_low_main(port_low_count, port_low_words);
	exit(port_low_status);
}

int main(int count, char **words)
{
	pthread_t thread;
	port_low_count = count;
#ifdef PORT_LOW_LINK
	port_low_words = calloc((size_t)count + 1, sizeof(*port_low_words));
	for (int i = 0; port_low_words && i < count; i++)
		if (!(port_low_words[i] = (uint32_t)(uintptr_t)strdup(words[i])))
			port_low_words = NULL;
#else
	port_low_words = port_low_copies(words);
#endif
	environ = port_low_copies(environ);
	if (!port_low_words || !environ || __wrap_pthread_create(&thread, NULL, port_low_start, NULL))
	{
		static const char line[] = "low_memory.c: no memory below 4 GB for the heap or the first stack\n";
		if (write(2, line, sizeof(line) - 1) < 0)
			; /* nothing else to tell it to */
		return PORT_LOW_START_FAILURE;
	}
	return pthread_join(thread, NULL) ? PORT_LOW_START_FAILURE : port_low_status;
}
#endif
#endif
