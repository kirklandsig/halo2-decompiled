/* port/compat/math.h: the math calls the game makes, each __cdecl (see
   port_crt.h). The host's C library provides them.

   In C++ the game also relies on the float, long double and integer-power
   forms that the C++ standard (1998) adds to these functions: sqrt(x) of a
   float is a float, abs(x) of a float is not abs(int), and a long double
   argument has a form of its own. They are written here for the functions
   the game uses. The float and long double forms compute in double, which
   is what the console's x87 code does (long double is double there) and
   keeps one C library call per function. */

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
	inline float __cdecl f(float x) { return (float)f((double)x); } \
	inline long double __cdecl f(long double x) { return f((double)x); }
#define PORT_MATH_2(f) \
	inline float __cdecl f(float x, float y) { return (float)f((double)x, (double)y); } \
	inline long double __cdecl f(long double x, long double y) { return f((double)x, (double)y); }

PORT_MATH_1(sqrt)
PORT_MATH_1(sin)
PORT_MATH_1(cos)
PORT_MATH_1(tan)
PORT_MATH_1(asin)
PORT_MATH_1(acos)
PORT_MATH_1(atan)
PORT_MATH_2(atan2)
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

#endif /* PORT_MATH_H */
