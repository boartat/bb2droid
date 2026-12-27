// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
/* Q10: stills of the M9MO image processor: a finished JPEG file, taken while the preview streams. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#include "isp.h"

#define Q20_CHIP_STILL "/proc/q20_cam_still"

struct q20_still {
    uint8_t *buf;       /* information block + JPEG */
    const uint8_t *jpeg;
    size_t len;
    uint8_t *yuv;       /* the picture as UYVY, when it was asked for */
};

/* Takes one still. 0 or a negative errno. */
int q20_still_take(struct q20_still *s);
/* The JPEG file with app1 (EXIF payload) in front. Its length or -ENOSPC. */
int q20_still_copy(const struct q20_still *s, const uint8_t *app1, size_t app1_len, uint8_t *dst, size_t cap);
/* Decodes it to UYVY at 1/denom (1, 2, 4, 8) of its size. */
int q20_still_decode(struct q20_still *s, int denom, struct q20_raw *raw);
void q20_still_free(struct q20_still *s);
