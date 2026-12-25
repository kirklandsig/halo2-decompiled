/* port/macos/host/window.c: the window's pages and its heap. The loader has reserved all 4 GB with no access; taking
   pages gives them access, giving them back maps them with none again. */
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
/* from 0: the program's second mapping (mirror); at 0x1f000000 the shared variables; at 0x20000000 the image; then the
   pages handed out, the stacks and the console's physical memory */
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
static void again(uint64_t to, uint64_t from, uint64_t size)
{
    mach_vm_address_t target = to;
    vm_prot_t now, most;
    if (mach_vm_remap(mach_task_self(), &target, size, 0, VM_FLAGS_FIXED | VM_FLAGS_OVERWRITE, mach_task_self(), from,
                      FALSE, &now, &most, VM_INHERIT_NONE) != KERN_SUCCESS)
        stop("cannot map memory a second time");
}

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
    const struct mach_header_64 *header = (const void *)_dyld_get_image_header(0);
    intptr_t slide = _dyld_get_image_vmaddr_slide(0);
    const struct load_command *command = (const void *)(header + 1);
    for (uint32_t i = 0; i < header->ncmds; ++i, command = (const void *)((const char *)command + command->cmdsize)) {
        const struct segment_command_64 *segment = (const void *)command;
        if (command->cmd != LC_SEGMENT_64 || !strcmp(segment->segname, "__PAGEZERO") ||
            !strcmp(segment->segname, "__LINKEDIT") || !segment->vmsize)
            continue;
        uint64_t from = segment->vmaddr + slide;
        uint32_t low = (uint32_t)from;
        /* the system picks the program's place anew each time: once in a while it is too low or too high */
        if (low < 0x100000u || low + segment->vmsize > SHARED_AT)
            another_place();
        again(GUEST_BIAS | low, from, segment->vmsize);
    }
}

struct run { uint32_t at, size; };
static struct run runs[4096]; /* what is taken, unordered */
static int run_count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

/* before the port's own start-up code, which already takes blocks */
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
    again(GUEST_BIAS | VIEW, GUEST_BIAS | PHYSICAL, PHYSICAL_SIZE);
    mirror();
}

/* the Mac's linker does not order constructors across files, so whoever comes first reserves */
static pthread_once_t reserved = PTHREAD_ONCE_INIT;
void port_mac_window_ready(void) { pthread_once(&reserved, reserve); }
__attribute__((constructor)) static void reserve_at_start(void) { port_mac_window_ready(); }

static int taken(uint64_t at, uint64_t size)
{
    for (int i = 0; i < run_count; ++i)
        if (at < (uint64_t)runs[i].at + runs[i].size && runs[i].at < at + size)
            return i + 1;
    return 0;
}

void *window_pages(size_t size, uint32_t fixed)
{
    uint64_t length = (size + PAGE - 1) & ~(PAGE - 1), at = fixed & ~(PAGE - 1);
    if (fixed)
        length = ((uint64_t)fixed + size + PAGE - 1 & ~(PAGE - 1)) - at;
    void *result = NULL;
    pthread_once(&reserved, reserve);
    pthread_mutex_lock(&lock);
    if (!fixed)
        for (at = FIRST; at + length <= END; ) {
            int hit = taken(at, length);
            if (!hit)
                break;
            at = (uint64_t)runs[hit - 1].at + runs[hit - 1].size;
        }
    if (length && run_count < 4096 && (fixed ? !taken(at, length) : at + length <= END) &&
        (physical(at) ? memset((void *)(GUEST_BIAS | at), 0, length) != NULL
                      : mmap((void *)(GUEST_BIAS | at), length, PROT_READ | PROT_WRITE,
                             MAP_PRIVATE | MAP_ANON | MAP_FIXED, -1, 0) != MAP_FAILED)) {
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

/* a plain first-fit heap: a block's size in the 16 bytes ahead of it, free blocks in one list */
struct block { uint64_t size; struct block *next; };
static struct block *unused;
static pthread_mutex_t heap = PTHREAD_MUTEX_INITIALIZER;

/* The heap. A block knows the size of the one before it, a freed block joins its free neighbours, and free blocks lie
   in lists by size: 16 bytes apart up to 1 KB, then four lists to each power of two. So an allocation's time does not
   grow with the run. A block's first 8 bytes are its size, header included (port_mac_realloc reads it). Under `heap`.
   HALO2_PORT_MACOS_HEAP=0: the one before it, further down, which looks along every free block and joins none: after
   half an hour of play one frame's new textures could take it 30 ms. */
#define HEAP_USED 0x75736564u
#define HEAP_FREE 0x66726565u
#define HEAP_EXACT 64
#define HEAP_BINS (HEAP_EXACT + 22 * 4)
struct head { uint64_t size; uint32_t before, state; };
struct loose { struct head head; struct loose *next, *back; };
static struct loose *bins[HEAP_BINS];
static uint64_t bin_bits[(HEAP_BINS + 63) / 64];

static unsigned bin_of(uint64_t size)
{
    if (size < HEAP_EXACT * 16)
        return (unsigned)(size >> 4);
    unsigned power = 63 - __builtin_clzll(size);
    return HEAP_EXACT + (power - 10) * 4 + (unsigned)(size >> (power - 2) & 3);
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
    else if (!(bins[i] = l->next))
        bin_bits[i / 64] &= ~(1ULL << (i % 64));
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

static void *heap_alloc(size_t size, int zero)
{
    uint64_t need = ((size ? size : 1) + 15 & ~15ULL) + 16;
    pthread_mutex_lock(&heap);
    struct head *b = bin_find(need);
    if (!b) {
        /* a new run of pages, closed by a head no block joins past */
        uint64_t grow = need + 16 < 0x400000 ? 0x400000 : need + 16 + PAGE - 1 & ~(PAGE - 1);
        b = window_pages(grow, 0);
        if (b) {
            b->size = grow - 16;
            b->before = 0;
            *after(b) = (struct head){0, (uint32_t)b->size, HEAP_USED};
        }
    }
    if (b) {
        if (b->size - need >= 64) {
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
    if (!b)
        return NULL;
    if (zero)
        memset((char *)b + 16, 0, b->size - 16);
    return (char *)b + 16;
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

/* which heap: the environment's word at the first allocation, for the whole run */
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

void *window_alloc(size_t size, int zero)
{
    if (binned())
        return heap_alloc(size, zero);
    uint64_t need = ((size ? size : 1) + 15 & ~15ULL) + 16;
    pthread_mutex_lock(&heap);
    struct block **link = &unused, *b = NULL;
    for (; *link; link = &(*link)->next)
        if ((*link)->size >= need) {
            b = *link;
            break;
        }
    if (!b) {
        uint64_t grow = need < 0x400000 ? 0x400000 : need + PAGE - 1 & ~(PAGE - 1);
        b = window_pages(grow, 0);
        if (b) {
            b->size = grow;
            b->next = *link;
            *link = b;
        }
    }
    if (b) {
        if (b->size - need >= 64) {
            struct block *rest = (struct block *)((char *)b + need);
            rest->size = b->size - need;
            rest->next = b->next;
            *link = rest;
            b->size = need;
        } else
            *link = b->next;
    }
    pthread_mutex_unlock(&heap);
    if (!b)
        return NULL;
    if (zero)
        memset((char *)b + 16, 0, b->size - 16);
    return (char *)b + 16;
}

void window_free(void *address)
{
    if (!address)
        return;
    struct block *b = (struct block *)((GUEST_BIAS | (uint32_t)(uintptr_t)address) - 16);
    if (binned()) {
        heap_free((struct head *)b);
        return;
    }
    pthread_mutex_lock(&heap);
    b->next = unused; /* neighbours are not joined yet */
    unused = b;
    pthread_mutex_unlock(&heap);
}
