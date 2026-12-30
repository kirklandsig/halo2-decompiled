/* The program that startup_test.py starts to test startup.c, which loads the values before main.
   Its one argument says what has to be true. The exit status is 0 if it is.
   "valid": the values are those of startup_test.py's made-up executable.
   Digits: the values are untouched, and port_startup_values_missing gives one of these numbers.
   "retail": the values are those of the player's own executable, and the game's solver accepts them. */
#include "physlib_solver_dispatch.h"

extern long g_415440;
extern char g_415444[4], g_415448[64], g_415460[120], g_4154d8[64];
extern unsigned long g_445470;
extern char *g_46fbf0;

extern "C" char *__cdecl getenv(char const *);
extern "C" void __cdecl _Exit(int);
extern "C" int __cdecl port_startup_values_missing(void);

/* Stands in for the game's report of an error: the test program fails at once and writes no message. */
void __cdecl physlib_report_error_message(char const *)
{
    _Exit(1);
}

struct region {
    unsigned long address;
    void *data;
    unsigned size;
};

#define REGION(id) { 0x##id, &g_##id, sizeof g_##id }
static const region fixed[] = {
    REGION(415440), REGION(415444), REGION(415448), REGION(415460), REGION(4154d8), REGION(445470)
};
#undef REGION

static char original_text;
/* Made-up, as in startup_test.py: the fixture copies nothing from an executable. */
static const unsigned long text_address = 0x47f101;
static const unsigned text_length = 40;
static const unsigned char sentinel = 0xa5;

/* Fills the values with a sentinel, so that the test can tell whether the loader set them.
   It does so only if PORT_SYNTHETIC_STARTUP is set, as startup_test.py sets it for its made-up executables.
   This has to run before the loader in startup.c: priority 101 comes before the loader's 200. */
static void __attribute__((constructor(101))) seed_fixture()
{
    if (getenv("PORT_SYNTHETIC_STARTUP")) {
        for (unsigned i = 0; i < sizeof fixed / sizeof fixed[0]; ++i) {
            unsigned char *p = static_cast<unsigned char *>(fixed[i].data);
            for (unsigned j = 0; j < fixed[i].size; ++j)
                p[j] = sentinel;
        }
        g_46fbf0 = &original_text;
    }
}

/* The byte that make_fixture in startup_test.py writes for an address.
   It is never zero, so the text ends only at its terminator. */
static unsigned char sample(unsigned long address)
{
    return 1 + address % 233;
}

static bool fixture_matches(bool loaded)
{
    for (unsigned i = 0; i < sizeof fixed / sizeof fixed[0]; ++i) {
        unsigned char const *p = static_cast<unsigned char const *>(fixed[i].data);
        for (unsigned j = 0; j < fixed[i].size; ++j) {
            if (p[j] != (loaded ? sample(fixed[i].address + j) : sentinel))
                return false;
        }
    }
    if (!loaded)
        return g_46fbf0 == &original_text;
    if (!g_46fbf0 || g_46fbf0 == &original_text)
        return false;
    for (unsigned i = 0; i < text_length; ++i) {
        if (static_cast<unsigned char>(g_46fbf0[i]) != sample(text_address + i))
            return false;
    }
    return g_46fbf0[text_length] == 0;
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 1;
    /* The argument's first letter tells the modes apart. v: the values are the made-up ones. r: they are the player's own.
       Digits: they are not there, for one of these reasons. */
    int why = port_startup_values_missing();
    if (argv[1][0] == 'v')
        return fixture_matches(true) && !why ? 0 : 1;
    if (argv[1][0] != 'r') {
        bool wanted = false;
        for (char const *p = argv[1]; *p; ++p)
            wanted |= why && *p == '0' + why;
        return fixture_matches(false) && wanted ? 0 : 1;
    }
    if (!g_46fbf0)
        return 1;

    /* Run the solver once with no operations and no bodies. It checks the start-up values first and returns 0 if it
       does not accept them, else 1. The zeros in end are an operation that
       ends the stream (_physlib_rows_end). */
    s_physlib_solver_step step = {};
    s_physlib_solver_velocity_accumulator last_body = {};
    s_physlib_solver_velocity_accumulator pair[2] = {};
    __m128 terms[8] = {};
    struct {
        s_physlib_constraint_operation_header header;
        unsigned char end[4];
    } batch = {};
    step.iteration_count = 1;
    last_body.kind = k_physlib_solver_body_end_kind;
    batch.header.terms = terms;
    batch.header.bodies.a = &pair[0];
    batch.header.bodies.b = &pair[1];
    float impulse = 0;
    return physlib_solver_execute_constraints(&step, reinterpret_cast<unsigned char *>(&batch), &last_body, &impulse) == 1 ? 0 : 1;
}
