/* sfmt.h - a very small formatter.
 *
 * newlib's snprintf drags the whole vfprintf machinery (and its converts)
 * into the .text of the calculator build, which has to stay inside a 64 KB
 * programme area.  This handles exactly what the UI needs: %s %d %u %x %c
 * %% and a "%.Ns" precision for strings.
 */
#pragma once

int cp_fmt(char *dst, int size, const char *fmt, ...);
