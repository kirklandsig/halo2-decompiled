"""C++ samples and a simulated search for the permuter tests.

The reduced-build tests also use the marked function and call graph to
check which function bodies and source files the tools select.
"""
import random

import reduced
from matching.permute import context, search
from standins import Marked


SOURCE = '''// header { not a body
// @retail 0x1234
long f(long a, long b)
{
	long x = a + b;   // "}" in a comment
	long y = 2;
	char const *s = "}{";
	if (x == y) {
		x += 1;
	} else {
		x = x - 1;
	}
	for (y = 0; y < 4; y++) {
		x ^= y;
	}
	return (x + y) & ~3;
}

long g(void) { return 0; }
'''


def body():
    """Return the text between the outer braces of f in SOURCE."""
    start, end = reduced.find_body(SOURCE, 0x1234)
    return SOURCE[start:end]


def rng():
    return random.Random(1)


def marker(va, path, stub=False):
    return Marked(path, va, f'function_{va:x}', 'void', [], stub)


# A reduced build for 0x100 follows 0x200 through 0x400 to 0x500.
# It includes the stub at 0x300 but stops there because stubs are built
# without link-time code generation. It omits the unmarked library callee
# at 0x700 and the caller at 0x800.
CALLS = {0x100: '00000200 00000300 00000700', 0x200: '00000400', 0x300: '00000600', 0x400: '00000500',
         0x500: '', 0x600: '', 0x700: '', 0x800: '00000100'}
GRAPH_ROWS = {va: {'va': f'{va:08x}', 'calls': calls} for va, calls in CALLS.items()}
MARKERS = [marker(0x100, 'src/a.cpp'), marker(0x200, 'src/b.cpp'), marker(0x300, 'src/stubs/s.cpp', stub=True),
           marker(0x400, 'src/c.cpp'), marker(0x500, 'src/d.cpp'), marker(0x600, 'src/e.cpp'),
           marker(0x800, 'src/f.cpp')]


def make_search(full, log=None):
    """Return a FastSearch and the list of texts it submits for confirmation.

    The original body 'B' scores 4 in the full build and 5 in the reduced
    build. full maps each complete candidate text, such as '<C>', to its
    full-build score.
    """
    confirmed = []

    def confirm(text):
        confirmed.append(text)
        return full[text], f'full {text}'

    s = search.FastSearch('<', 'B', '>', confirm, 4, log or (lambda *_: None))
    s.start(5, 'fast baseline')
    return s, confirmed


HEADER = '''typedef unsigned char byte;
typedef unsigned short word;
typedef unsigned long dword;
typedef float real;
#define NONE -1
#define PRIVATE

struct s_point
{
	long x;
	short y;
};

struct s_thing
{
	s_point *point;
	long value;
	word flags;
	short count;
	bool ready;
};

extern s_thing *g_thing;
long helper(long a, short b);
void use(long a);
bool test(long a);
void store(long a, bool b);
#define TEST_FIELD_BIT(field) ((bool)(field))
static inline long doubled(long a) { return a + a; }
static inline bool has_flags(s_thing *t, word mask) { return (t->flags & mask) != 0; }
static inline long twice(short a) { return a + a; }
static inline long first(long a, long b) { return a; }
static inline bool any_flags(s_thing *t, word flags) { return (t->flags & flags) != 0; }
static inline long by_ref(long &a) { return a; }
PRIVATE __forceinline real halved(real x) { return x * 0.5f; }
static inline bool both(long a, long b) { return a && b; }
static inline bool above(long v, long limit) { return v>limit; }
extern long g_scale;
static inline long scaled(long a) { return a * g_scale; }
static inline long sq(long x) { return x * x; }
static inline real sq(real x) { return x * x; }

union vector3f
{
	real n[3];
	struct { real i, j, k; };
};

struct s_pool
{
	char *data;
};

struct s_entry
{
	long salt;
	s_thing *thing;
};

extern s_pool *g_pool;
static inline real dot3f(vector3f const *a, vector3f const *b)
{
	return a->i * b->i + a->j * b->j + a->k * b->k;
}
static __inline vector3f *vector3f_scale(vector3f const *v, real s, vector3f *result)
{
	result->i = s * v->i;
	result->j = s * v->j;
	result->k = s * v->k;
	return result;
}
#define ENTRY_GET(index) (((s_entry *)g_pool->data)[(index) & 0xffff].thing)
static inline bool is_positive(long a) { return a > 0; }
#define TWICE_OF(x) x * 2
#define NEGATED(x) -x
'''
PARAMS = 's_thing *thing, long index, short count'


def sample_context():
    """Give typed mutations the declarations in HEADER and the signature long f(PARAMS)."""
    return context.Context(PARAMS, 'long', HEADER)


def outputs(mut, body, seeds=40):
    """Return the distinct bodies produced by mut for seeds 0 through seeds - 1.
    Skip attempts that return None and check each result with parses.
    """
    found = set()
    for seed in range(seeds):
        out = mut(body, random.Random(seed), sample_context())
        if out is not None:
            assert parses(out), out
            found.add(out)
    return found


def parses(body):
    """Check that each opening delimiter occurs as often as its closing
    delimiter and that find_body recovers the entire body. The counts
    include comments and strings and do not check nesting.
    """
    if any(body.count(a) != body.count(b) for a, b in ('{}', '()', '[]')):
        return False
    text = f'// @retail 0x1234\nlong f({PARAMS})\n{{{body}}}\n'
    start, end = reduced.find_body(text, 0x1234)
    return text[start:end] == body
