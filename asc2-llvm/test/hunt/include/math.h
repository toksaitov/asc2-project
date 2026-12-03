/*
 * csmith's runtime includes <math.h> and has functions of floating point
 * that call `fabs` and `fabsf`. The programs, made with no floating point,
 * call none of them.
 */

#ifndef MATH_H
#define MATH_H

#define fabs(x) __builtin_fabs(x)
#define fabsf(x) __builtin_fabsf(x)

#endif
