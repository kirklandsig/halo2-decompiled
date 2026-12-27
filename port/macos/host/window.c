/* port/macos/host/window.c reserves and manages the 4 GB that the game's 4-byte addresses cover in a Mac process
   (pass/guest_bias.h). Start at reserve. It reserves the whole window with no access before the port's startup code runs.
   window_pages hands out pages. Outside the console's physical memory, pages gain access on allocation and lose it
   on release. window_alloc takes blocks from those pages through one of two heaps. The default heap groups free blocks
   by size. The older heap keeps one list. */
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <mach-o/loader.h>
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

#include "../pass/guest_bias.h"
#define SHARED(name)
#include "../pass/shared.h"
#include "window.h"

#define PAGE 0x4000ULL
/* The program's second mapping (mirror) lies above the first megabyte, followed by the shared variables
   at SHARED_AT (pass/shared.h) and the image at 0x20000000 (link_game.py). Allocations run from FIRST up to END,
   where the first thread's stack begins (loader/loader.c). The console's physical memory follows. */
#define FIRST 0x30000000u
#define END 0x70000000u
/* the console's physical memory, all there from the start, and the second view the video code writes through */
#define PHYSICAL 0x80000000u
#define PHYSICAL_SIZE 0x04000000u
#define VIEW 0xf0000000u

static int physical(uint64_t at) { return at >= PHYSICAL && at < (uint64_t)PHYSICAL + PHYSICAL_SIZE; }

static void stop(const char *what)
{
    fprintf(stderr, "window: %s\n", what);
    exit(2);
}

/* the same memory at a second address */
static void map_second_view(uint64_t to, uint64_t from, uint64_t size)
{
    mach_vm_address_t target = to;
    vm_prot_t now, most;
    if (mach_vm_remap(mach_task_self(), &target, size, 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(), from,
                      FALSE, &now, &most, VM_INHERIT_NONE) != KERN_SUCCESS)
        stop("cannot map memory a second time");
}

/* starts the program again, for another place of the system's choice; after 16 such starts it gives up */
static void another_place(void)
{
    const char *tries = getenv("HALO2_MAC_TRIES");
    int n = tries ? atoi(tries) : 0;
    char next[16], path[4096];
    uint32_t size = sizeof(path);
    snprintf(next, sizeof(next), "%d", n + 1);
    if (n < 16 && !_NSGetExecutablePath(path, &size) && !setenv("HALO2_MAC_TRIES", next, 1))
        execv(path, *_NSGetArgv());
    stop("the program's own addresses are not free in the window");
}

/* The game keeps 4 bytes of an address: of one of this program's own variables or functions too. So the program is also
   mapped where those 4 bytes and the window's base lead. It is linked high (build_host.py) to leave them free. */
static void mirror(void)
{
    /* The system lists the images it has loaded. The game's program is not always the first: a library that a tool
       puts in (DYLD_INSERT_LIBRARIES) stands before it. */
    uint32_t executable_index = 0;
    while (executable_index < _dyld_image_count() && _dyld_get_image_header(executable_index)->filetype != MH_EXECUTE)
        ++executable_index;
    if (executable_index == _dyld_image_count())
        stop("the program does not find itself in memory");
    const struct mach_header_64 *header = (const void *)_dyld_get_image_header(executable_index);
    intptr_t slide = _dyld_get_image_vmaddr_slide(executable_index);
    const struct load_command *command = (const void *)(header + 1);
    for (uint32_t i = 0; i < header->ncmds; ++i, command = (const void *)((const char *)command + command->cmdsize)) {
        const struct segment_command_64 *segment = (const void *)command;
        if (command->cmd != LC_SEGMENT_64 || !strcmp(segment->segname, "__PAGEZERO") ||
            !strcmp(segment->segname, "__LINKEDIT") || !segment->vmsize)
            continue;
        uint64_t from = segment->vmaddr + slide;
        uint32_t low = (uint32_t)from;
        /* the system picks the program's place anew each time: once in a while it is too high, or in the first megabyte,
           where a null pointer of the game's would no longer be caught */
        if (low < 0x100000u || low + segment->vmsize > SHARED_AT)
            another_place();
        map_second_view(GUEST_BIAS | low, from, segment->vmsize);
    }
}

/* Reserves the window and maps the shared variables, both views of the console's memory and the program itself.
   This runs before the port's startup code because that code already allocates blocks. */
static void reserve(void)
{
    if (mmap((void *)GUEST_BIAS, 0x100000000ULL, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0) != (void *)GUEST_BIAS) {
        fprintf(stderr, "the window at %#llx is not free\n", GUEST_BIAS);
        exit(2);
    }
    if (mmap((void *)(GUEST_BIAS | SHARED_AT), SHARED_ROOM, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED,
             -1, 0) == MAP_FAILED ||
        mmap((void *)(GUEST_BIAS | PHYSICAL), PHYSICAL_SIZE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED,
             -1, 0) == MAP_FAILED)
        stop("cannot map the console's memory");
    map_second_view(GUEST_BIAS | VIEW, GUEST_BIAS | PHYSICAL, PHYSICAL_SIZE);
    mirror();
}

/* the Mac's linker does not order constructors across files, so whoever comes first reserves */
static pthread_once_t reserved = PTHREAD_ONCE_INIT;
void port_mac_window_ready(void) { pthread_once(&reserved, reserve); }
__attribute__((constructor)) static void reserve_at_start(void) { port_mac_window_ready(); }

/* ---- pages ---- */

#define RUNS_MOST 4096
struct run { uint32_t at, size; };
static struct run runs[RUNS_MOST]; /* what is taken, unordered */
static int run_count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* Return the one-based index of an overlapping run, or 0 if the range is free. */
static int overlapping_run_number(uint64_t at, uint64_t size)
{
    for (int i = 0; i < run_count; ++i)
        if (at < (uint64_t)runs[i].at + runs[i].size && runs[i].at < at + size)
            return i + 1;
    return 0;
}

/* Round a byte count up to whole Mac pages for mappings and thread stacks (compat.c). */
uint64_t window_round_up(uint64_t size)
{
    return (size + PAGE - 1) & ~(PAGE - 1);
}

/* Clear physical memory already mapped by reserve, or map fresh pages elsewhere. Return 1 on success. */
static int prepare_pages(uint64_t at, uint64_t length)
{
    void *start = (void *)(GUEST_BIAS | at);
    if (physical(at)) {
        memset(start, 0, length);
        return 1;
    }
    return mmap(start, length, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) != MAP_FAILED;
}

void *window_pages(size_t size, uint32_t fixed)
{
    uint64_t at = fixed & ~(PAGE - 1);
    uint64_t length = window_round_up((uint64_t)fixed + size) - at;
    void *result = NULL;
    port_mac_window_ready();
    pthread_mutex_lock(&lock);
    /* the first gap that is long enough */
    if (!fixed)
        for (at = FIRST; at + length <= END; ) {
            int run_number = overlapping_run_number(at, length);
            if (!run_number)
                break;
            at = (uint64_t)runs[run_number - 1].at + runs[run_number - 1].size;
        }
    if (length && run_count < RUNS_MOST && (fixed ? !overlapping_run_number(at, length) : at + length <= END) &&
        prepare_pages(at, length)) {
        runs[run_count++] = (struct run){(uint32_t)at, (uint32_t)length};
        result = (void *)(GUEST_BIAS | (fixed ? fixed : at));
    }
    pthread_mutex_unlock(&lock);
    return result;
}

int window_release(void *address)
{
    uint32_t at = (uint32_t)(uintptr_t)address & ~(uint32_t)(PAGE - 1);
    int found = 0;
    pthread_mutex_lock(&lock);
    for (int i = 0; i < run_count; ++i)
        if (runs[i].at == at) {
            if (!physical(at))
                mmap((void *)(GUEST_BIAS | at), runs[i].size, PROT_NONE, MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0);
            runs[i] = runs[--run_count];
            found = 1;
            break;
        }
    pthread_mutex_unlock(&lock);
    return found;
}

/* ---- the heap ----

   A block knows the size of the one before it, a freed block joins its free neighbours, and free blocks lie in lists by
   size: 16 bytes apart up to 1 KB, then four lists to each power of two. An allocation may still search its whole list.
   What the caller gets begins behind the block's header of 16 bytes, whose first 8 are the block's size, header
   included (port_mac_realloc reads it). */

#define HEADER_SIZE 16
#define HEAP_ALIGNMENT 16ULL
#define HEAP_GROWS 0x400000 /* the pages taken at a time, in bytes, where one block does not need more */
#define SMALLEST_REST 64    /* what is left over of a block becomes one of its own from this size on */
#define HEAP_USED 0x75736564u
#define HEAP_FREE 0x66726565u
#define HEAP_FIRST_POWER 10 /* sizes below 2^10 have one list per aligned size */
#define HEAP_EXACT ((1u << HEAP_FIRST_POWER) / HEAP_ALIGNMENT)
#define HEAP_SUBDIVISION_BITS 2 /* bits below the leading one select a list within each power of two */
#define HEAP_LISTS_PER_POWER (1u << HEAP_SUBDIVISION_BITS)
#define HEAP_BINS (HEAP_EXACT + (32 - HEAP_FIRST_POWER) * HEAP_LISTS_PER_POWER)
struct head { uint64_t size; uint32_t before, state; };
struct loose { struct head head; struct loose *next, *back; };
static pthread_mutex_t heap = PTHREAD_MUTEX_INITIALIZER; /* for all of this, and for the older heap */
static struct loose *bins[HEAP_BINS];
static uint64_t bin_bits[(HEAP_BINS + 63) / 64]; /* a bit for each list that has a block */

/* the list of a size below 4 GB */
static unsigned bin_of(uint64_t size)
{
    if (size < HEAP_EXACT * HEAP_ALIGNMENT)
        return (unsigned)(size / HEAP_ALIGNMENT);
    unsigned power = 63 - __builtin_clzll(size);
    unsigned subdivision = (size >> (power - HEAP_SUBDIVISION_BITS)) & (HEAP_LISTS_PER_POWER - 1);
    return HEAP_EXACT + (power - HEAP_FIRST_POWER) * HEAP_LISTS_PER_POWER + subdivision;
}

static struct head *after(struct head *b) { return (struct head *)((char *)b + b->size); }

static void bin_put(struct head *b)
{
    unsigned i = bin_of(b->size);
    struct loose *l = (struct loose *)b;
    b->state = HEAP_FREE;
    l->back = NULL;
    l->next = bins[i];
    if (l->next)
        l->next->back = l;
    bins[i] = l;
    bin_bits[i / 64] |= 1ULL << (i % 64);
}

static void bin_take(struct head *b)
{
    unsigned i = bin_of(b->size);
    struct loose *l = (struct loose *)b;
    if (l->next)
        l->next->back = l->back;
    if (l->back)
        l->back->next = l->next;
    else {
        bins[i] = l->next;
        if (!bins[i])
            bin_bits[i / 64] &= ~(1ULL << (i % 64));
    }
}

/* a free block of at least NEED bytes, out of its list; NULL for none */
static struct head *bin_find(uint64_t need)
{
    unsigned own = bin_of(need), i = own + 1;
    struct loose *l = bins[own];
    /* a list of one size: its first fits. A list of several: a few are tried, and else a larger list's first */
    for (int tried = 0; l && tried < 16; l = l->next, ++tried)
        if (l->head.size >= need)
            goto found;
    for (; i < HEAP_BINS; i = (i / 64 + 1) * 64) {
        uint64_t bits = bin_bits[i / 64] >> (i % 64);
        if (bits) {
            l = bins[i + __builtin_ctzll(bits)];
            goto found;
        }
    }
    for (; l; l = l->next) /* before the heap grows: the rest of its own list */
        if (l->head.size >= need)
            goto found;
    return NULL;
found:
    bin_take(&l->head);
    return &l->head;
}

/* Take a block from the size bins, splitting it if there is room for another block. */
static void *heap_alloc(uint64_t need)
{
    pthread_mutex_lock(&heap);
    struct head *b = bin_find(need);
    if (!b) {
        /* a new run of pages, closed by a head no block joins past */
        uint64_t grow = need + HEADER_SIZE < HEAP_GROWS ? HEAP_GROWS : window_round_up(need + HEADER_SIZE);
        b = window_pages(grow, 0);
        if (b) {
            b->size = grow - HEADER_SIZE;
            b->before = 0;
            *after(b) = (struct head){0, (uint32_t)b->size, HEAP_USED};
        }
    }
    if (b) {
        if (b->size - need >= SMALLEST_REST) {
            struct head *rest = (struct head *)((char *)b + need);
            rest->size = b->size - need;
            rest->before = (uint32_t)need;
            b->size = need;
            after(rest)->before = (uint32_t)rest->size;
            bin_put(rest);
        }
        b->state = HEAP_USED;
    }
    pthread_mutex_unlock(&heap);
    return b;
}

static void heap_free(struct head *b)
{
    pthread_mutex_lock(&heap);
    if (b->state == HEAP_USED && b->size) { /* a block freed twice stays as it is */
        struct head *next = after(b);
        b->state = HEAP_FREE;
        if (next->state == HEAP_FREE) {
            bin_take(next);
            b->size += next->size;
        }
        if (b->before) {
            struct head *last = (struct head *)((char *)b - b->before);
            if (last->state == HEAP_FREE) {
                bin_take(last);
                last->size += b->size;
                b = last;
            }
        }
        after(b)->before = (uint32_t)b->size;
        bin_put(b);
    }
    pthread_mutex_unlock(&heap);
}

/* ---- the older heap (HALO2_PORT_MACOS_HEAP=0) ----

   All free blocks lie in one list, and none are joined. An allocation takes the first that is large enough, so it takes
   the longer the longer the game runs: after half an hour of play one frame's new textures could take 30 ms. The header
   has the same place and begins with the same size. */

struct block { uint64_t size; struct block *next; };
static struct block *unused;

static void *older_alloc(uint64_t need)
{
    pthread_mutex_lock(&heap);
    struct block **link = &unused, *b = NULL;
    for (; *link; link = &(*link)->next)
        if ((*link)->size >= need) {
            b = *link;
            break;
        }
    if (!b) {
        uint64_t grow = need < HEAP_GROWS ? HEAP_GROWS : window_round_up(need);
        b = window_pages(grow, 0);
        if (b) {
            b->size = grow;
            b->next = *link;
            *link = b;
        }
    }
    if (b) {
        if (b->size - need >= SMALLEST_REST) {
            struct block *rest = (struct block *)((char *)b + need);
            rest->size = b->size - need;
            rest->next = b->next;
            *link = rest;
            b->size = need;
        } else
            *link = b->next;
    }
    pthread_mutex_unlock(&heap);
    return b;
}

static void older_free(struct block *b)
{
    pthread_mutex_lock(&heap);
    b->next = unused;
    unused = b;
    pthread_mutex_unlock(&heap);
}

/* ---- the heap's calls ---- */

/* Returns true for the heap with free lists by size. HALO2_PORT_MACOS_HEAP=0 selects the older heap.
   The first allocation fixes the choice for the whole run. */
static int binned(void)
{
    static int chosen = -1;
    int now = __atomic_load_n(&chosen, __ATOMIC_RELAXED);
    if (now < 0) {
        const char *asked = getenv("HALO2_PORT_MACOS_HEAP");
        now = !asked || strcmp(asked, "0");
        __atomic_store_n(&chosen, now, __ATOMIC_RELAXED);
    }
    return now;
}

/* Both heaps need a header and at least one 16-byte unit, even for a zero-byte request. */
static uint64_t block_size(size_t size)
{
    uint64_t payload = size ? size : 1;
    return HEADER_SIZE + ((payload + HEAP_ALIGNMENT - 1) & ~(HEAP_ALIGNMENT - 1));
}

/* Find the header from either a host pointer or the game's four-byte payload address. */
static void *block_header(void *address)
{
    return (void *)((GUEST_BIAS | (uint32_t)(uintptr_t)address) - HEADER_SIZE);
}

/* Return the host pointer to the first byte after either heap's header. */
static void *block_payload(void *header)
{
    return (char *)header + HEADER_SIZE;
}

/* Both heaps store the total block size first. Only the bytes after the header belong to the caller. */
static size_t window_block_capacity(const void *header)
{
    return *(const uint64_t *)header - HEADER_SIZE;
}

void *window_alloc(size_t size, int zero)
{
    if (size > END - FIRST) /* more than there is; the heaps' own sums and lists end not far above it */
        return NULL;
    uint64_t need = block_size(size);
    void *block = binned() ? heap_alloc(need) : older_alloc(need);
    if (!block)
        return NULL;
    void *payload = block_payload(block);
    if (zero)
        memset(payload, 0, window_block_capacity(block));
    return payload;
}

void window_free(void *address)
{
    if (!address)
        return;
    void *b = block_header(address);
    if (binned())
        heap_free(b);
    else
        older_free(b);
}

/* Resize a block from either heap, leaving the original block intact if allocation fails. */
void *port_mac_realloc(void *block, size_t size)
{
    void *grown = window_alloc(size, 0);
    if (grown && block) {
        void *header = block_header(block);
        size_t old = window_block_capacity(header);
        memcpy(grown, block_payload(header), old < size ? old : size);
        window_free(block);
    }
    return grown;
}
