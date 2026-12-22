// real.h - the engine's number type. The PSP CPU has no double-precision FPU (doubles are emulated, ~50x slower than float),
// so the PSP build runs the GML VM on float. The Linux test build keeps double for exactness.
#ifndef REAL_H
#define REAL_H
#include <math.h>
#ifdef __PSP__
typedef float real;
#undef floor
#undef ceil
#undef fabs
#undef sin
#undef cos
#undef sqrt
#undef pow
#undef atan2
#undef fmod
#undef fmax
#define floor floorf
#define ceil ceilf
#define fabs fabsf
#define sin sinf
#define cos cosf
#define sqrt sqrtf
#define pow powf
#define atan2 atan2f
#define fmod fmodf
#define fmax fmaxf
#else
typedef double real;
#endif
#endif
