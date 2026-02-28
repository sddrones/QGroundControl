/**
 * MinGW math shim: provide C99/C++ math symbols (cbrt, round, fmin, fmax, etc.)
 * when linking static GeographicLib and Qt's MinGW has no libm/libmingwex.
 * Use GCC built-ins so no external library is required.
 */
#if defined(__MINGW32__) || defined(__MINGW64__)

#define _CRT_INTERNAL_NONSTDC_NAMES 0
#include <math.h>

double cbrt(double x) { return __builtin_cbrt(x); }
double round(double x) { return __builtin_round(x); }
float roundf(float x) { return __builtin_roundf(x); }
long double roundl(long double x) { return __builtin_roundl(x); }
/* Modern MinGW (GCC 13+) already provides fmin/fmax. Keeping local definitions
 * conflicts with runtime symbols and can cause recursive calls in some configs.
 * Use the system-provided fmin/fmax directly to avoid duplicate definitions. */
/* double fmin(double a, double b) { return __builtin_fmin(a, b); } */
/* double fmax(double a, double b) { return __builtin_fmax(a, b); } */
/* float fminf(float a, float b) { return __builtin_fminf(a, b); } */
/* float fmaxf(float a, float b) { return __builtin_fmaxf(a, b); } */
double trunc(double x) { return __builtin_trunc(x); }
float truncf(float x) { return __builtin_truncf(x); }
double copysign(double x, double y) { return __builtin_copysign(x, y); }
float copysignf(float x, float y) { return __builtin_copysignf(x, y); }
long lround(double x) { return __builtin_lround(x); }
long lroundf(float x) { return __builtin_lroundf(x); }
double remquo(double x, double y, int *q) { return __builtin_remquo(x, y, q); }
float remquof(float x, float y, int *q) { return __builtin_remquof(x, y, q); }
double asinh(double x) { return __builtin_asinh(x); }
double atanh(double x) { return __builtin_atanh(x); }
float atanhf(float x) { return __builtin_atanhf(x); }
double log2(double x) { return __builtin_log2(x); }
double exp2(double x) { return __builtin_exp2(x); }

#endif
