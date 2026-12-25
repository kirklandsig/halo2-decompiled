/* The game calls the host math library with __cdecl. Keep the C++
   float overloads in double where the console keeps results on the
   x87 stack. For example, a product of two cosines rounds only once
   when the game stores the product. */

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
