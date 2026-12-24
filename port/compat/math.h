/* port/compat/math.h: the math calls the game makes, each __cdecl (see
   port_crt.h). The host's C library provides them.

   In C++ the game also relies on the float, long double and integer-power
   forms that the C++ standard (1998) adds to these functions: abs(x) of a
   float is not abs(int), and a long double argument has a form of its own.
   They are written here for the functions the game uses, and compute in
   double (long double is double there), one C library call per function.

   The standard's float forms return a float; these return the double. The
   console's compiler leaves the result on the x87 unit, so in
   (float)(cos(yaw) * cos(pitch)) only the product is rounded, and a float
   form that returned a float would round three times and give another last
   bit for about one such product in three. The source says (float) where the
   console rounds. In the same way the console computes what stands under a
   root on the x87 unit: with clang, sqrt and sqrtf below are macros that
   evaluate their argument in double (port/README.md, "Host differences").
   The shared header's two sums of products, dot3f and length_sq3f, return a
   float; directly under a root the console adds their products unrounded
   all the same, so the macro gives the two names a double form there. */

#ifndef PORT_MATH_H
#define PORT_MATH_H

#include "port_crt.h"

PORT_EXTERN_C_BEGIN

double __cdecl sqrt(double x);
double __cdecl sin(double x);
double __cdecl cos(double x);
double __cdecl tan(double x);
double __cdecl asin(double x);
double __cdecl acos(double x);
double __cdecl atan(double x);
double __cdecl atan2(double y, double x);
double __cdecl exp(double x);
double __cdecl log(double x);
double __cdecl log10(double x);
double __cdecl pow(double x, double y);
double __cdecl fmod(double x, double y);
double __cdecl floor(double x);
double __cdecl ceil(double x);
double __cdecl fabs(double x);

/* the float functions the game calls by name, defined here on every host:
   in double, rounded to float, as the C++ float forms below compute.
   Windows's 32-bit C libraries do not export them (msvcrt.dll and
   ucrtbase.dll have none of these but powf, in ucrtbase only), so a Windows
   build would otherwise leave them unresolved (port/README.md, "Linking");
   and an ELF host's own float functions are other algorithms, whose result
   differs from the double function's rounded to float in about one call in
   70 for sinf, cosf and tanf on this host (probe.py --host-differences), so
   Linux and Windows builds would not compute the same. The console's code
   for them is not read; its library has no float sine or cosine of its own
   (port/README.md, "Host differences"). */
#ifdef __cplusplus
#define PORT_MATH_INLINE inline
#else
#define PORT_MATH_INLINE static __inline
#endif
#define PORT_MATH_F1(name) \
	PORT_MATH_INLINE float __cdecl name##f(float x) { return (float)name((double)x); }
#define PORT_MATH_F2(name) \
	PORT_MATH_INLINE float __cdecl name##f(float x, float y) { return (float)name((double)x, (double)y); }
PORT_MATH_F1(sqrt)
PORT_MATH_F1(sin)
PORT_MATH_F1(cos)
PORT_MATH_F1(tan)
PORT_MATH_F1(exp)
PORT_MATH_F1(log)
PORT_MATH_F2(pow)
PORT_MATH_F2(fmod)
PORT_MATH_F1(floor)
PORT_MATH_F1(fabs)
#undef PORT_MATH_F1
#undef PORT_MATH_F2
#undef PORT_MATH_INLINE

PORT_EXTERN_C_END

#ifdef __cplusplus

#define PORT_MATH_1(f) \
	inline double __cdecl f(float x) { return f((double)x); } \
	inline long double __cdecl f(long double x) { return f((double)x); }
#define PORT_MATH_2(f) \
	inline double __cdecl f(float x, float y) { return f((double)x, (double)y); } \
	inline long double __cdecl f(long double x, long double y) { return f((double)x, (double)y); }

PORT_MATH_1(sqrt)
PORT_MATH_1(sin)
PORT_MATH_1(cos)
PORT_MATH_1(tan)
PORT_MATH_1(asin)
PORT_MATH_1(acos)
PORT_MATH_1(atan)
PORT_MATH_2(atan2)
/* one float and one double: the arc tangent of a float and a root */
inline double __cdecl atan2(float y, double x) { return atan2((double)y, x); }
inline double __cdecl atan2(double y, float x) { return atan2(y, (double)x); }
PORT_MATH_1(exp)
PORT_MATH_1(log)
PORT_MATH_1(log10)
PORT_MATH_2(pow)
PORT_MATH_2(fmod)
PORT_MATH_1(floor)
PORT_MATH_1(ceil)
PORT_MATH_1(fabs)

#undef PORT_MATH_1
#undef PORT_MATH_2

/* a power with an integer exponent */
inline double __cdecl pow(double x, int y) { return pow(x, (double)y); }
inline float __cdecl pow(float x, int y) { return (float)pow((double)x, (double)y); }
inline long double __cdecl pow(long double x, int y) { return pow((double)x, (double)y); }

/* the absolute value of a floating-point number */
inline float __cdecl abs(float x) { return (float)fabs((double)x); }
inline double __cdecl abs(double x) { return fabs(x); }
inline long double __cdecl abs(long double x) { return fabs((double)x); }

#endif /* __cplusplus */

#ifdef __clang__
#ifdef __cplusplus
/* the two sums of include/real_math_types.h as the console adds them under a
   root: each product and the sum in double. They are templates so that this
   header needs no type of the game; a file that never calls them pays
   nothing. */
struct port_root_dot3f
{
	template <class A, class B> double operator()(A const *a, B const *b) const
	{
		return (double)a->i * b->i + (double)a->j * b->j + (double)a->k * b->k;
	}
};
struct port_root_length_sq3f
{
	template <class A> double operator()(A const *v) const
	{
		return (double)v->i * v->i + (double)v->j * v->j + (double)v->k * v->k;
	}
};
/* the argument evaluated in double, whatever its operands are (see above).
   Inside it the names dot3f and length_sq3f mean the double forms: a local
   object hides the function of the same name for the length of the
   argument. Where the console does round such a sum before its root, the
   source keeps it in a named real ahead of the root. */
#define sqrt(x) __extension__({ _Pragma("clang fp eval_method(double)") \
	port_root_dot3f dot3f; \
	port_root_length_sq3f length_sq3f; \
	(void)dot3f; (void)length_sq3f; (sqrt)(x); })
#else
#define sqrt(x) __extension__({ _Pragma("clang fp eval_method(double)") (sqrt)(x); })
#endif
/* the console's float root is the same instruction as its double one: its
   argument is not rounded first, and its result only where the source
   stores it */
#define sqrtf(x) sqrt(x)
#endif

#endif /* PORT_MATH_H */
