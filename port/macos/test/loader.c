/* port/macos/test/loader.c: reserves the window at GUEST_BIAS, puts a statically linked arm64-32 image in it at its
   own addresses, and calls its entry on a stack inside the window. For guest_test.cpp: it trusts its input. */
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "../pass/guest_bias.h"

#define WINDOW 0x100000000ULL
#define PAGE 0x4000ULL
#define THUNKS 0x30000000u /* stubs that lead out to the host, then the table of their addresses */
#define STACK 0x40000000u
#define STACK_SIZE 0x800000u

typedef struct {
    unsigned char ident[16];
    uint16_t type, machine;
    uint32_t version;
    uint64_t entry, phoff, shoff;
    uint32_t flags;
    uint16_t ehsize, phentsize, phnum, shentsize, shnum, shstrndx;
} header;
typedef struct {
    uint32_t type, flags;
    uint64_t offset, vaddr, paddr, filesz, memsz, align;
} segment;

static void *at(uint32_t address) { return (void *)(GUEST_BIAS | address); }

static void fail(const char *why)
{
    perror(why);
    exit(2);
}

/* what the game's side calls: an address arrives in 4 bytes, with zeros above */
static void host_print(uint64_t text) { printf("guest says: %s\n", (char *)at((uint32_t)text)); }
static int host_apply(uint64_t callback, int value)
{
    int (*f)(int) = (int (*)(int))at((uint32_t)callback);
    return f(value) + 1;
}

static uint32_t entry_address;
static int result;

static void *run(void *unused)
{
    (void)unused;
    int (*entry)(uint64_t) = (int (*)(uint64_t))at(entry_address);
    result = entry(THUNKS + 0x100);
    return NULL;
}

static void load(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        fail(path);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    unsigned char *image = malloc(size);
    if (fread(image, 1, size, file) != (size_t)size)
        fail("read");
    fclose(file);

    header *h = (header *)image;
    segment *segments = (segment *)(image + h->phoff);
    for (int i = 0; i < h->phnum; ++i) {
        segment *s = &segments[i];
        if (s->type != 1 || !s->memsz)
            continue;
        uint64_t first = s->vaddr & ~(PAGE - 1), end = (s->vaddr + s->memsz + PAGE - 1) & ~(PAGE - 1);
        if (mprotect(at(first), end - first, PROT_READ | PROT_WRITE))
            fail("mprotect for loading");
        memcpy(at(s->vaddr), image + s->offset, s->filesz);
        int protection = (s->flags & 4 ? PROT_READ : 0) | (s->flags & 2 ? PROT_WRITE : 0) |
                         (s->flags & 1 ? PROT_EXEC : 0);
        if (mprotect(at(first), end - first, protection))
            fail("mprotect");
        if (protection & PROT_EXEC)
            sys_icache_invalidate(at(first), end - first);
    }
    entry_address = (uint32_t)h->entry;
    free(image);
}

/* a 4-byte address cannot name a host function, so each gets a stub in the window: ldr x16, #8; br x16; address */
static void make_thunks(void)
{
    void *const functions[] = {(void *)host_print, (void *)host_apply};
    if (mprotect(at(THUNKS), PAGE, PROT_READ | PROT_WRITE))
        fail("mprotect for thunks");
    uint32_t *table = at(THUNKS + 0x100);
    for (int i = 0; i < 2; ++i) {
        uint32_t *code = at(THUNKS + i * 16);
        code[0] = 0x58000050;
        code[1] = 0xd61f0200;
        memcpy(code + 2, &functions[i], 8);
        table[i] = THUNKS + i * 16;
    }
    if (mprotect(at(THUNKS), PAGE, PROT_READ | PROT_EXEC))
        fail("mprotect thunks");
    sys_icache_invalidate(at(THUNKS), PAGE);
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    void *window = mmap((void *)GUEST_BIAS, WINDOW, PROT_NONE, MAP_PRIVATE | MAP_ANON, -1, 0);
    if (window != (void *)GUEST_BIAS) {
        fprintf(stderr, "the window at %#llx is not free (got %p)\n", GUEST_BIAS, window);
        return 2;
    }
    load(argv[1]);
    make_thunks();

    if (mprotect(at(STACK), STACK_SIZE, PROT_READ | PROT_WRITE))
        fail("mprotect stack");
    pthread_attr_t attributes;
    pthread_t thread = NULL;
    pthread_attr_init(&attributes);
    if (pthread_attr_setstack(&attributes, at(STACK), STACK_SIZE) || pthread_create(&thread, &attributes, run, NULL))
        fail("thread");
    pthread_join(thread, NULL);

    printf("passed %#x of 0x3ff\n", result);
    return result == 0x3ff ? 0 : 1;
}
