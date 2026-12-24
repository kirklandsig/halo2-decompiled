/* port/compat/not_x86/low_memory.c: a 64-bit program in which everything the game's code can point to lies below 4 GB.

   The game's 64-bit ARM code (arm64.py) keeps an address in 4 bytes. The program itself lies low when it is linked at a
   fixed place (-no-pie). The rest does not by itself, and this file sees to it:

   - the stacks: a function hands over the address of a variable of its own. The game's main runs on a stack made here,
     and so does each thread (link with -Wl,--wrap=pthread_create);
   - the heap: malloc and its family, which the port hands on to the game and the C library uses for a FILE;
   - the program's arguments and its environment, which getenv gives out: copies;
   - the functions that run before main: the game's objects list them with 4 bytes each, and the C library reads 8. The
     link gives their section the name game_starts (llvm-objcopy --rename-section=.init_array=game_starts), and they are
     called here.

   What stays high is what the C library keeps for itself (stdin, a text of strerror, a struct of localtime): the port
   must not hand such an address to the game.

   The standalone programs keep finished stacks. The app uses the heap here
   under private names and gives stacks back in app_threads.c. */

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
#define HEAP port_app_heap
#define STACKS PORT_STACK_BASE
#else
#define HEAP 0x20000000u
#define STACKS 0x40000000u
#define STACKS_END 0x50000000u
#endif
#define GRAIN 0x100000u /* the heap grows by this much */

#ifdef PORT_APP
/* The app holds both ranges before the first allocation. A heap that
   grows into its next megabyte cannot displace a neighbour. */
static void *port_low_map(uintptr_t at, size_t size)
{
	return mprotect((void *)at, size, PROT_READ | PROT_WRITE) ? NULL : (void *)at;
}
#else
static void *port_low_map(uintptr_t at, size_t size)
{
	void *memory = mmap((void *)at, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
	if (memory != MAP_FAILED && memory != (void *)at)
	{
		munmap(memory, size); /* an older kernel took the address for a wish */
		memory = MAP_FAILED;
	}
	return memory == MAP_FAILED ? NULL : memory;
}

#endif

/* The loader must supply the heap from process start. Otherwise a
   strdup or fopen inside libc could give the game a high address. */
#if !defined(PORT_LOW_IMAGE) || defined(PORT_APP)
/* ---- the heap: blocks of a power of 2, each size with a list of those given back ---- */

struct port_low_block
{
	struct port_low_block *next;
	size_t power; /* 0 for a stand-in in front of memory that lies further on in a block: next is the block (memalign) */
};

static char port_low_busy;
#ifdef PORT_APP
uintptr_t port_app_heap;
static uintptr_t port_low_at, port_low_end;

void port_app_heap_start(uintptr_t base)
{
	port_app_heap = port_low_at = port_low_end = base;
}
#else
static uintptr_t port_low_at = HEAP, port_low_end = HEAP;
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
	size_t power = 5;
	if (size > STACKS - HEAP)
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
	{
		uintptr_t end = port_low_at + ((uintptr_t)1 << power);
		if (end > port_low_end)
		{
			size_t more = (end - port_low_end + GRAIN - 1) & ~(size_t)(GRAIN - 1);
			if (port_low_end + more <= STACKS && port_low_map(port_low_end, more))
				port_low_end += more;
		}
		if (end <= port_low_end)
		{
			block = (struct port_low_block *)port_low_at;
			port_low_at = end;
		}
	}
	if (block)
		block->power = power;
	__atomic_clear(&port_low_busy, __ATOMIC_RELEASE);
	if (!block)
		errno = ENOMEM;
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

/* (clang would make a call of calloc of these two lines) */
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

void *memalign(size_t place, size_t size)
{
	char *memory, *at;
	if (place <= 16)
		return malloc(size);
	if (place > STACKS - HEAP || size > STACKS - HEAP)
	{
		errno = ENOMEM;
		return NULL;
	}
	memory = malloc(size + place + sizeof(struct port_low_block));
	if (!memory)
		return NULL;
	at = (char *)(((uintptr_t)memory + sizeof(struct port_low_block) + place - 1) & ~(uintptr_t)(place - 1));
	((struct port_low_block *)at - 1)->next = (struct port_low_block *)memory - 1;
	((struct port_low_block *)at - 1)->power = 0;
	return at;
}

void *aligned_alloc(size_t place, size_t size)
{
	return memalign(place, size);
}

int posix_memalign(void **memory, size_t place, size_t size)
{
	*memory = memalign(place, size);
	return *memory ? 0 : ENOMEM;
}

size_t malloc_usable_size(void *memory)
{
	return memory ? port_low_room(memory) : 0;
}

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
/* thread_start.c already wraps both the program's and the libraries'
   starts. Put the stack just before its call to libc. */
int port_link_real_thread(pthread_t *, const pthread_attr_t *, void *(*)(void *), void *);
#define __real_pthread_create port_link_real_thread
#define __wrap_pthread_create port_low_thread
#else
int __real_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*function)(void *), void *argument);
#endif

int __wrap_pthread_create(pthread_t *thread, const pthread_attr_t *attributes, void *(*function)(void *), void *argument)
{
	static uintptr_t next = STACKS;
	pthread_attr_t own;
	size_t size = 0;
	uintptr_t at;
	void *stack;
	int state = PTHREAD_CREATE_JOINABLE, result;
	if (attributes)
	{
		pthread_attr_getstacksize(attributes, &size);
		pthread_attr_getdetachstate(attributes, &state);
	}
	/* 1 MB for what asks for nothing or for the system's 8 */
	size = size < 0x20000 || size > 0x400000 ? 0x100000 : (size + 0xffff) & ~(size_t)0xffff;
	at = __atomic_fetch_add(&next, size + 0x10000, __ATOMIC_SEQ_CST); /* and a gap that no one has */
	stack = at + size <= STACKS_END ? port_low_map(at, size) : NULL;
	if (!stack)
		return EAGAIN;
	result = pthread_attr_init(&own);
	if (!result)
	{
		result = pthread_attr_setstack(&own, stack, size);
		if (!result)
			result = pthread_attr_setdetachstate(&own, state);
		if (!result)
			result = __real_pthread_create(thread, &own, function, argument);
		pthread_attr_destroy(&own);
	}
	if (result)
		munmap(stack, size);
	return result;
}

/* ---- the start ---- */

/* The link's main is game code. Test drivers such as same_answers.c
   have a native main, so their argv entries are native pointers. */
#ifdef PORT_LOW_LINK
typedef uint32_t port_low_word;
#else
typedef char *port_low_word;
#endif
int port_low_main(int count, port_low_word *words);
extern char **environ;
/* the linker's marks of the section; none in a program without one */
extern const uint32_t __start_game_starts[] __attribute__((weak)), __stop_game_starts[] __attribute__((weak));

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
	const uint32_t *start;
	for (start = __start_game_starts; start && start < __stop_game_starts; start++)
		if (*start) /* an empty one is the linker's room between two objects' */
			((void (*)(void))(uintptr_t)*start)();
	port_low_status = port_low_main(port_low_count, port_low_words);
	exit(port_low_status);
	return unused;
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
		return 125;
	}
	pthread_join(thread, NULL);
	return port_low_status;
}
#endif
#endif
