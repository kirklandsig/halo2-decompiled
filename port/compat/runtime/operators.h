/* Microsoft C++ new and delete for clang. Record addresses returned by
   new so delete stops the program on an unrecorded nonnull address.
   A direct call to free leaves the address in the table. If allocation
   or recording fails, new returns null. The game checks for null before
   running a constructor.
   Part of msvc_runtime.c. */
#if defined(__clang__)
void *port_operator_new(size_t size) __asm__("??2@YAPAXI@Z");
void *port_operator_new_array(size_t size) __asm__("??_U@YAPAXI@Z");
void port_operator_delete(void *block) __asm__("??3@YAXPAX@Z");
void port_operator_delete_array(void *block) __asm__("??_V@YAXPAX@Z");

#define PORT_HEAP_FIRST_BITS 10 /* Start with 1,024 slots. */

static void **port_heap_table;         /* NULL marks an empty slot. */
static unsigned int port_heap_bits;    /* 0 before the first block */
static size_t port_heap_blocks;        /* occupied slots */
static volatile int port_heap_lock;

/* Return the first table slot to search for this address.
   Drop the three alignment bits before hashing it. */
static size_t port_heap_home(const void *block, unsigned int bits)
{
	return (size_t)(((unsigned int)(size_t)block >> 3) * 2654435761u) >> (32 - bits);
}

/* Find the slot holding block or the first empty slot on its search path. */
static size_t port_heap_slot(void *const *table, unsigned int bits, const void *block)
{
	size_t mask = ((size_t)1 << bits) - 1;
	size_t i = port_heap_home(block, bits);
	while (table[i] && table[i] != block)
		i = (i + 1) & mask;
	return i;
}

/* Enter block in the table, which must have an empty slot. Return one if
   the entry is new and zero if the block was there already. */
static int port_heap_put(void **table, unsigned int bits, void *block)
{
	size_t i = port_heap_slot(table, bits, block);
	if (table[i])
		return 0;
	table[i] = block;
	return 1;
}

/* Record block under the caller's lock. Grow before the table exceeds
   half capacity. Return zero if the new table cannot be allocated. */
static int port_heap_note(void *block)
{
	if (!port_heap_bits || (port_heap_blocks + 1) * 2 > ((size_t)1 << port_heap_bits)) {
		unsigned int bits = port_heap_bits ? port_heap_bits + 1 : PORT_HEAP_FIRST_BITS;
		void **table = bits < 32 ? (void **)calloc((size_t)1 << bits, sizeof(void *)) : NULL;
		size_t i;
		if (!table)
			return 0;
		for (i = 0; port_heap_bits && i < ((size_t)1 << port_heap_bits); i++)
			if (port_heap_table[i])
				port_heap_put(table, bits, port_heap_table[i]);
		free(port_heap_table);
		port_heap_table = table;
		port_heap_bits = bits;
	}
	/* Count an address only once if the game freed it directly and
	   malloc returns it again. */
	port_heap_blocks += port_heap_put(port_heap_table, port_heap_bits, block);
	return 1;
}

/* Return the slot that holds block, or -1 if the address is absent.
   The caller holds the lock while the slot number is in use. */
static long port_heap_find(const void *block)
{
	size_t i;
	if (!port_heap_bits || !block)
		return -1;
	i = port_heap_slot(port_heap_table, port_heap_bits, block);
	return port_heap_table[i] ? (long)i : -1;
}

/* Remove a recorded address under the caller's lock. Return zero if it was absent. */
static int port_heap_forget(const void *block)
{
	size_t mask = ((size_t)1 << port_heap_bits) - 1;
	long found = port_heap_find(block);
	size_t gap, slot;
	if (found < 0)
		return 0;
	/* Close the gap only with an entry whose search passes through it.
	   Compare distances from home modulo the table size so a run can wrap. */
	gap = slot = (size_t)found;
	for (;;) {
		size_t home;
		slot = (slot + 1) & mask;
		if (!port_heap_table[slot])
			break;
		home = port_heap_home(port_heap_table[slot], port_heap_bits);
		if (((gap - home) & mask) >= ((slot - home) & mask))
			continue;
		port_heap_table[gap] = port_heap_table[slot];
		gap = slot;
	}
	port_heap_table[gap] = NULL;
	port_heap_blocks--;
	return 1;
}

#ifdef __APPLE__
/* On the Mac the game's four-byte addresses lie in a window of memory that
   starts at GUEST_BIAS. Add this base to such an address before looking up
   the full pointer in the table. */
#include "../../macos/pass/guest_bias.h"
#define PORT_HEAP_WHOLE(block) \
	((block) && !((unsigned long long)(size_t)(block) >> 32) \
		? (void *)(size_t)(GUEST_BIAS | (unsigned long long)(size_t)(block)) : (void *)(block))
#else
#define PORT_HEAP_WHOLE(block) ((void *)(block))
#endif

/* Return true if the address is still recorded for operator new.
   Leave the block and the table unchanged. A direct call to free
   leaves the address recorded. */
int port_operator_new_owns(const void *block)
{
	int owns;
	port_spin_lock(&port_heap_lock);
	owns = port_heap_find(PORT_HEAP_WHOLE(block)) >= 0;
	__sync_lock_release(&port_heap_lock);
	return owns;
}

/* Returns the number of distinct addresses still recorded for operator new.
   A direct call to free leaves the address in the count. */
size_t port_operator_new_blocks(void)
{
	size_t blocks;
	port_spin_lock(&port_heap_lock);
	blocks = port_heap_blocks;
	__sync_lock_release(&port_heap_lock);
	return blocks;
}

static void *port_heap_allocate(size_t size)
{
	void *block = malloc(size ? size : 1);
	if (block) {
		int noted;
		port_spin_lock(&port_heap_lock);
		noted = port_heap_note(block);
		__sync_lock_release(&port_heap_lock);
		if (!noted) {
			free(block);
			block = NULL;
		}
	}
	return block;
}

/* Write the low 32 bits as eight hex digits. Return the next position
   so the caller can continue the message without a terminator here. */
static char *port_stop_hex(char *p, unsigned long value)
{
	int shift;
	for (shift = 28; shift >= 0; shift -= 4)
		*p++ = "0123456789ABCDEF"[(value >> shift) & 15];
	return p;
}

static void port_heap_release(void *block, const char *name, void *caller)
{
	int noted;
	if (!block)
		return;
	block = PORT_HEAP_WHOLE(block);
	port_spin_lock(&port_heap_lock);
	noted = port_heap_forget(block);
	__sync_lock_release(&port_heap_lock);
	if (!noted) {
		char message[256];
		char *p = message;
		strcpy(p, "port runtime: ");
		strcat(p, name);
		strcat(p, " of 0x");
		p = port_stop_hex(p + strlen(p), (unsigned long)(size_t)block);
		strcpy(p, ", called from 0x");
		p = port_stop_hex(p + strlen(p), (unsigned long)(size_t)caller);
		strcpy(p, ": operator new did not return this address, or it was released "
		          "before (an object in a pool must be released to its pool). "
		          "Stopping.\n");
		port_stop(message);
	}
	free(block);
}

void *port_operator_new(size_t size)
{
	return port_heap_allocate(size);
}

void *port_operator_new_array(size_t size)
{
	return port_heap_allocate(size);
}

void port_operator_delete(void *block)
{
	port_heap_release(block, "operator delete", __builtin_return_address(0));
}

void port_operator_delete_array(void *block)
{
	port_heap_release(block, "operator delete[]", __builtin_return_address(0));
}
#endif
