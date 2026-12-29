/* port/runtime/fault_stack_linux.h: part of sse_fixup.c: gives each thread a
   signal stack of its own and keeps where the thread's normal stack lies, so
   that a stack overflow can be reported. Start at port_host_fault_stack
   (host_faults.h).

   The kernel puts a signal's frame on the faulting thread's stack. Where that
   stack is used up no handler runs at all, and the process ends with nothing
   written. So the handler asks for the alternate signal stack (SA_ONSTACK),
   and each thread needs one. The constructor in sse_fixup.c makes the main
   thread's. In the linked game, port/link/thread_start.c normally installs
   one before the thread's routine runs. clock_threads.c and the gamepad
   backends also ask for one and keep any stack already there. A page below
   each new stack faults. A thread key's destructor frees the new stack when
   the thread ends. HALO2_PORT_FAULT_STACK=0 gives none. */
#ifndef PORT_FAULT_STACK_LINUX_H
#define PORT_FAULT_STACK_LINUX_H

#define PORT_FAULT_STACK_LEAST 0x10000u   /* an alternate stack's bytes, at least */
#define PORT_FAULT_THREADS 256            /* the threads whose stacks are kept in the table */
#define PORT_FAULT_KEPT ((void *)1)       /* the key's value for a thread whose alternate
                                             stack is not the runtime's */

/* a thread's normal stack, as the C library gives it when the thread asks for
   its alternate one */
struct port_fault_thread
{
	volatile int thread;     /* the kernel's number for it; 0: a free slot */
	volatile uint32_t low;   /* the stack's lowest address */
	volatile uint32_t high;  /* the address past its top; 0 while the slot is being written */
};

static struct port_fault_thread port_fault_threads[PORT_FAULT_THREADS];
static pthread_key_t port_fault_key;
static pthread_once_t port_fault_once = PTHREAD_ONCE_INIT;
static int port_fault_keyed;              /* whether there is a key */
static __thread int port_fault_forking;   /* the number a thread has as it forks, for the child */

/* the kernel's number for the calling thread */
static int port_fault_thread_id(void)
{
	return (int)syscall(SYS_gettid);
}

/* the bytes of a page of memory */
static unsigned long port_fault_page(void)
{
	long page = sysconf(_SC_PAGESIZE);
	return page > 0 ? (unsigned long)page : 0x1000u;
}

/* an alternate stack's bytes: PORT_FAULT_STACK_LEAST, or four times the
   least the kernel asks of one (AT_MINSIGSTKSZ: a signal's frame with the
   processor's whole register state; 3,632 bytes on a processor with
   AVX-512) when that is more, in whole pages */
static unsigned long port_fault_stack_bytes(void)
{
	unsigned long bytes = 4 * getauxval(AT_MINSIGSTKSZ), page = port_fault_page();
	if (bytes < PORT_FAULT_STACK_LEAST)
		bytes = PORT_FAULT_STACK_LEAST;
	return (bytes + page - 1) / page * page;
}

/* Return the first slot with this thread number, or NULL if none matches.
   Pass zero to find a free slot. */
static struct port_fault_thread *port_fault_find(int thread)
{
	int i;
	for (i = 0; i < PORT_FAULT_THREADS; i++)
		if (__atomic_load_n(&port_fault_threads[i].thread, __ATOMIC_ACQUIRE) == thread)
			return &port_fault_threads[i];
	return NULL;
}

/* Gives the ends of the stack of the thread with this number in *low and *high.
   Returns 1 if the table has them, and 0 if it does not. */
static int port_fault_stack_ends(int thread, uint32_t *low, uint32_t *high)
{
	const struct port_fault_thread *slot = port_fault_find(thread);
	if (!slot)
		return 0;
	*high = slot->high;
	*low = slot->low;
	return *high != 0 && *low < *high;
}

/* frees a slot of the table */
static void port_fault_forget(struct port_fault_thread *slot)
{
	slot->high = 0;
	__atomic_store_n(&slot->thread, 0, __ATOMIC_RELEASE);
}

/* the calling thread's stack put in the table (a slot taken first, then
   its ends written); no new slot when the table is full */
static void port_fault_record(int thread)
{
	pthread_attr_t attributes;
	void *bottom;
	size_t size;
	struct port_fault_thread *slot = port_fault_find(thread);
	int i;
	if (pthread_getattr_np(pthread_self(), &attributes) != 0)
		return;
	if (pthread_attr_getstack(&attributes, &bottom, &size) == 0 && size > 0)
	{
		for (i = 0; !slot && i < PORT_FAULT_THREADS; i++)
			if (__sync_bool_compare_and_swap(&port_fault_threads[i].thread, 0, thread))
				slot = &port_fault_threads[i];
		if (slot)
		{
			slot->high = 0;
			slot->low = (uint32_t)(uintptr_t)bottom;
			__sync_synchronize();
			slot->high = (uint32_t)((uintptr_t)bottom + size);
		}
	}
	pthread_attr_destroy(&attributes);
}

/* the key's destructor, when a thread that asked for an alternate stack
   ends: its slot freed, and the runtime's stack taken off if still in
   use, and unmapped in either case */
static void port_fault_thread_end(void *mapping)
{
	struct port_fault_thread *slot = port_fault_find(port_fault_thread_id());
	if (slot)
		port_fault_forget(slot);
	if (mapping != PORT_FAULT_KEPT)
	{
		unsigned long page = port_fault_page();
		stack_t now, off;
		if (sigaltstack(NULL, &now) == 0 && !(now.ss_flags & SS_DISABLE) &&
				now.ss_sp == (char *)mapping + page)
		{
			memset(&off, 0, sizeof(off));
			off.ss_flags = SS_DISABLE;
			sigaltstack(&off, NULL);
		}
		munmap(mapping, page + port_fault_stack_bytes());
	}
}

/* Keep the id of the thread that forks. The child finds its slot by it. */
static void port_fault_before_fork(void)
{
	port_fault_forking = port_fault_thread_id();
}

/* The child's side of the fork: give its thread the slot of the one that forked, and free the others. */
static void port_fault_child(void)
{
	int me = port_fault_thread_id(), i;
	for (i = 0; i < PORT_FAULT_THREADS; i++)
	{
		int thread = __atomic_load_n(&port_fault_threads[i].thread, __ATOMIC_ACQUIRE);
		if (thread == port_fault_forking && thread != 0)
			__atomic_store_n(&port_fault_threads[i].thread, me, __ATOMIC_RELEASE);
		else if (thread != 0)
			port_fault_forget(&port_fault_threads[i]);
	}
}

/* Make the thread key and ask for the two calls at a fork, once for the program. */
static void port_fault_start(void)
{
	port_fault_keyed = pthread_key_create(&port_fault_key, port_fault_thread_end) == 0;
	pthread_atfork(port_fault_before_fork, NULL, port_fault_child);
}

/* Return 1 if the calling thread has an alternate signal stack, whether
   it already has one or this call installs one. Return 0 on failure or
   if HALO2_PORT_FAULT_STACK is "0". Try to record the normal stack's
   bounds too. Success does not guarantee that they are in the table.
   See host_faults.h for when to call this function. */
int PORT_HOST_CALL port_host_fault_stack(void)
{
	unsigned long page = port_fault_page(), bytes = port_fault_stack_bytes();
	int thread = port_fault_thread_id();
	stack_t now, ours;
	void *mapping;
	if (port_setting_off("HALO2_PORT_FAULT_STACK"))
		return 0;
	pthread_once(&port_fault_once, port_fault_start);
	if (sigaltstack(NULL, &now) != 0)
		return 0;
	if (!(now.ss_flags & SS_DISABLE))
	{
		/* one of its own (or the runtime's, from an earlier call): kept */
		if (port_fault_keyed && (pthread_getspecific(port_fault_key) ||
			pthread_setspecific(port_fault_key, PORT_FAULT_KEPT) == 0))
			port_fault_record(thread);
		return 1;
	}
	/* A stack we allocate needs its thread's destructor to return it. */
	if (!port_fault_keyed)
		return 0;
	mapping = mmap(NULL, page + bytes, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_STACK, -1, 0);
	if (mapping == MAP_FAILED)
		return 0;
	/* the page below the stack faults, so a handler that runs out of it
	   ends there and writes nothing over other memory */
	if (mprotect(mapping, page, PROT_NONE) != 0 || pthread_setspecific(port_fault_key, mapping) != 0)
	{
		munmap(mapping, page + bytes);
		return 0;
	}
	memset(&ours, 0, sizeof(ours));
	ours.ss_sp = (char *)mapping + page;
	ours.ss_size = bytes;
	if (sigaltstack(&ours, NULL) != 0)
	{
		if (pthread_setspecific(port_fault_key, NULL) == 0)
			munmap(mapping, page + bytes);
		return 0;
	}
	port_fault_record(thread);
	return 1;
}

#endif
