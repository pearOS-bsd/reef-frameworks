/* SPDX-License-Identifier: BSD-2-Clause
 * The two Apple-only math entry points that compilers emit (sincos and exp10 as a pair), on top of openlibm. */
extern double sin(double), cos(double), pow(double, double);
extern float sinf(float), cosf(float), powf(float, float);
struct sc { double s, c; };
struct scf { float s, c; };
struct sc __sincos_stret(double x) { struct sc r = { sin(x), cos(x) }; return r; }
struct scf __sincosf_stret(float x) { struct scf r = { sinf(x), cosf(x) }; return r; }
double __exp10(double x) { return pow(10.0, x); }
float __exp10f(float x) { return powf(10.0f, x); }

/* compiler-rt's complex multiplication (without the recovery of infinities that it does) */
_Complex double __muldc3(double a, double b, double c, double d) { return __builtin_complex(a * c - b * d, a * d + b * c); }
_Complex float __mulsc3(float a, float b, float c, float d) { return __builtin_complex(a * c - b * d, a * d + b * c); }
_Complex long double __mulxc3(long double a, long double b, long double c, long double d) { return __builtin_complex(a * c - b * d, a * d + b * c); }
