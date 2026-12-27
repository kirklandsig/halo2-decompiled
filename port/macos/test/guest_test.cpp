/* Test the LLVM pass that maps the game's 32-bit addresses into a 4 GB region of the Mac process.
   port/probe.py builds this program like a game file for arm64-32. port/macos/test/loader.c runs it.
   Each set bit in the result represents one check that passed. The test needs no game data. */

struct host {
    void (*print)(const char *text);
    int (*apply)(int (*callback)(int), int value);
};

struct record {
    int words[16];
};

struct shape {
    virtual int sides() const = 0;
};
struct square : shape {
    virtual int sides() const { return 4; }
};
struct triangle : shape {
    virtual int sides() const { return 3; }
};

static square the_square;
static triangle the_triangle;
shape *volatile shapes[2] = {&the_square, &the_triangle};

int numbers[4] = {10, 20, 30, 40};
int *volatile third = &numbers[2];

static int twice(int n) { return n * 2; }
static int thrice(int n) { return n * 3; }
int (*volatile operations[2])(int) = {twice, thrice};

unsigned char bytes[16] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16};
extern "C" int __cdecl memcmp(const void *, const void *, unsigned int);
char first_name[8] = "window!", second_name[8] = "window!";
char *volatile names[2] = {first_name, second_name};

volatile float scale = 1.5f;
volatile int selector = 3;

__declspec(noinline) void add_one(int *n) { ++*n; }

__declspec(noinline) record make_record(int seed)
{
    record r;
    for (int i = 0; i < 16; ++i)
        r.words[i] = seed + i;
    return r;
}

record kept, copied;

__declspec(noinline) int sum(int count, ...)
{
    __builtin_va_list list;
    __builtin_va_start(list, count);
    int total = 0;
    for (int i = 0; i < count; ++i)
        total += __builtin_va_arg(list, int);
    __builtin_va_end(list);
    return total;
}

__declspec(noinline) int choose(int n)
{
    switch (n) {
    case 0: return 7;
    case 1: return 11;
    case 2: return 13;
    case 3: return 17;
    case 4: return 19;
    case 5: return 23;
    default: return 0;
    }
}

extern "C" int __cdecl guest_main(const host *h)
{
    int passed = 0;

    if (numbers[1] == 20 && *third == 30)
        passed |= 1 << 0;
    int local = 41;
    add_one(&local);
    if (local == 42)
        passed |= 1 << 1;
    if (shapes[0]->sides() == 4 && shapes[1]->sides() == 3)
        passed |= 1 << 2;
    if (operations[0](21) == 42 && operations[1](14) == 42)
        passed |= 1 << 3;
    kept = make_record(100);
    copied = kept;
    if (copied.words[0] == 100 && copied.words[15] == 115)
        passed |= 1 << 4;
    if (sum(3, 5, 6, 7) == 18)
        passed |= 1 << 5;
    if (*(volatile int *)(bytes + 1) == 0x05040302)
        passed |= 1 << 6;
    if ((int)(scale * 2.0f) == 3 && choose(selector) == 17)
        passed |= 1 << 7;
    if (h->apply(thrice, 5) == 16)
        passed |= 1 << 8;
    if (memcmp(names[0], names[1], 8) == 0)
        passed |= 1 << 9;
    h->print("hello from the game's side");
    return passed;
}
