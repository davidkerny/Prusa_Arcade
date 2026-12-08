// prusa_duke3d: the engine's printf goes to the C library (host: stdout, xBuddy: log ring).
#ifndef _PRINTF_H_
#define _PRINTF_H_
#include <stdio.h>
#include <stdarg.h>
#include <stddef.h>
#include "main.h"
#if defined(XBUDDY) && !defined(XB_HOST)
// shortcut: the engine logs a lot while loading; on the printer only xb_log's ring keeps it.
int xb_printf(const char *fmt, ...);
#define printf xb_printf
#endif
#endif
