/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <errno.h>
#include <limits.h>
#include <stdint.h>
#include <sys/time.h>
#include <sys/types.h>
#ifndef SSIZE_MAX
#define SSIZE_MAX LONG_MAX
#endif
#ifdef __cplusplus
extern "C" {
#endif
uint32_t esph_rand32(void);
void fm1p_die(const char *why);
#ifdef __cplusplus
}
#endif
#define LWIP_RAND() esph_rand32()
#define LWIP_PLATFORM_DIAG(x) do { } while (0)
#define LWIP_PLATFORM_ASSERT(x) fm1p_die("LWIP")
