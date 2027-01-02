/* port/compat/math.h: the math.h that the game's files include. It gives each function
   the console's precision. The parts, in this order: the functions for double; the ones
   with an f at the end, for float; the C++ overloads; and sqrt as a macro for clang. The
   overloads that take a float return a double, since the console keeps such results on the
   x87 stack: a product of two cosines, for example, rounds only once, when the game stores
   it. Only pow(float, int) and abs(float) return a float. Functions of the host's library
   are called with __cdecl. */

#ifndef PORT_MATH_H
#define PORT_MATH_H

#include "port_crt.h"

PORT_EXTERN_C_BEGIN

double __cdecl sqrt(double x);

/* The console's own x87 instructions where that is possible. A library can
   differ in the last bit of a double, which can survive subtraction of
   two nearly equal angles. The console uses library routines for asin
   and acos whose exact steps are unknown. The port uses the arc tangent
   with x and sqrt((1 - x)(1 + x)).

   None of these functions changes memory. So the console works out the sine of one number once. A number that it
   stored before an instruction such as a sine is still at hand after it, unrounded. PORT_NUMBERS_ONLY tells clang
   that memory stays as it is.

   PORT_X87 declares a function. For C++ files of the game on an x86, where
   msvc.h has defined PORT_C_LABEL, it also writes it out: code leaves the
   result on top of the x87 stack. The symbol is port_x87_NAME there, so
   that the port's C files still get the host library's function. */
#define PORT_NUMBERS_ONLY __attribute__((const))
#if defined(__cplusplus) && defined(__i386__) && defined(PORT_C_LABEL)
#define PORT_X87(name, arguments, code) \
	PORT_NUMBERS_ONLY double __cdecl name arguments PORT_C_LABEL("port_x87_" #name); \
	inline __attribute__((naked)) double __cdecl name arguments { __asm__(code "ret" : ); }
/* An instruction with a double at a byte offset from ESP, in AT&T and in Intel syntax. The first argument lies at 4 and
   the second at 12. */
#define PORT_X87_WITH(instruction, place) instruction "{l " place "(%%esp)| qword ptr [esp + " place "]}\n\t"
/* sqrt((1 - x)(1 + x)) for the first argument */
#define PORT_X87_ROOT "fld1\n\t" PORT_X87_WITH("fsub", "4") "fld1\n\t" PORT_X87_WITH("fadd", "4") "fmulp\n\tfsqrt\n\t"
#else
#define PORT_X87(name, arguments, code) PORT_NUMBERS_ONLY double __cdecl name arguments;
#endif
PORT_X87(sin, (double x), PORT_X87_WITH("fld", "4") "fsin\n\t")
PORT_X87(cos, (double x), PORT_X87_WITH("fld", "4") "fcos\n\t")
PORT_X87(tan, (double x), PORT_X87_WITH("fld", "4") "fptan\n\tfstp {%%st(0)|st(0)}\n\t")
PORT_X87(asin, (double x), PORT_X87_WITH("fld", "4") PORT_X87_ROOT "fpatan\n\t")
PORT_X87(acos, (double x), PORT_X87_ROOT PORT_X87_WITH("fld", "4") "fpatan\n\t")
PORT_X87(atan, (double x), PORT_X87_WITH("fld", "4") "fld1\n\tfpatan\n\t")
PORT_X87(atan2, (double y, double x), PORT_X87_WITH("fld", "4") PORT_X87_WITH("fld", "12") "fpatan\n\t")
PORT_X87(log, (double x), "fldln2\n\t" PORT_X87_WITH("fld", "4") "fyl2x\n\t")
PORT_X87(log10, (double x), "fldlg2\n\t" PORT_X87_WITH("fld", "4") "fyl2x\n\t")
#undef PORT_NUMBERS_ONLY
#undef PORT_X87
#undef PORT_X87_WITH
#undef PORT_X87_ROOT

double __cdecl exp(double x);
double __cdecl pow(double x, double y);
double __cdecl fmod(double x, double y);
double __cdecl floor(double x);
double __cdecl ceil(double x);
double __cdecl fabs(double x);

/* These inline functions call the double version and round its result to float.
   Some Windows libraries lack these functions. Native float versions can differ in the last bit.
   Under clang, the macro below redirects sqrtf calls to sqrt and keeps the double result. */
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

/* The overloads of a function with one or two arguments: for float, which returns a double (see the top), and for long
   double, which is worked out as a double. */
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
/* A call with one float and one double, as the arc tangent of a float and a root, would fit the others equally well. */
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

/* With an integer exponent, pow(float, int) returns float. The pow(float, float) overload returns double. */
inline double __cdecl pow(double x, int y) { return pow(x, (double)y); }
inline float __cdecl pow(float x, int y) { return (float)pow((double)x, (double)y); }
inline long double __cdecl pow(long double x, int y) { return pow((double)x, (double)y); }

/* abs is for whole numbers in C (port_crt.h). In C++ it takes floating-point numbers too. */
inline float __cdecl abs(float x) { return (float)fabs((double)x); }
inline double __cdecl abs(double x) { return fabs(x); }
inline long double __cdecl abs(long double x) { return fabs((double)x); }

#endif /* __cplusplus */

/* Under clang sqrt is a macro, so that its argument is worked out in double as on the console. */
#ifdef __clang__
#ifdef __cplusplus
/* Under a square root the console keeps both products and sums in
   double, also in the game's own dot3f and length_sq3f. These two stand
   in for them. As templates they need no type of the game's, which this
   header comes before. */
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
		return port_root_dot3f()(v, v);
	}
};
/* Inside sqrt, local objects named dot3f and length_sq3f hide the game's
   float functions and compute in double. A real stored before the call
   still rounds to float. */
#define sqrt(x) __extension__({ _Pragma("clang fp eval_method(double)") \
	port_root_dot3f dot3f; \
	port_root_length_sq3f length_sq3f; \
	(void)dot3f; (void)length_sq3f; (sqrt)(x); })
#else
#define sqrt(x) __extension__({ _Pragma("clang fp eval_method(double)") (sqrt)(x); })
#endif
/* The console uses the same instruction for both roots. Here sqrtf also returns double. */
#define sqrtf(x) sqrt(x)
#endif

#endif /* PORT_MATH_H */
