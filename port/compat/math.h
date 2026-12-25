/* The game calls the host math library with __cdecl. Keep the C++
   float overloads in double where the console keeps results on the
   x87 stack. For example, a product of two cosines rounds only once
   when the game stores the product. */

#ifndef PORT_MATH_H
#define PORT_MATH_H

#include "port_crt.h"

PORT_EXTERN_C_BEGIN

double __cdecl sqrt(double x);

/* The console's program has no library function for a sine, a cosine, a
   tangent, an arc tangent or a logarithm: its compiler wrote the processor's
   own instructions in their place. A C library's result is another in the last
   bit of the double, on each system in other calls (Linux's sine once in 650,
   the arc tangent of two numbers in Wine's Windows library once in 6), and
   where the game takes two near angles from each other that bit could come up
   in the float. So on an x86 the game's calls are those instructions, on every
   system the same. The console's library worked out an arc sine and an arc
   cosine; its steps are not known, and here they are the arc tangent of what
   root((1 - x)(1 + x)) and x make. The functions have a name of the port's own
   in an object, so that the host's stay what they are for its other callers. */
#if defined(__cplusplus) && defined(__i386__) && defined(PORT_C_LABEL)
#define PORT_X87(name, arguments, code) \
	double __cdecl name arguments PORT_C_LABEL("port_x87_" #name); \
	inline __attribute__((naked)) double __cdecl name arguments { __asm__(code "ret" : ); }
/* an instruction with an argument of the function's, for an assembler of either spelling ({ this one | that one }) */
#define PORT_X87_WITH(instruction, place) instruction "{l " place "(%%esp)| qword ptr [esp + " place "]}\n\t"
#define PORT_X87_ROOT "fld1\n\t" PORT_X87_WITH("fsub", "4") "fld1\n\t" PORT_X87_WITH("fadd", "4") "fmulp\n\tfsqrt\n\t"
#else
#define PORT_X87(name, arguments, code) double __cdecl name arguments;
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
#undef PORT_X87
#undef PORT_X87_WITH
#undef PORT_X87_ROOT

double __cdecl exp(double x);
double __cdecl pow(double x, double y);
double __cdecl fmod(double x, double y);
double __cdecl floor(double x);
double __cdecl ceil(double x);
double __cdecl fabs(double x);

/* The named float functions round the double result on both hosts.
   Some Windows libraries lack these calls and native float algorithms
   can give different last bits. */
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
/* Under a square root the console keeps both products and sums in
   double. Templates let this header precede the game types. */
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
/* Hide the two float functions only inside the root argument.
   A named real stored before the call still rounds as usual. */
#define sqrt(x) __extension__({ _Pragma("clang fp eval_method(double)") \
	port_root_dot3f dot3f; \
	port_root_length_sq3f length_sq3f; \
	(void)dot3f; (void)length_sq3f; (sqrt)(x); })
#else
#define sqrt(x) __extension__({ _Pragma("clang fp eval_method(double)") (sqrt)(x); })
#endif
/* The console uses the same instruction for both roots. */
#define sqrtf(x) sqrt(x)
#endif

#endif /* PORT_MATH_H */
