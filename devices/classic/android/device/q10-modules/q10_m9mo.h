/* SPDX-License-Identifier: GPL-2.0-only */
/* Copyright The bb2droid Authors */
/* Copyright 2026 boartat (Q10 port) */
#ifndef Q10_M9MO_H
#define Q10_M9MO_H
#include <linux/types.h>
/* Power and start the camera program (or power off).  Sleeps. */
int q10_m9mo_power(bool on);
/* Category registers: @n bytes, 1..4. */
int q10_m9mo_rd(u8 cat, u8 byte, int n, u32 *v);
int q10_m9mo_wr(u8 cat, u8 byte, int n, u32 v);
/* Wait for one of the interrupt bits of @mask; the bits, or a negative error. */
int q10_m9mo_wait(u32 mask, int ms);
#endif
