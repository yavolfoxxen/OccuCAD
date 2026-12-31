// SPDX-License-Identifier: LGPL-2.1-or-later
// The static test program for Android has no liblog. These functions replace it.
#include <stdarg.h>
#include <stdio.h>
int __android_log_print(int p, const char* t, const char* f, ...) { (void)p; (void)t; va_list a; va_start(a, f); int r = vfprintf(stderr, f, a); va_end(a); return r; }
int __android_log_write(int p, const char* t, const char* s) { (void)p; (void)t; return fputs(s, stderr); }
