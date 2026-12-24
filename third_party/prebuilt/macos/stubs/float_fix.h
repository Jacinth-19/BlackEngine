#pragma once
// Darwin libc++ in C++20 mode can leave FLT_MIN/FLT_MAX undefined after
// <algorithm>/<cmath> have been included. Force-including this header puts
// <float.h> first in every translation unit so the macros survive.
#include <float.h>
#ifndef FLT_MAX
#define FLT_MAX __FLT_MAX__
#endif
#ifndef FLT_MIN
#define FLT_MIN __FLT_MIN__
#endif
