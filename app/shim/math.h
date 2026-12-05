/* math.h for the Android build (no system headers): compiler builtins, which become single
   instructions on arm64, plus the few libm functions romui.c uses */
#ifndef SHIM_MATH_H
#define SHIM_MATH_H
#define fabsf __builtin_fabsf
#define floorf __builtin_floorf
#define ceilf __builtin_ceilf
#define fmaxf __builtin_fmaxf
#define fminf __builtin_fminf
#define sqrtf __builtin_sqrtf
float cosf(float);
float sinf(float);
#endif
