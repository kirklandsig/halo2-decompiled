/* port/compat/float_unit_test.cpp: the patterns float_unit_test.py compiles. Each shows one question of where a float is
   rounded, in the fewest steps that ask it. The test compiles them as a file with SSE and as one without, runs each on the
   same 20,000 inputs and compares a checksum of the results with the one that the console's compiler's code gave.

   The parameters say what a pattern gets: o has room for 24 floats, of which the first 8 are 0 and the others input. */

#include <math.h>

#define T extern "C" void __cdecl
#define R extern "C" float __cdecl
#ifndef PORT_ROUNDED
#define PORT_ROUNDED(x) (x)       /* the console's compiler, for the checksums */
#endif

float callee(float x);
void other_call(void);

/* a result of the float unit in an expression: neither the cast nor the name rounds it */
R root_times(float a, float b) { return (float)sqrt(a) * b; }
T root_and_root(float *o, float a, float b) { *o = (float)sqrt(a) + (float)sqrt(b); }
T root_in_quotient(float *o, float a, float b) { *o = 1.0f - ((float)sqrt(a) + b) / a; }
T root_named(float *o, float a, float b, float c) { float t = (float)sqrt(a) - b; o[0] = t * c + a; }
T root_stored_too(float *o, float a, float b) { float t = (float)sqrt(a); o[0] = t; o[1] = t * b; }
T directions(float *o, float a, float b) { float c = (float)cos(b); o[0] = (float)cos(a) * c; o[1] = (float)sin(a) * c; o[2] = (float)sin(b); }
T double_narrowed(float *o, double d, float b) { float t = (float)d; *o = t * b + b; }
R absolute(float a, float b, float c) { return (float)fabs(a - b) < c * 0.1f ? 1.0f : 0.0f; }

/* what serves only the float unit is worked out there too */
T sum_times_root(float *o, float a, float b, float c) { *o = (a * b + c) * (float)sqrt(a); }
T sine_of_sum(float *o, float a, float b, float c) { *o = (float)sin(a * b + c) * b; }
T root_of_variable(float *o, float a, float b, float c) { float s = a * b + c; o[0] = (float)sqrt(s); o[1] = s; }
R returned_sum(float a, float b, float c) { return a * b + c; }
R returned_twice_used(float a, float b, float c) { float m = a * b; float n = m + c; return n * m - c; }
T long_sum(float *o, float const *b, float a) { float s = (float)sin(a); o[0] = s * b[0] + b[1] * b[2] + b[3] * b[4] + b[5] * b[6] + b[7] * b[8]; }

/* a result that is used several times */
T root_three_times(float *o, float a, float b, float c, float d) { float s = (float)sin(a); o[0] = s * b; o[1] = s * c; o[2] = s * d; }
T two_in_two_sums(float *o, float a, float b, float c) { float s = (float)sin(a), e = (float)cos(a); o[0] = s * b + e * c; o[1] = e * b - s * c; }
T inverse_root(float *o, float a) { float s = 1.0f / (float)sqrt(a); o[8] *= s; o[9] *= s; o[10] *= s; }
T derived_variable(float *o, float a, float b, float c) { float s = (float)sqrt(a); float t = s * b; o[0] = t + c; o[1] = t * c; o[2] = t; }
T rotation_row(float *o, float const *b, float a, float e) { float s = (float)sin(a), c = (float)cos(a); o[8] = o[8] * c + b[0] * e - b[3] * s; o[9] = o[9] * c + b[1] * e - b[4] * s; o[10] = o[10] * c + b[2] * e - b[5] * s; }

/* beside a variable of SSE */
T times_sse(float *o, float a, float b, float c) { float s = (float)sin(a); float m = b * c; o[0] = s * m; o[1] = m; }
T sum_with_sse(float *o, float const *b, float a) { float s = (float)sin(a); float m = b[0] * b[1] + b[2]; o[0] = s * b[3] + m * b[7]; o[1] = s * b[4] + m * b[8]; }
T sum_with_sse_once(float *o, float const *b, float a) { float s = (float)sin(a); float m = b[0] * b[1] + b[2]; o[0] = s * b[3] + m * b[7]; }
T one_less_cosine(float *o, float const *b, float a) { float c = (float)cos(a); float d = 1.0f - c; o[0] = d * b[0] + c * b[1]; o[1] = d * b[2] + c * b[3]; o[2] = d * b[4] + c * b[5]; }
T one_less_cosine_once(float *o, float const *b, float a) { float c = (float)cos(a); float d = 1.0f - c; o[0] = d * b[0]; o[1] = c * b[1]; }
T dot_times_cosine(float *o, float const *b, float a) { float c = (float)cos(a); float d = (b[0] * b[1] + b[2] * b[3]) * (1.0f - c); o[0] = c * b[3] + d * b[7]; o[1] = c * b[4] + d * b[8]; }

/* across a branch */
T unit_vector(float *o) { float l = (float)sqrt(o[8] * o[8] + o[9] * o[9] + o[10] * o[10]); if (l > 0.0001f) { float s = 1.0f / l; o[8] *= s; o[9] *= s; o[10] *= s; } }
T kept_behind_branch(float *o, float a, float b, float c, float d) { float s = (float)sqrt(a) - b; o[0] = s * c; if (o[0] > d) o[1] = s; }
T one_of_two(float *o, float a, float b, float c) { float t = (float)sqrt(a); if (c > 1.5f) t = b; *o = t * a + b; }
T limited(float *o, float a, float b, float c) { float m = (float)fabs(a); if (m > b) m = b; *o = m * c + a; }
T sum_in_loop(float *o, float const *v, float a) { float t = 0.0f; int n = 1 + (int)(a * 3.0f); for (int i = 0; i < n; i++) t += v[i] * v[i]; *o = t; }

/* a function's result, and calls between */
T result_used(float *o, float a, float b, float c) { *o = callee(a) * b + c; }
R result_returned(float a, float b) { return callee(a) + b * 3.0f; }
T two_results(float *o, float a, float b) { float t = callee(a); float u = callee(b); *o = t * u; }
T root_across_call(float *o, float a, float b) { float t = (float)sqrt(a); other_call(); *o = t * b + a; }

/* plain arithmetic, and conversions */
T plain_variable(float *o, float a, float b, float c, float d) { float t = a * b + c * d; o[0] = t * a; o[1] = t * b; o[2] = (float)(t * c) * d; }
T from_integers(float *o, float a, float b) { int i = (int)(a * 1e8f); o[0] = (float)i * a + 1.5f; o[1] = (float)((unsigned)i * 5u) * b + 1.5f; o[2] = (float)(short)i * a + 1.5f; }
R to_integer(float a, float b) { return (float)(int)((float)sqrt(a) * b * 1000.0f); }

/* divisions */
T by_constants(float *o, float a, float b, float c, float d) { o[0] = a / 3.0f; o[1] = b / 2.0f; o[2] = c / 0.1f; o[3] = d / 255.0f; }
T by_one_number(float *o, float a, float b, float c, float d) { o[0] = a / c; o[1] = b / c; o[2] = d / c; }
T one_and_another(float *o, float a, float b, float c) { o[0] = 1.0f / c; o[1] = b / c; }
T by_one_sum(float *o, float a, float b, float c) { o[0] = a / (b + c); o[1] = b / (b + c); }
T behind_branch(float *o, float a, float b, float c) { o[0] = a / c; if (o[0] > b) o[1] = b / c; }
T in_a_formula(float *o, float a, float b, float c, float d) { o[0] = (a * d - b) / c * d + a; o[1] = (b * d - a) / c * d + b; o[2] = (d * d - a) / c * d + c; }
T in_a_loop(float *o, float const *b, float a) { for (int i = 0; i < 3; i++) { float x = b[i] - b[i + 1]; o[i] = (x * (a - 1.0f) / (a * 3.0f) + b[i + 1]) * a / (a * 2.0f) + b[i + 2]; } }
T whole_by_whole(float *o, float a, float b) { int n = (int)(a * 90.0f) + 1, m = (int)(b * 70.0f); o[0] = 1.0f / (float)n; o[1] = (float)m / (float)n; }

/* a value beside one that PORT_ROUNDED stores (the console's compiler stores the third of the three by itself) */
T beside_a_stored(float *o, float const *b, float a, float c) { float x = 1.0f / b[0], y = 1.0f / b[1], z = PORT_ROUNDED(1.0f / b[2]); o[0] = a * x; o[1] = a * y; o[2] = a * z; o[3] = c * x; o[4] = c * y; o[5] = c * z; }

/* a minus sign, and a field that is read again */
T minus_sum(float *o, float a, float b, float c, float d) { o[0] = -(a * b + c * d) * a; o[1] = 1.0f - -(a * d + b) * c; }
T minus_root(float *o, float a, float b, float c) { float s = -(float)sqrt(a * b); o[0] = s * c; o[1] = -(s + c) * b; }
T minus_variable(float *o, float a, float b, float c) { float t = -(a * b + c); o[0] = t * a; o[1] = t * b - c; }
struct s_fields { float x, y, limit, out; };
T field_and_limit(s_fields *p, float a) { p->x += a * 0.1f; if (p->x > p->limit) p->out = p->x * a; }
T field_twice(s_fields *p, float a, float b) { p->x += a * b; p->y = p->x * p->limit; p->out = p->x * a; }
T field_and_pointer(s_fields *p, float const *step) { p->x += *step; p->y += *step; p->out = p->x > p->limit ? p->x - p->limit : p->y; }
T field_next(s_fields *p, float const *step, float a) { p->x += *step; p->y = p->x * a; p->out = p->x * a; }
T across_a_call(float *o, float a, float b, float c) { float t = a * b + c; o[0] = t * c; if (t > a) o[1] = t * b; other_call(); o[2] = t * a; }

/* what clang's optimiser hides: a store at the end of both arms, a sign cleared in memory, a function written in place */
T both_arms(float *o, float a, float b) { if (a > 1.0f) { float s = 1.0f / (float)sqrt(a); o[0] = s * b; o[1] = s * a; } else { o[0] = 0.0f; o[1] = 1.0f; } }
T sign_cleared(float *o, float a, float b, float c) { float v = (a * b - c) * 8.1f; *(unsigned long *)&v &= 0x7fffffff; v += 4096.0f; o[0] = v; }
struct s_six { float v[6]; float total(void) const { return (((((v[0] * v[1] + v[2]) * v[3] + v[4]) * v[5] - v[0]) * v[2] + v[3]) * v[1] - v[5]) * v[4]; } };
T method_between(float *o, float const *b, float a) { float s = (float)sqrt(a); o[0] = ((s_six const *)b)->total(); o[1] = s * b[0]; o[2] = s * b[1]; }
