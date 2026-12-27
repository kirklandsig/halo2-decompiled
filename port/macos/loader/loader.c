/* port/macos/loader/loader.c loads the game's image (port/macos/link_game.py) into the window at GUEST_BIAS and
   runs its static constructors and entry point. It trusts the image, which comes from the same checkout.
   Start at main for the order of operations. stopped reports the missing function's name or the function and fault
   address. With --explore it returns zero from a missing function so the game can continue. */
#include <execinfo.h>
#include <libkern/OSCacheControl.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/ucontext.h>
#include <unistd.h>

#include "../pass/guest_bias.h"
#include "../host/table.h"

#define WINDOW 0x100000000ULL /* reserved by host/window.c before main */
#define PAGE 0x4000ULL
#define STACK 0x70000000u
#define STACK_SIZE 0x800000u

/* ---- the image's file: ELF, 64-bit ---- */

enum { SEGMENT_LOADED = 1, SEGMENT_RUNS = 1, SEGMENT_WRITTEN = 2, SEGMENT_READ = 4 }; /* a segment's type, and its flags */
enum { SECTION_SYMBOLS = 2 };
enum { SYMBOL_KIND = 15, SYMBOL_FUNCTION = 2 }; /* in a symbol's info */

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
typedef struct {
    uint32_t name, type;
    uint64_t flags, addr, offset, size;
    uint32_t link, info;
    uint64_t addralign, entsize;
} section;
typedef struct {
    uint32_t name;
    unsigned char info, other;
    uint16_t shndx;
    uint64_t value, size;
} symbol;

static unsigned char *image;
static symbol *symbols;
static size_t symbol_count;
static const char *names;
static uint32_t constructors, constructors_end, start; /* the game's addresses of its list of constructors and its main */
/* --explore: a missing function answers 0. The first 2048 distinct trap addresses are listed once each, to see what the
   game asks for next. Its answers are wrong, so what comes after them is a hint only */
static int explore;
static uint64_t seen[2048];
static size_t seen_count;

static void *at(uint32_t address) { return (void *)(GUEST_BIAS | address); }

static void fail(const char *why)
{
    perror(why);
    exit(2);
}

/* the nearest function name at or below an address in the window */
static const char *name_of(uint64_t address, uint64_t *offset)
{
    const char *best = "?";
    uint64_t low = 0;
    if (address >= GUEST_BIAS && address < GUEST_BIAS + WINDOW) {
        uint64_t guest = address - GUEST_BIAS;
        for (size_t i = 0; i < symbol_count; ++i)
            if ((symbols[i].info & SYMBOL_KIND) == SYMBOL_FUNCTION && symbols[i].value <= guest && symbols[i].value >= low) {
                low = symbols[i].value;
                best = names + symbols[i].name;
            }
        *offset = guest - low;
    } else
        *offset = address;
    return best;
}

/* the handler of every signal that a fault sends, and of the trap in a stand-in (link_game.py) */
static void stopped(int signal, siginfo_t *info, void *context)
{
    ucontext_t *u = context;
    uint64_t pc = u->uc_mcontext->__ss.__pc, lr = u->uc_mcontext->__ss.__lr, offset, from;
    const char *here = name_of(pc, &offset), *caller = name_of(lr, &from);
    if (signal == SIGTRAP && explore) {
        size_t i = 0;
        while (i < seen_count && seen[i] != pc)
            ++i;
        if (i == seen_count && seen_count < sizeof(seen) / sizeof(seen[0])) {
            seen[seen_count++] = pc;
            printf("missing: %s (from %s)\n", here, caller);
            fflush(stdout);
        }
        u->uc_mcontext->__ss.__x[0] = 0;
        u->uc_mcontext->__ss.__pc = lr;
        return;
    }
    /* stdio in a handler is not safe in general; this process ends here */
    if (signal == SIGTRAP)
        printf("STOP: the image lacks %s\n", here);
    else
        printf("STOP: signal %d in %s+%#llx, address %p\n", signal, here, offset, info->si_addr);
    printf("  called from %s+%#llx\n", caller, from);
    fflush(stdout);
    if (signal != SIGTRAP) {
        void *frames[32];
        backtrace_symbols_fd(frames, backtrace(frames, sizeof(frames) / sizeof(frames[0])), 1);
    }
    _exit(3);
}

/* puts the image into the window, gives its stand-ins the Mac's functions, and finds where it starts */
static void load(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (!file)
        fail(path);
    fseek(file, 0, SEEK_END);
    long size = ftell(file);
    rewind(file);
    image = malloc(size);
    if (fread(image, 1, size, file) != (size_t)size)
        fail("read");
    fclose(file);

    header *h = (header *)image;
    segment *segments = (segment *)(image + h->phoff);
    for (int i = 0; i < h->phnum; ++i) {
        segment *s = &segments[i];
        if (s->type != SEGMENT_LOADED || !s->memsz)
            continue;
        if (s->vaddr + s->memsz > STACK) {
            fprintf(stderr, "the image reaches %#llx, past the stack's place\n", s->vaddr + s->memsz);
            exit(2);
        }
        uint64_t first = s->vaddr & ~(PAGE - 1), end = (s->vaddr + s->memsz + PAGE - 1) & ~(PAGE - 1);
        if (mprotect(at(first), end - first, PROT_READ | PROT_WRITE))
            fail("mprotect for loading");
        memcpy(at(s->vaddr), image + s->offset, s->filesz);
        int protection = (s->flags & SEGMENT_READ ? PROT_READ : 0) | (s->flags & SEGMENT_WRITTEN ? PROT_WRITE : 0) |
                         (s->flags & SEGMENT_RUNS ? PROT_EXEC : 0);
        if (mprotect(at(first), end - first, protection))
            fail("mprotect");
        if (protection & PROT_EXEC)
            sys_icache_invalidate(at(first), end - first);
    }

    section *sections = (section *)(image + h->shoff);
    for (int i = 0; i < h->shnum; ++i)
        if (sections[i].type == SECTION_SYMBOLS) {
            symbols = (symbol *)(image + sections[i].offset);
            symbol_count = sections[i].size / sizeof(symbol);
            names = (const char *)image + sections[sections[i].link].offset;
        }
    static const char slot_prefix[] = "port_mac_slot.";
    const size_t prefix_length = sizeof(slot_prefix) - 1;
    for (size_t i = 0; i < symbol_count; ++i) {
        const char *name = names + symbols[i].name;
        if (!strncmp(name, slot_prefix, prefix_length))
            for (const struct host_function *f = host_functions; f->name; ++f)
                if (!strcmp(f->name, name + prefix_length))
                    *(void **)at(symbols[i].value) = f->function;
        if (!strcmp(name, "__start_game_starts"))
            constructors = symbols[i].value;
        else if (!strcmp(name, "__stop_game_starts"))
            constructors_end = symbols[i].value;
        else if (!strcmp(name, "port_low_main"))
            start = symbols[i].value;
    }
}

/* the port's constructors, held back by host_bias.cpp until the image is in place */
typedef void (*ctor)(void);
extern ctor first_start[] __asm__("section$start$__DATA$port_first"), first_end[] __asm__("section$end$__DATA$port_first");
extern ctor port_start[] __asm__("section$start$__DATA$port_ctors"), port_end[] __asm__("section$end$__DATA$port_ctors");

/* Runs the port's constructors, the game's constructors and the game's main.
   The first_start list copies initial values into the shared variables before
   any of the ordinary constructors run. */
static void *run(void *unused)
{
    static char other[0x10000];
    stack_t alternate = {.ss_sp = other, .ss_size = sizeof other};
    sigaltstack(&alternate, NULL);
    (void)unused;

    for (ctor *c = first_start; c < first_end; ++c)
        (*c)();
    for (ctor *c = port_start; c < port_end; ++c)
        (*c)();
    const uint32_t *guest_ctors = at(constructors);
    uint32_t count = (constructors_end - constructors) / sizeof(*guest_ctors);
    printf("%u constructors\n", count);
    for (uint32_t i = 0; i < count; ++i)
        ((ctor)at(guest_ctors[i]))();
    printf("constructors done\n");
    if (!start) {
        printf("no start in the image\n");
        return NULL;
    }
    /* main(1, {NULL}) with the list in the window */
    ((int (*)(int, uint64_t))at(start))(1, STACK - PAGE);
    printf("the game's start returned\n");
    return NULL;
}

/* FUNCTION(0) with the stack pointer at TOP */
__attribute__((naked)) static void on_stack(void *top, void *(*function)(void *))
{
    __asm__("stp x29, x30, [sp, #-32]!\n"
            "str x19, [sp, #16]\n"
            "mov x29, sp\n"
            "mov x19, sp\n"
            "mov sp, x0\n"
            "mov x0, #0\n"
            "blr x1\n"
            "mov sp, x19\n"
            "ldr x19, [sp, #16]\n"
            "ldp x29, x30, [sp], #32\n"
            "ret\n");
}

int main(int argc, char **argv)
{
    setvbuf(stdout, NULL, _IOLBF, 0);
    explore = argc == 3 && !strcmp(argv[2], "--explore");
    if (explore)
        alarm(20); /* a game that waits for an answer of 0 to change would wait for ever */
    if (argc != 2 && !explore)
        return 2;
    load(argv[1]);
    if (mprotect(at(STACK - PAGE), STACK_SIZE + PAGE, PROT_READ | PROT_WRITE))
        fail("mprotect stack");

    struct sigaction action = {0};
    action.sa_sigaction = stopped;
    action.sa_flags = SA_SIGINFO | SA_ONSTACK;
    int caught[] = {SIGTRAP, SIGSEGV, SIGBUS, SIGILL, SIGFPE, SIGABRT};
    for (size_t i = 0; i < sizeof(caught) / sizeof(caught[0]); ++i)
        sigaction(caught[i], &action, NULL);

    /* the game runs on the program's first thread, where alone macOS lets a window be, on a stack in the window */
    on_stack(at(STACK + STACK_SIZE), run);
    return 0;
}
