/* These small functions, the patterns, test where the console rounds floats and in what order it adds products.
   Start with root_times for rounding and products_of_two_vectors for the order of addition.
   Each pattern uses the fewest steps that ask its question.

   The float unit (x87) keeps a result at a double's precision. A float store rounds the copy in memory.
   The next operation can still use the unrounded result. SSE rounds each step to a float.
   A basic block is a run of instructions without a branch. port/compat/docs/float_rounding.md has the rules that the
   patterns test.

   float_unit_test.py compiles this file as one that the console's compiler built with SSE, and as one that it built without.
   It runs each pattern 20,000 times. Each pattern starts with the same seed and gets the same inputs across builds.
   Calls to fill draw extra numbers, so different patterns can get different inputs after the first run.
   The driver compares each checksum with one from the console compiler's code or one worked out by hand.
   It skips the comparison where the game has no matching function.

   The driver finds a pattern by its first line, so keep that in one piece, and picks the arguments by their types.
   Numbers get one of the inputs each. For a double, the driver multiplies that input by 1.000000123.
   A float const * points to 16 more inputs followed by 8 zeros so a loop can read ahead to the next
   iteration. A float * or v3 * is the buffer o of 24 floats, of which the first 8 start at zero and the rest
   are copies of those 16. An s_fields * points to these copies. */

#include <math.h>
#include <xmmintrin.h>

/* The start of a pattern: T for one that writes its results to o or a record, R for one that returns a float */
#define T extern "C" void __cdecl
#define R extern "C" float __cdecl
/* clang has PORT_ROUNDED from msvc.h, where it rounds x by a store. This one is for the console's compiler, whose code
   gave most of the checksums. It leaves x as it is. */
#ifndef PORT_ROUNDED
#define PORT_ROUNDED(x) (x)
#endif

/* These stand in the driver's program, so that the compiler does not know what they do. fill gives a vector three input
   values, and keep copies one to o. */
float callee(float x);
void other_call(void);
struct v3 { float i, j, k; };
void fill(v3 *p);
void keep(v3 const *p, float *o);
inline void scale(v3 const *a, float s, v3 *r) { r->i = a->i * s; r->j = a->j * s; r->k = a->k * s; }

/* a result of the float unit in an expression: neither the cast nor the name rounds it */
R root_times(float a, float b) { return (float)sqrt(a) * b; }
T root_and_root(float *o, float a, float b) { *o = (float)sqrt(a) + (float)sqrt(b); }
T root_in_quotient(float *o, float a, float b) { *o = 1.0f - ((float)sqrt(a) + b) / a; }
T root_named(float *o, float a, float b, float c) { float t = (float)sqrt(a) - b; o[0] = t * c + a; }
T root_stored_too(float *o, float a, float b) { float t = (float)sqrt(a); o[0] = t; o[1] = t * b; }

T directions(float *o, float a, float b) {
	float c = (float)cos(b);
	o[0] = (float)cos(a) * c;
	o[1] = (float)sin(a) * c;
	o[2] = (float)sin(b);
}

T double_narrowed(float *o, double d, float b) { float t = (float)d; *o = t * b + b; }
R absolute(float a, float b, float c) { return (float)fabs(a - b) < c * 0.1f ? 1.0f : 0.0f; }

/* what serves only the float unit is worked out there too */
T sum_times_root(float *o, float a, float b, float c) { *o = (a * b + c) * (float)sqrt(a); }
T sine_of_sum(float *o, float a, float b, float c) { *o = (float)sin(a * b + c) * b; }
T root_of_variable(float *o, float a, float b, float c) { float s = a * b + c; o[0] = (float)sqrt(s); o[1] = s; }
R returned_sum(float a, float b, float c) { return a * b + c; }
R returned_twice_used(float a, float b, float c) { float m = a * b; float n = m + c; return n * m - c; }

T long_sum(float *o, float const *b, float a) {
	float s = (float)sin(a);
	o[0] = s * b[0] + b[1] * b[2] + b[3] * b[4] + b[5] * b[6] + b[7] * b[8];
}

/* a result that is used several times */
T sine_three_times(float *o, float a, float b, float c, float d) {
	float s = (float)sin(a);
	o[0] = s * b;
	o[1] = s * c;
	o[2] = s * d;
}

T two_in_two_sums(float *o, float a, float b, float c) {
	float s = (float)sin(a), e = (float)cos(a);
	o[0] = s * b + e * c;
	o[1] = e * b - s * c;
}

T inverse_root(float *o, float a) { float s = 1.0f / (float)sqrt(a); o[8] *= s; o[9] *= s; o[10] *= s; }

T derived_variable(float *o, float a, float b, float c) {
	float s = (float)sqrt(a);
	float t = s * b;
	o[0] = t + c;
	o[1] = t * c;
	o[2] = t;
}

T rotation_row(float *o, float const *b, float a, float e) {
	float s = (float)sin(a), c = (float)cos(a);
	o[8] = o[8] * c + b[0] * e - b[3] * s;
	o[9] = o[9] * c + b[1] * e - b[4] * s;
	o[10] = o[10] * c + b[2] * e - b[5] * s;
}

/* These patterns combine an x87 result with a value that SSE can calculate.
   They vary how often the expression uses that value. */
T times_sse(float *o, float a, float b, float c) { float s = (float)sin(a); float m = b * c; o[0] = s * m; o[1] = m; }

T sum_with_sse(float *o, float const *b, float a) {
	float s = (float)sin(a);
	float m = b[0] * b[1] + b[2];
	o[0] = s * b[3] + m * b[7];
	o[1] = s * b[4] + m * b[8];
}

T sum_with_sse_once(float *o, float const *b, float a) {
	float s = (float)sin(a);
	float m = b[0] * b[1] + b[2];
	o[0] = s * b[3] + m * b[7];
}

T one_less_cosine(float *o, float const *b, float a) {
	float c = (float)cos(a);
	float d = 1.0f - c;
	o[0] = d * b[0] + c * b[1];
	o[1] = d * b[2] + c * b[3];
	o[2] = d * b[4] + c * b[5];
}

T one_less_cosine_once(float *o, float const *b, float a) {
	float c = (float)cos(a);
	float d = 1.0f - c;
	o[0] = d * b[0];
	o[1] = c * b[1];
}

T dot_times_cosine(float *o, float const *b, float a) {
	float c = (float)cos(a);
	float d = (b[0] * b[1] + b[2] * b[3]) * (1.0f - c);
	o[0] = c * b[3] + d * b[7];
	o[1] = c * b[4] + d * b[8];
}

/* a value that is used after a branch, or that a branch or a loop changes */
T unit_vector(float *o) {
	float l = (float)sqrt(o[8] * o[8] + o[9] * o[9] + o[10] * o[10]);
	if (l > 0.0001f) {
		float s = 1.0f / l;
		o[8] *= s;
		o[9] *= s;
		o[10] *= s;
	}
}

T kept_behind_branch(float *o, float a, float b, float c, float d) {
	float s = (float)sqrt(a) - b;
	o[0] = s * c;
	if (o[0] > d)
		o[1] = s;
}

T one_of_two(float *o, float a, float b, float c) { float t = (float)sqrt(a); if (c > 1.5f) t = b; *o = t * a + b; }
T limited(float *o, float a, float b, float c) { float m = (float)fabs(a); if (m > b) m = b; *o = m * c + a; }

T sum_in_loop(float *o, float const *v, float a) {
	float t = 0.0f;
	int n = 1 + (int)(a * 3.0f);
	for (int i = 0; i < n; i++)
		t += v[i] * v[i];
	*o = t;
}

/* a value that a function returns, and one that waits through a call */
T result_used(float *o, float a, float b, float c) { *o = callee(a) * b + c; }
R result_returned(float a, float b) { return callee(a) + b * 3.0f; }
T two_results(float *o, float a, float b) { float t = callee(a); float u = callee(b); *o = t * u; }
T root_across_call(float *o, float a, float b) { float t = (float)sqrt(a); other_call(); *o = t * b + a; }

/* a variable of plain arithmetic, and conversions from and to integers */
T plain_variable(float *o, float a, float b, float c, float d) {
	float t = a * b + c * d;
	o[0] = t * a;
	o[1] = t * b;
	o[2] = (float)(t * c) * d;
}

T from_integers(float *o, float a, float b) {
	int i = (int)(a * 1e8f);
	o[0] = (float)i * a + 1.5f;
	o[1] = (float)((unsigned)i * 5u) * b + 1.5f;
	o[2] = (float)(short)i * a + 1.5f;
}

R to_integer(float a, float b) { return (float)(int)((float)sqrt(a) * b * 1000.0f); }

/* Division by constants, repeated division by one number or sum, and division after a branch, in a formula or in a loop */
T by_constants(float *o, float a, float b, float c, float d) {
	o[0] = a / 3.0f;
	o[1] = b / 2.0f;
	o[2] = c / 0.1f;
	o[3] = d / 255.0f;
}

T by_one_number(float *o, float a, float b, float c, float d) { o[0] = a / c; o[1] = b / c; o[2] = d / c; }
T one_and_another(float *o, float unused_a, float b, float c) { o[0] = 1.0f / c; o[1] = b / c; }
T by_one_sum(float *o, float a, float b, float c) { o[0] = a / (b + c); o[1] = b / (b + c); }
T behind_branch(float *o, float a, float b, float c) { o[0] = a / c; if (o[0] > b) o[1] = b / c; }

T in_a_formula(float *o, float a, float b, float c, float d) {
	o[0] = (a * d - b) / c * d + a;
	o[1] = (b * d - a) / c * d + b;
	o[2] = (d * d - a) / c * d + c;
}

T in_a_loop(float *o, float const *b, float a) {
	for (int i = 0; i < 3; i++) {
		float x = b[i] - b[i + 1];
		o[i] = (x * (a - 1.0f) / (a * 3.0f) + b[i + 1]) * a / (a * 2.0f) + b[i + 2];
	}
}

T whole_by_whole(float *o, float a, float b) {
	int n = (int)(a * 90.0f) + 1, m = (int)(b * 70.0f);
	o[0] = 1.0f / (float)n;
	o[1] = (float)m / (float)n;
}

/* a value beside one that PORT_ROUNDED stores (the console's compiler stores the third of the three by itself) */
T beside_a_stored(float *o, float const *b, float a, float c) {
	float x = 1.0f / b[0], y = 1.0f / b[1], z = PORT_ROUNDED(1.0f / b[2]);
	o[0] = a * x;
	o[1] = a * y;
	o[2] = a * z;
	o[3] = c * x;
	o[4] = c * y;
	o[5] = c * z;
}

/* a minus sign, and a field that is read again */
T minus_sum(float *o, float a, float b, float c, float d) { o[0] = -(a * b + c * d) * a; o[1] = 1.0f - -(a * d + b) * c; }
T minus_root(float *o, float a, float b, float c) { float s = -(float)sqrt(a * b); o[0] = s * c; o[1] = -(s + c) * b; }
T minus_variable(float *o, float a, float b, float c) { float t = -(a * b + c); o[0] = t * a; o[1] = t * b - c; }
struct s_fields { float x, y, limit, out; };
T field_and_limit(s_fields *p, float a) { p->x += a * 0.1f; if (p->x > p->limit) p->out = p->x * a; }
T field_twice(s_fields *p, float a, float b) { p->x += a * b; p->y = p->x * p->limit; p->out = p->x * a; }

T field_and_pointer(s_fields *p, float const *step) {
	p->x += *step;
	p->y += *step;
	p->out = p->x > p->limit ? p->x - p->limit : p->y;
}

T field_next(s_fields *p, float const *step, float a) { p->x += *step; p->y = p->x * a; p->out = p->x * a; }

T across_a_call(float *o, float a, float b, float c) {
	float t = a * b + c;
	o[0] = t * c;
	if (t > a)
		o[1] = t * b;
	other_call();
	o[2] = t * a;
}

/* what clang's optimizer hides: a store at the end of both arms, a sign cleared in memory, a function written in place */
T both_arms(float *o, float a, float b) {
	if (a > 1.0f) {
		float s = 1.0f / (float)sqrt(a);
		o[0] = s * b;
		o[1] = s * a;
	} else {
		o[0] = 0.0f;
		o[1] = 1.0f;
	}
}

T sign_cleared(float *o, float a, float b, float c) {
	float v = (a * b - c) * 8.1f;
	*(unsigned long *)&v &= 0x7fffffff;
	v += 4096.0f;
	o[0] = v;
}

struct s_six
{
	float v[6];
	float total(void) const
	{
		return (((((v[0] * v[1] + v[2]) * v[3] + v[4]) * v[5] - v[0]) * v[2] + v[3]) * v[1] - v[5]) * v[4];
	}
};
T method_between(float *o, float const *b, float a) {
	float s = (float)sqrt(a);
	o[0] = ((s_six const *)b)->total();
	o[1] = s * b[0];
	o[2] = s * b[1];
}

/* one root for two, and one inverse for all quotients, those under a root too */
T two_roots_by_one_number(float *o, float a, float b, float c) {
	float x = (0.0f - b - (float)sqrt(a)) / c;
	float y = ((float)sqrt(a) - b) / c;
	o[0] = x;
	o[1] = y;
}

T root_again_behind_branch(float *o, float a, float b, float c) {
	o[0] = (float)sqrt(a) * b;
	if (o[0] > c)
		o[1] = (float)sqrt(a) + c;
}

T angles_as_direction(float *o, float a, float b, float c, float e) {
	o[0] = (float)cos(a) * (float)cos(b) * c;
	o[1] = (float)sin(a) * (float)cos(b) * c;
	o[2] = (float)sin(b) * c;
	o[3] = (float)sin(a) * e;
}

T quotient_and_root(float *o, float a, float b, float c) { o[0] = a / c; o[1] = (float)sqrt(b / c); }
T two_quotients_under_roots(float *o, float a, float b, float c) { o[0] = (float)sqrt(a / c); o[1] = (float)sqrt(b / c); }
T sum_by_number_under_root(float *o, float a, float b, float c, float e) { o[0] = a / c; o[1] = (float)sqrt((b * e + a) / c); }

T sum_under_root_and_beside(float *o, float a, float b, float c, float e) {
	o[0] = (float)sqrt(b * c + e);
	o[1] = (b * c + e) * a;
}

T quotients_by_equal_roots(float *o, float a, float b, float c, float e) {
	o[0] = b / (float)sqrt(a);
	o[1] = c / (float)sqrt(a);
	o[2] = e / (float)sqrt(a);
}

T quotients_by_a_named_root(float *o, float a, float b, float c, float e) {
	float l = (float)sqrt(a);
	o[0] = b / l;
	o[1] = c / l;
	o[2] = e / l;
}

T product_by_shared_number(float *o, float a, float b, float c, float e) { o[0] = a / e; o[1] = a * b * c / e; }
T sum_in_product_by_number(float *o, float a, float b, float c, float e) { o[0] = a / e; o[1] = a * (b + c) / e; }
T two_factors_by_number(float *o, float a, float b, float c) { o[0] = a / b; o[1] = a * c / b; }

/* a result of plain arithmetic, or a number from memory, that the float unit reads. In most of these patterns nothing else
   reads it in the same basic block. The last two use a result of the float unit more than once instead, the second of
   them in a loop. */
T product_for_sine_and_cosine(float *o, float a, float b, float c) {
	float m = b * c;
	o[0] = (float)sin(a) * m;
	o[1] = (float)cos(a) * m;
}

T inverse_for_sine_and_cosine(float *o, float a, float b, float c) {
	float m = 1.0f / c;
	o[0] = (float)sin(a) * m;
	o[1] = (float)cos(b) * m;
}

T sum_for_sine_cosine_and_branch(float *o, float a, float b, float c, float e) {
	float m = b * c + e;
	o[0] = (float)sin(a) * m;
	if (o[0] > a)
		o[1] = (float)cos(a) * m;
}

T squares_under_two_roots(float *o, float a, float b, float c, float e) {
	o[0] = (float)sqrt(a * a + b * b + c * c);
	o[1] = (float)sqrt(a * a + b * b);
	o[2] = a * a;
	o[3] = e;
}

T sum_for_a_sine_and_sse(float *o, float a, float b, float c, float e) {
	float m = b * c + e;
	o[0] = (float)sin(a) * m;
	if (o[0] > a)
		o[1] = m * b + c;
}

T two_products_for_sine_and_cosine(float *o, float a, float b, float c, float e) {
	float n = b * c, m = n * a;
	o[0] = (float)sin(e) * m;
	o[1] = (float)cos(e) * n;
	if (a > c)
		o[2] = m + n;
}

T field_for_sine_and_cosine(float *o, float const *v, float a, float b) {
	float x = v[0];
	o[0] = (float)sin(a) * x + b;
	o[1] = (float)cos(a) * x - b;
}

T two_fields_turned(float *o, float const *v, float a) {
	float t = (float)sin(a), u = (float)cos(a), x = v[0], y = v[1];
	o[0] = x * t + y * u;
	o[1] = y * t - x * u;
}

T field_beside_sine(float *o, float const *v, float a, float b) {
	float t = (float)sin(a), x = v[0];
	o[0] = x * t;
	o[1] = x * (float)cos(a);
	o[2] = t * b;
}

T difference_of_root_in_sse(float *o, float const *v, float a, float b) {
	float x = v[0], s = (float)sqrt(a) - b;
	o[0] = x * s;
	o[1] = x * b;
	o[2] = b * s;
}

T sine_in_long_loop(float *o, float const *v, float a, float n) {
	float t = (float)sin(a);
	for (int i = 0; i < (int)(n * 5.0f); i++)
		o[i & 7] = t * v[i & 15] + a;
}

/* what the float unit keeps, and what it stores: a call, a branch, a third value */
T root_before_and_behind_call(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	o[0] = t * b;
	other_call();
	o[1] = t * c + b;
}

T two_results_and_one_again(float *o, float a, float b, float c) {
	float t = callee(a);
	float u = callee(b);
	o[0] = t * u + c;
	o[1] = t * c + b;
}

T sine_and_cosine_around_call(float *o, float a, float b, float c) {
	float t = (float)sin(a), u = (float)cos(a);
	o[0] = t * b + u * c;
	other_call();
	o[1] = t * c - u * b;
}

T root_used_in_arm_too(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	o[0] = t * b + c;
	if (b > c)
		o[1] = t * c + b;
}

T root_for_sine_and_cosine_behind_branch(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	if (b > c)
		o[1] = (float)sin(b) * t;
	o[2] = (float)cos(b) * t + c;
}

T root_against_limit_and_arms(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	if (t > c)
		o[1] = t * c + b;
	else
		o[2] = t * b + c;
}

T limit_against_root(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	if (t < c)
		o[1] = t * c + b;
	else
		o[2] = t * b + c;
}

T sine_and_cosine_in_two_arms(float *o, float a, float b, float c) {
	float t = (float)sin(a), u = (float)cos(a);
	if (b > c) {
		o[0] = (float)sin(b) * t;
		o[1] = (float)cos(b) * u;
	} else
		o[2] = (float)sin(c) * t + u;
}

T three_values_in_turn(float *o, float a, float b, float c) {
	float t = (float)sin(a), u = (float)cos(a), w = (float)sqrt(a);
	o[0] = t * b;
	o[1] = u * b;
	o[2] = w * b;
	o[3] = t * c;
	o[4] = u * c;
	o[5] = w * c;
}

T three_values_last_first(float *o, float a, float b, float c) {
	float t = (float)sin(a), u = (float)cos(a), w = (float)sqrt(a);
	o[2] = w * b;
	o[5] = w * c;
	o[0] = t * b;
	o[1] = u * b;
	o[3] = t * c;
	o[4] = u * c;
}

T three_sums_of_three(float *o, float a, float b, float c) {
	float t = a * a, u = b * b, w = c * c;
	o[0] = t + u;
	o[1] = u + w;
	o[2] = w + t;
}

T sine_and_cosine_in_arms_again(float *o, float a, float b, float c) {
	float t = (float)sin(a), u = (float)cos(a);
	if (b > c) {
		o[0] = (float)sin(b) * t;
		o[1] = (float)cos(b) * u;
		o[3] = (float)sqrt(b) * u;
	} else
		o[2] = (float)sin(c) * t + u;
}

T root_stored_behind_sum(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	o[0] = b * c + t;
	o[1] = t;
	if (b > c)
		o[2] = t * c + b;
}

T root_behind_products(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	o[0] = b * c + t;
	o[1] = b - t;
	if (b > c)
		o[2] = t * c + b;
}

/* a value that is wanted two branches on, and a sum worked out in both basic blocks */
T two_values_for_one_arm(float *o, float a, float b, float c, float e) {
	float m = a * b, n = c * c;
	float d = m - n;
	o[0] = d;
	if (d > e)
		o[1] = (m + n) * 0.3f;
}

T value_two_branches_on(float *o, float a, float b, float c, float e) {
	float m = a * b;
	o[0] = m - c;
	if (a > c) {
		o[1] = e;
		if (b > c)
			o[2] = m * b + e;
	}
}

T two_values_two_branches_on(float *o, float a, float b, float c, float e) {
	float m = a * b, n = c * c;
	o[0] = m - n;
	if (a > c) {
		o[1] = e;
		if (b > c)
			o[2] = (m + n) * b + e;
	}
}

T value_behind_two_ifs(float *o, float a, float b, float c, float e) {
	float m = a * b;
	o[0] = m - c;
	if (a > c)
		o[1] = e;
	if (b > c)
		o[2] = m * b + e;
}

T value_down_a_ladder(float *o, float a, float b, float c, float e) {
	float d = a * b - c;
	if (d >= a)
		o[0] = 1.0f;
	else if (d < 0.5f)
		o[1] = 0.0f;
	else
		o[2] = d * e;
}

T limit_down_a_ladder(float *o, float a, float b, float c, float e) {
	float d = a * b - c;
	if (a > d)
		o[0] = 1.0f;
	else if (d < 0.5f)
		o[1] = 0.0f;
	else
		o[2] = d * e;
}

T value_and_its_difference(float *o, float a, float b, float c, float e) {
	float m = a * b, n = m - c;
	if (n > e) {
		o[1] = n * a;
		if (a > b)
			o[2] = m * c;
	}
}

T sum_under_root_and_in_arm(float *o, float a, float b, float c) {
	o[0] = (float)sqrt(a * b + c);
	if (o[0] > b)
		o[1] = (a * b + c) * a;
}

T sum_and_its_root_in_arm(float *o, float a, float b, float c) {
	o[0] = (a * b + c) * a;
	if (a > b)
		o[1] = (float)sqrt(a * b + c);
}

T distance_used_four_times(float *o, float a, float b, float c) {
	float t = (float)fabs(a - b);
	o[0] = t * b + c;
	o[1] = t * c;
	if (t > c)
		o[2] = t;
}

T larger_of_two_distances(float *o, float a, float b, float c) {
	float t = (float)fabs(a), u = (float)fabs(b);
	o[0] = t > u ? t * c : u * c;
}

/* These patterns test when the float unit stores a value that one arm of a branch uses again.
   When the comparison also uses the value, the float unit stores it before the branch in a file with SSE.
   Without SSE, it keeps the value unrounded through the branch. */
T root_in_limit_and_arm(float *o, float a, float b, float c, float e) {
	float t = (float)sqrt(a) * b;
	if (t * c > e)
		o[1] = t * b + c;
}

T distance_in_limit_and_arm(float *o, float a, float b, float c, float e) {
	float t = (float)fabs(a) * b;
	if (1.0f > (t * 0.5f) * c + e)
		o[0] = c;
	else
		o[1] = t * c + b;
}

T root_in_sum_and_arm(float *o, float a, float b, float c, float e) {
	float t = (float)sqrt(a) * b;
	o[2] = (t * 0.5f) * c + e;
	if (a > c)
		o[0] = c * t + b;
}

/* a sine or a cosine that waits through a call, or that multiplies the fields of a vector of the function's own */
T sine_behind_call(float *o, float const *v, float a) {
	float t = (float)sin(a);
	other_call();
	o[0] = v[0] * t + v[1];
	o[1] = v[2] * t + v[3];
	o[2] = v[4] * t + v[5];
}

T cosine_and_sine_behind_call(float *o, float const *v, float a) {
	float u = (float)cos(a), t = (float)sin(a);
	o[8] *= u;
	o[9] *= u;
	o[10] *= u;
	other_call();
	o[0] = v[0] * t + v[1];
	o[1] = v[2] * t + v[3];
	o[2] = v[4] * t + v[5];
}

T own_vector_by_sine(float *o, float const *v, float a) {
	v3 x;
	fill(&x);
	float t = (float)sin(a);
	o[0] = x.i * t + v[1];
	o[1] = x.j * t + v[3];
}

T own_vector_by_stored_sine(float *o, float const *v, float a) {
	v3 x;
	fill(&x);
	float t = (float)sin(a);
	other_call();
	o[0] = x.i * t + v[1];
	o[1] = x.j * t + v[3];
}

T own_vector_scaled(float *o, float const *v, float a) {
	v3 y;
	fill(&y);
	float u = (float)cos(a);
	scale(&y, u, &y);
	fill(&y);
	o[0] = y.i * u + v[0];
}

T two_own_vectors_turned(float *o, float const *unused_v, float a) {
	v3 x, y;
	fill(&x);
	fill(&y);
	float u = (float)cos(a), t = (float)sin(a);
	scale(&y, u, &y);
	fill(&x);
	o[0] = x.i * t + y.i;
	o[1] = x.j * t + y.j;
	o[2] = x.k * t + y.k;
}

/* a variable that the arms of a branch set */
T sine_by_number_of_arms(float *o, float a, float b, float c) {
	float s = (float)sin(a), t = b;
	if (c > 1.0f)
		t = c * 2.0f;
	o[0] = s * t + a;
	o[1] = s * b;
}

T tangent_added_in_arm(float *o, float a, float b, float c) {
	float t = b;
	if (c > 1.0f)
		t += (float)tan(a) * c * 2.0f;
	o[0] = (float)sqrt(t * t * a);
}

T root_and_sine_of_arms(float *o, float a, float b, float c) {
	float t = b;
	if (c > 1.0f)
		t += (float)tan(a) * c * 2.0f;
	o[0] = (float)sqrt(t) * b;
	o[1] = (float)sin(t) + c;
}

T root_set_in_arm(float *o, float a, float b, float c) {
	float t = b;
	if (c > 1.0f)
		t = (float)sqrt(a);
	o[0] = (float)sin(c) * t;
	o[1] = t * b;
}

T step_in_one_arm(float *o, float a, float b, float c, float e) {
	float t = b - a;
	if (c > 1.0f)
		t = t * e;
	o[0] = t * ((float)sin(c) * a) + b;
}

T root_from_shared_numbers(float *o, float const *v) {
	float t = v[0] * v[1] - v[2] * v[3];
	float m = (float)sqrt(t * t + v[4] * v[4]);
	o[1] = m;
	if (m > 1.0f)
		o[0] = t * v[0] + v[2];
}

T length_of_two_differences(float *o, float const *v) {
	float x = v[0] - v[1], y = v[2] - v[3];
	float m = (float)sqrt(x * x + y * y);
	o[2] = m;
	if (m > 1.0f) {
		o[0] = x * v[4];
		o[1] = y * v[4];
	}
}

T root_with_a_limit(float *o, float a, float b, float c) {
	float t = (float)sqrt(a);
	if (t > c)
		t = c;
	o[0] = (float)sin(t) * b;
}

/* returns of their own, and a variable that is returned */
R two_returns(float a, float b, float c) { if (a > b) return (float)sqrt(a) * b; return a * c; }
R sums_in_two_returns(float a, float b, float c) { if (a > b) return a * b + c; return a * c - b; }
R variable_of_arms_returned(float a, float b, float c) { float t; if (a > b) t = a * b + c; else t = a * c - b; return t; }

/* These patterns test how the x87 register stack handles a variable that a branch changes in place.
   The variable sits at the bottom of the stack. The compiler must use up a value above it
   first or store that value in memory. */
T two_shrunk_to_a_limit(float *o, float const *v, float a, float b) {
	float t = v[0] * a + b, u = v[1] * a - b;
	if (t * t + u * u > v[2]) {
		float f = v[3] / (t * t + u * u);
		t *= f;
		u *= f;
	}
	o[0] += t;
	o[1] += u;
}

T shrunk_by_its_size(float *o, float const *v, float a, float b) {
	float t = (v[0] * a - v[1] * b) * v[2];
	float m = (float)fabs(t);
	if (m > v[3]) {
		float f = v[3] / m;
		t *= f;
		o[5] *= f;
	}
	o[0] += t;
}

T two_shrunk_in_a_loop(float *o, float const *v, float a, float b) {
	do {
		float t = v[0] * a + b, u = v[1] * a - b;
		if (t * t + u * u > v[2]) {
			float f = v[3] / (t * t + u * u);
			t *= f;
			u *= f;
		}
		o[0] += t;
		o[1] += u;
		o += 2;
		v += 4;
	} while (v[1] > 1.0f && o[8] > 0.5f);
}

T error_below_or_above(float *o, float const *v, float a, float b) {
	float m = v[0] * a;
	float e = (v[1] - b) * v[2] - m;
	if (e > 0.0f) {
		o[0] += e * v[3];
	} else {
		e = (v[1] - v[4]) * v[2] - m;
		if (e < 0.0f)
			o[0] += e * v[5];
	}
}

T error_below_and_above(float *o, float const *v, float a, float b) {
	float m = v[0] * a;
	float e = (v[1] - b) * v[2] - m;
	if (e > 0.0f)
		o[0] += e * v[3];
	float h = (v[1] - v[4]) * v[2] - m;
	if (h < 0.0f)
		o[0] += h * v[5];
}

T one_for_each_arm(float *o, float const *v, float a, float b) {
	float m = v[0] * a;
	float e = (v[1] - b) * v[2] - m;
	if (e > 0.0f)
		o[0] = e * v[3];
	else
		o[1] = m * v[4];
}

T one_for_both_arms_above(float *o, float const *v, float a, float b) {
	float m = v[0] * a, e = (v[1] - b) * v[2];
	o[3] = m + e;
	if (v[6] > 0.5f)
		o[0] = e * v[3];
	else
		o[1] = e * v[4];
	o[2] = m * b;
}

T worked_on_with_another(float *o, float const *v, float a, float b) {
	float t = v[0] * a, u = v[1] * b;
	if (v[1] > b)
		t = t * v[2] + u;
	o[0] = t * v[3];
	o[1] = u + b;
}

T set_to_zero_in_an_arm(float *o, float a, float b, float c, float e) {
	float t = a * b;
	if (t > 0.5f) {
		o[1] = e;
		if (c > e) {
			t = 0.0f;
			o[2] = a;
		}
		o[0] = t * c + b;
	}
}

T set_anew_in_two_arms(float *o, float a, float b, float c, float e) {
	float t = a * b;
	if (t > 0.5f) {
		o[1] = e;
		if (c > e) {
			t = 0.0f;
			o[2] = a;
		} else if (b > c) {
			t = a;
			o[3] = b;
		}
		o[0] = t * c + b;
	}
}

/* a field that a loop adds up is read from memory in each turn, a variable that it stores in each turn is not */
T field_summed_in_a_loop(v3 *o, float const *v, float a, float b) {
	o->i = 0.0f;
	for (int i = 0; i < 12; i += 2) {
		float x = v[i] * a;
		o->i += x + v[i + 1];
	}
	o->i = b * o->i;
}

T two_fields_summed_in_a_loop(v3 *o, float const *v, float a, float b) {
	for (int i = 0; i < 12; i += 2) {
		o->i += v[i] * a;
		o->j += v[i + 1] * b;
	}
}

T variable_stored_in_a_loop(v3 *o, float const *v, float a, float b) {
	float t = b;
	for (int i = 0; i < 12; i += 2) {
		t = t * a + v[i];
		o->i = t;
	}
	o->j = t * b;
}

/* These patterns test which calculations the two roots share and when division repeats.
   A value shared by the roots stays in SSE if it comes from SSE arithmetic.
   When the source repeats the divisor expression and each numerator also needs arithmetic,
   the compiler divides each time. */
T variable_for_two_roots(float *o, float a, float b, float c, float e) {
	float v = b - 3.5f;
	float x = 0.0f - e, y = v * 2.0f;
	float q = y * y - x * a * 4.0f;
	o[0] = (0.0f - y - (float)sqrt(q)) / c;
	o[1] = ((float)sqrt(q) - y) / c;
	o[2] = x;
}

T roots_of_an_equation(float *o, float a, float b, float unused_c, float e) {
	float v = b - 3.5f;
	float x = 0.0f - e, y = v * 2.0f;
	float q = y * y - x * a * 4.0f;
	float f = (0.0f - y - (float)sqrt(q)) / (x * 2.0f);
	float h = ((float)sqrt(q) - y) / (x * 2.0f);
	float t;
	if (f >= 0.0f && (0.0f > h || h > f))
		t = f;
	else
		t = 0.0f > h ? 0.0f : h;
	o[0] = t;
}

T by_a_divisor_written_out(float *o, float a, float b, float c) { o[0] = (b - c) / (a * 2.0f); o[1] = (c - a) / (a * 2.0f); }
T by_a_divisor_with_a_name(float *o, float a, float b, float c) { float d = a * 2.0f; o[0] = (b - c) / d; o[1] = (c - a) / d; }
T parameters_by_a_sum(float *o, float a, float b, float c) { o[0] = b / (a + c); o[1] = c / (a + c); o[2] = a / (a + c); }

T product_with_its_sign_turned(float *o, float a, float b, float c, float e) {
	float k = a * b + c;
	o[0] = -(k * e);
	o[1] = k * a;
}

/* These patterns test the order in which the console adds three products in one expression.
   float_order.py ranks factors by their byte offsets in an array or structure, or by the order
   of the first stores to separate variables. A larger offset or a later store ranks higher.
   If the third product ranks above the first, the console often adds the last two products first.
   Three squares of values read from memory keep their order. So does a sum written over several
   statements, or one that has a term that is not a product among its first three.
   float_order.py still reorders three products if such a term follows them, as in
   products_and_a_distance. */
struct rows { v3 i, j, k; float scale; };
inline float dot(v3 const *a, v3 const *b) { return a->i * b->i + a->j * b->j + a->k * b->k; }
inline float squared_length(v3 const *a) { return a->i * a->i + a->j * a->j + a->k * a->k; }
inline void away(v3 const *a, v3 const *b, v3 *r) { r->i = b->i - a->i; r->j = b->j - a->j; r->k = b->k - a->k; }
T products_of_two_vectors(float *o, float const *v) { o[0] = dot((v3 const *)v, (v3 const *)(v + 3)); }
T squares_in_memory(float *o, float const *v) { o[0] = squared_length((v3 const *)(v + 3)); }

T squares_of_two_differences(float *o, float const *v) {
	v3 d;
	away((v3 const *)v, (v3 const *)(v + 6), &d);
	o[0] = squared_length(&d);
	away((v3 const *)(v + 3), (v3 const *)(v + 9), &d);
	o[1] = squared_length(&d);
}

T squares_of_three_variables(float *o, float const *v) {
	float x = v[0] - v[3], y = v[1] - v[4], z = v[2] - v[5];
	o[0] = x * x + y * y + z * z;
}

T squares_with_the_middle_first(float *o, float const *v) {
	v3 d;
	away((v3 const *)v, (v3 const *)(v + 3), &d);
	o[0] = d.j * d.j + d.i * d.i + d.k * d.k;
}

T squares_over_statements(float *o, float const *v) {
	v3 d;
	away((v3 const *)v, (v3 const *)(v + 3), &d);
	float s = d.i * d.i;
	s += d.j * d.j;
	s += d.k * d.k;
	o[0] = s;
}

T products_the_other_way(float *o, float const *v) {
	v3 const *a = (v3 const *)v, *b = a + 1;
	o[0] = a->k * b->k + a->j * b->j + a->i * b->i;
}

T products_over_statements(float *o, float const *v) {
	v3 const *a = (v3 const *)v, *b = a + 1;
	float s = a->i * b->i;
	s += a->j * b->j;
	s += a->k * b->k;
	o[0] = s;
}

T vector_turned(float *o, float const *v) {
	rows const *m = (rows const *)v;
	v3 const *a = (v3 const *)(v + 10);
	v3 *r = (v3 *)o;
	float i = a->i, j = a->j, k = a->k;
	r->i = m->i.i * i + m->j.i * j + m->k.i * k;
	r->j = m->i.j * i + m->j.j * j + m->k.j * k;
	r->k = m->i.k * i + m->j.k * j + m->k.k * k;
}

T vector_against_rows(float *o, float const *v) {
	rows const *m = (rows const *)v;
	v3 const *a = (v3 const *)(v + 10);
	v3 r;
	r.i = dot(&m->i, a);
	r.j = dot(&m->j, a);
	r.k = dot(&m->k, a);
	*(v3 *)o = r;
}

T rows_by_numbers_back(float *o, float const *v, float a, float b, float c) {
	rows const *m = (rows const *)v;
	o[0] = m->k.i * c + m->j.i * b + m->i.i * a;
}

T products_and_a_distance(float *o, float const *v) {
	rows const *m = (rows const *)v;
	o[0] = m->i.i * m->j.i + m->i.j * m->j.j + m->i.k * m->j.k - m->scale;
}

T two_products_and_a_number(float *o, float const *v, float a, float b) {
	rows const *m = (rows const *)v;
	o[0] = m->i.i * a + m->i.j * b + m->i.k;
}

T products_of_a_difference(float *o, float const *v) {
	v3 d;
	away((v3 const *)v, (v3 const *)(v + 3), &d);
	o[0] = dot(&d, (v3 const *)(v + 6));
}

/* These patterns test when a stored field or a value calculated from a call result gets rounded.
   After a branch, x87 reads the field from memory even when clang passes the stored value
   directly to the next calculation. Without the branch, the value stays in SSE.
   A value calculated from a call result goes to memory and rounds before another call. */
T fields_brought_to_length_one(s_fields *p, float a, float b) {
	p->x = p->x * a + b;
	p->y = p->y * a - b;
	float f = (float)(1.0f / sqrt(p->x * p->x + p->y * p->y));
	p->x *= f;
	p->y *= f;
}

T fields_brought_to_length_one_if(s_fields *p, float a, float b) {
	p->x = p->x * a + b;
	p->y = p->y * a - b;
	float s = p->x * p->x + p->y * p->y;
	if (s > 0.0f) {
		float f = (float)(1.0f / sqrt(s));
		p->x *= f;
		p->y *= f;
	}
}

T results_of_two_calls(float *o, float a, float b, float c) {
	float x = callee(a) * 30.0f;
	other_call();
	float y = callee(b) * 30.0f;
	float d = x - y;
	o[0] = d;
	if (d > 0.0f)
		o[1] = (c - y) / d;
}

/* the root of a vector call is an instruction beside the float unit, and a value waits through it */
T product_through_a_vector_root(float *o, float const *v, float a, float b) {
	float m = a * b;
	o[0] = m;
	o[1] = _mm_sqrt_ss(_mm_set_ss(v[0])).m128_f32[0] * v[1] * m;
}

/* what clang's optimizer moves or rewrites: a step that stands ahead of a branch, a quotient in double, a comparison with a
   double, x * 2, and a remainder, which the console calls a function for at its place */
T differences_ahead_of_a_branch(float *o, float const *v, float c) {
	v3 d = { v[0] - v[3], v[1] - v[4], v[2] - v[5] };
	if (c > 1.0f)
		o[0] = (float)sqrt(d.k * d.k + d.j * d.j + d.i * d.i);
}

T quotient_in_double(float *o, float const *v) { o[0] = (float)(1.0 / (v[0] * v[1] + v[2] * v[3] + 0.1f)); }
T difference_against_a_double(float *o, float a, float b, float c) { if (a * b * c - c * b * a > 0.0) o[0] = 1.0f; }
T doubled_under_a_root(float *o, float a, float b) { o[0] = (float)sqrt(a * b * 2.0f); }

T remainder_and_a_call(float *o, float a, float b, float c) {
	float x = a * 1023.0f, r = (float)fmod(x, 1.0f);
	o[1] = x - 0.1f;
	other_call();
	if (c > 1.0f)
		o[0] = b * (1.0f - r) + c * r;
}

/* a comparison with a result of the float unit is made there, with both its sides */
T product_beside_a_root(float *o, float a, float b) { if (a * b < (float)sqrt(a * a * b * b)) o[0] = 1.0f; }

/* what the float unit reads from memory does not keep an expression in SSE, but what SSE has at hand does */
T half_an_edge_under_a_root(float *o, float const *v) {
	float m = (v[0] + v[1]) * 0.5f, d = v[1] - m;
	o[0] = (float)sqrt(d * d + v[2] * v[2]);
	o[1] = m * v[3] + v[4];
}

T record_shortened_in_an_arm(float *o, float const *v, float a, float b) {
	v3 x = *(v3 const *)v;
	float s = x.i * x.i + x.j * x.j;
	if (s > 1.0f) {
		float f = 1.0f / (float)sqrt(s);
		x.i *= f;
		x.j *= f;
	}
	o[0] = x.i * a + b;
	o[1] = x.j * b + a;
}

T own_vector_shortened(float *o, float a) {
	v3 x;
	fill(&x);
	float s = x.i * x.i + x.j * x.j + x.k * x.k;
	if (s > 1.0f) {
		float f = a / (float)sqrt(s);
		x.i *= f;
		x.j *= f;
		x.k *= f;
	}
	keep(&x, o);
	fill(&x);
	o[3] = x.i * a + x.j;
}

T products_through_a_vector(float *o, float const *v, float a) {
	float k = (float)sqrt(a) * 1.5f;
	v3 r;
	scale((v3 const *)v, k, &r);
	o[0] = v[3] + r.i;
	o[1] = v[4] + r.j;
	o[2] = v[5] + r.k;
}

/* four products in one expression are added from the last to the first if each ranks above the one before; squares that the
   source reads through a pointer are read again, in the source's order */
struct four { float i, j, k, w; };
T four_products_of_columns(float *o, float const *v, float a, float b, float c, float e) {
	v3 const *p = (v3 const *)v;
	o[0] = p[0].i * a + p[1].i * b + p[2].i * c + p[3].i * e;
}

T four_squares_of_a_blend(float *o, float const *v, float a) {
	four q;
	q.i = v[0] * a + v[4];
	q.j = v[1] * a + v[5];
	q.k = v[2] * a + v[6];
	q.w = v[3] * a + v[7];
	o[0] = q.i * q.i + q.j * q.j + q.k * q.k + q.w * q.w;
}

T four_squares_read_again(float *o, float a, float b) {
	four *q = (four *)(o + 8);
	q->i = q->i * a + b;
	q->j = q->j * a + b;
	q->k = q->k * a + b;
	q->w = q->w * a + b;
	o[0] = q->i * q->i + q->j * q->j + q->k * q->k + q->w * q->w;
}

/* the fields of a record that is copied as a whole lie in memory */
T fields_of_a_copied_record(float *o, float a, float b) {
	v3 d;
	d.i = (float)cos(a);
	d.j = (float)sin(a);
	d.k = b;
	o[0] = d.i * b - d.j * a;
	*(v3 *)(o + 4) = d;
}

/* one branch of the source whose arm normalizes a vector: clang makes one choice of the factor */
T vector_shortened_in_an_arm(float *o, float const *v, float a, float b, float c) {
	v3 d = *(v3 const *)v;
	float s = (float)sqrt(d.k * d.k + d.j * d.j + d.i * d.i);
	if (s > 0.01f) {
		float f = 1.0f / s;
		d.i *= f;
		d.j *= f;
		d.k *= f;
	}
	o[0] = (float)((double)(d.k * c + d.j * b + d.i * a) - s * 0.3);
}

/* a sign that the source chooses first and multiplies with later: clang makes a choice between two results */
T root_with_a_sign(float *o, float a, float b, float c) {
	float sign = c > 1.0f ? 1.0f : -1.0f;
	o[0] = (float)sqrt(a * b) * sign * c;
}

/* A sign that a parameter chooses is a whole number. That takes no branch, so what follows the root has it unrounded */
T root_with_a_chosen_sign(float *o, bool plus, float a, float b, float c) {
	float t = ((float)sqrt(a) * (plus ? 1 : -1) + b) / (c * 2.0f);
	if (t > 0.0f)
		o[0] = (float)sqrt(t);
}

/* a total that a loop adds up is stored ahead of each call and read back; so it is if a vector call takes the same number */
struct weighed { struct { float volume, mass; } of; };
struct pile { v3 place; weighed const *parts; int count; };
static inline __m128 four_of(float x) { __m128 one = _mm_set_ss(x); return _mm_shuffle_ps(one, one, 0); }
T total_beside_a_vector(float *o, float const *v) {
	pile p;
	p.parts = (weighed const *)v;
	p.count = 5;
	__m128 sum = _mm_setzero_ps();
	float mass = 0.0f, volume = 0.0f;
	for (int i = 0; i < p.count; i++) {
		fill(&p.place);
		sum = _mm_add_ps(sum, four_of(p.parts[i].of.mass));
		mass += p.parts[i].of.mass;
		volume += p.parts[i].of.volume;
	}
	o[0] = mass;
	o[1] = 1.0f / mass;
	o[2] = sum.m128_f32[0];
	o[3] = volume;
}

/* a loop of three small steps is written out: the number of the last turn is made right ahead of the sum, which begins
   with it */
T loop_of_differences(float *o, float const *v) {
	union { v3 name; float n[3]; } d;
	for (int i = 0; i < 3; i++)
		d.n[i] = v[i] - v[i + 3];
	float s = (float)sqrt(d.name.j * d.name.j + d.name.k * d.name.k + d.name.i * d.name.i);
	if (s > 0.0001f) {
		float f = 1.0f / s;
		d.name.i *= f;
		d.name.j *= f;
		d.name.k *= f;
	}
	*(v3 *)(o + 4) = d.name;
	o[0] = s;
}

/* a function of the C library gets what was made ahead of a branch from memory */
T power_behind_a_branch(float *o, float a, float b, float c) {
	if (a < -2.0f)
		a = -2.0f;
	else if (a > 2.0f)
		a = 2.0f;
	float ratio = (float)fabs(a / b);
	float sign = a >= 0.0f ? 1.0f : -1.0f;
	o[0] = (float)pow(ratio, c) * sign * b;
}

/* The step immediately after a store to a local record can still use the value on the float unit,
   even when the function needs the field again after a branch. */
T sine_of_a_stored_field(float *o, float a, float b) {
	v3 r;
	r.j = a;
	r.k = b;
	r.i = (float)sqrt(a);
	float s = (float)sin(r.i);
	if (s > 0.1f)
		o[4] = (float)sin(r.i * b) * s;
	else
		keep(&r, o);
}

/* the console calls floor and ceil with the number as the float unit has it */
T whole_part_of_a_product(float *o, float a, float b, float c) { o[0] = (float)(long)floor((1.0f - a) * b * c * 100000.0f); }

/* After a branch the float unit reads values computed by SSE from memory. These include record fields
   and a variable whose square root the float unit takes. */
T record_made_and_shortened(float *o, float const *v, float a) {
	v3 d;
	d.i = v[0] * a;
	d.j = v[1] * a;
	d.k = v[2] * a;
	float s = d.i * d.i + d.j * d.j + d.k * d.k;
	if (s > 0.5f) {
		float f = 0.7f / (float)sqrt(s);
		d.i *= f;
		d.j *= f;
		d.k *= f;
	}
	o[0] = d.i * a + v[3];
	o[1] = d.j * a - v[3];
	o[2] = d.k * v[4];
}
T rate_across_a_distance(float *o, float const *v) {
	v3 d;
	away((v3 const *)(v + 3), (v3 const *)v, &d);
	float s = v[6] * v[6] + v[7] * v[7];
	if (s > 0.5f) {
		float r = (float)sqrt(s);
		float t = v[6] * d.i + v[7] * d.j;
		o[0] = (d.k * r - t / r * v[8]) / (v[8] * v[8] + s);
	}
}

/* numbers that only other basic blocks read go to memory, so they are made where the sine and the cosine are */
T turned_ahead_of_a_branch(float *o, float const *v, float a, float b) {
	v3 d;
	float c = (float)cos(a), s = (float)sin(a);
	d.i = c * v[0] - s * v[1];
	d.j = s * v[0] + c * v[1];
	if (b > 1.0f) {
		o[0] = d.i * b;
		o[1] = d.j * b;
	} else {
		o[0] = d.i + b;
		o[1] = d.j - b;
	}
}

/* each part of a condition is a branch, and both can lead to the zero, which needs neither d.i nor d.j: so these two lie in
   memory until the last call */
T angles_within_limits(float *o, float const *v) {
	v3 d;
	d.i = dot((v3 const *)v, (v3 const *)(v + 9));
	d.j = dot((v3 const *)(v + 3), (v3 const *)(v + 9));
	d.k = dot((v3 const *)(v + 6), (v3 const *)(v + 9));
	float up = (float)atan2(d.k, sqrt(d.i * d.i + d.j * d.j));
	if (up > 0.9f || up < -0.8f)
		o[0] = 0.0f;
	else
		o[0] = (float)atan2(d.j, d.i);
}

/* a comparison with an expression of the float unit is made there too */
T product_beside_a_product(float *o, float a, float b, float c) {
	if (a * c * b > (float)sqrt(a * a) * b * c)
		o[0] = 1.0f;
}

/* An expression that begins with a variable of the float unit is worked out there (cosine * v->x - sine * v->y), and so is a
   product of such a variable and a number in memory. One that begins with another number (v->x * sine + cosine * v->y) goes by
   the other rules, which give it to SSE here */
T turned_to_both_sides(float *o, float const *v, float a, float b) {
	float s = 1.0f;
	if (b > 0.0f) {
		s = a / b;
		if (s > 1.0f)
			s = 1.0f;
	}
	float c = (float)sqrt(1.0f - s * s), n = 0.0f - s;
	o[0] = v[0] * c - n * v[1];
	o[1] = v[0] * n + c * v[1];
	o[2] = c * v[0] - s * v[1];
	o[3] = v[0] * s + c * v[1];
	o[4] = c * b;
}

/* A signed number that is kept in an unsigned one, as each part of a color is here, is cut on the float unit. The factor is
   larger than a color's, so that many products lie so close below a whole number that rounding would make them that number */
T parts_of_a_color(float *o, float a, float b, float c) {
	unsigned long color = (long)(a * 85000.0f);
	color = (color << 8) | (long)(b * 85000.0f);
	color = (color << 8) | (long)(c * 85000.0f);
	o[0] = (float)(color & 0xffff);
	o[1] = (float)(color >> 16);
}

/* The root of a constant lies on the float unit in double. clang works it out ahead, and would make it a float */
T root_of_a_constant(float *o, float a, float b) {
	float five = (float)sqrt(5.0);
	o[0] = five * (a * 3.0f - 1.0f) * b;
}

/* Three squares under a root are added in double: (k + j) + i if the numbers lie in a variable of the function, a copy or one
   that a call has filled, and in the source's order if they are read from elsewhere. What rounding takes off the root shows
   the last digit of the double */
T rest_of_a_copied_vector(float *o, float const *v) {
	v3 own = *(v3 const *)v;
	float length = PORT_ROUNDED((float)sqrt(own.i * own.i + own.j * own.j + own.k * own.k));
	o[0] = (float)sqrt(own.i * own.i + own.j * own.j + own.k * own.k) - length;
}
T rest_of_a_filled_vector(float *o) {
	v3 own;
	fill(&own);
	float length = PORT_ROUNDED((float)sqrt(own.i * own.i + own.j * own.j + own.k * own.k));
	o[0] = (float)sqrt(own.i * own.i + own.j * own.j + own.k * own.k) - length;
}
T rest_of_a_vector_elsewhere(float *o, float const *v) {
	float length = PORT_ROUNDED((float)sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]));
	o[0] = (float)sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]) - length;
}

/* SSE has no instruction that turns a sign, so the console works out 0 - x, and the minus of a zero has no sign (o[0] and o[4]
   are zeros). The float unit has one, and a product with -1 gives a zero its sign too */
T minus_of_a_zero(float *o, float a) {
	o[1] = -o[0];
	o[2] = -a;
	o[3] = o[4] * -1.0f;
}

/* A sine and a cosine that each arm of a branch works out for itself stay there. clang would take the cosine of one angle out
   of both arms, ahead of the branch */
inline void put_two(float *r, float x, float y) {
	r[0] = x;
	r[1] = y;
}
inline void turn(float const *v, float s, float c, float *r) {
	put_two(r, c * v[0] - s * v[1], v[1] * c + v[0] * s);
}
T turned_in_each_arm(float *o, float const *v, float a, float b) {
	if (b > 1.0f)
		turn(v, (float)sin(-a), (float)cos(a), o);
	else
		turn(v, (float)sin(a), (float)cos(a), o);
}
