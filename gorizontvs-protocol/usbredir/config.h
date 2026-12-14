#pragma once

#define VERSION "0.15.0"
#define PACKAGE_VERSION "0.15.0"
#define PACKAGE_STRING "usbredir 0.15.0"
#define PACKAGE_BUGREPORT "https://gitlab.freedesktop.org/spice/usbredir/issues"

#define USBREDIR_VISIBLE

/* Visual C++: no attributes of GCC, and the names of POSIX are told to be out of date */
#ifdef _MSC_VER
#define __attribute__(x)
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#ifndef _CRT_NONSTDC_NO_DEPRECATE
#define _CRT_NONSTDC_NO_DEPRECATE
#endif
#endif
