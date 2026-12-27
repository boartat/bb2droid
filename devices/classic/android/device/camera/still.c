// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
/* Q10: stills of the M9MO image processor. What: still.h. */
#include <errno.h>
#include <fcntl.h>
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include <jpeglib.h>

#include "still.h"

#define STILL_MAX (0x380000)

static uint32_t be32(const uint8_t *p)
{
    return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3];
}

int q20_still_take(struct q20_still *s)
{
    size_t have = 0, want = 64;
    uint32_t off, len;
    int fd, rc = 0;

    memset(s, 0, sizeof(*s));
    s->buf = malloc(STILL_MAX);
    if (s->buf == NULL)
        return -ENOMEM;
    fd = open(Q20_CHIP_STILL, O_RDWR | O_CLOEXEC);
    if (fd < 0) {
        rc = -errno;
        goto fail;
    }
    if (write(fd, "1", 1) != 1)
        rc = -errno;
    lseek(fd, 0, SEEK_SET);
    while (rc == 0 && have < want) {
        ssize_t n = read(fd, s->buf + have, want - have);
        if (n <= 0) {
            rc = n < 0 ? -errno : -EIO;
        } else if ((have += (size_t)n) == 64 && want == 64) {
            off = be32(s->buf);
            len = be32(s->buf + 4);
            if (off < 64 || off > 0x10000 || len < 1024 || len > STILL_MAX - off) {
                rc = -EPROTO;
            } else {
                want = off + len;
                s->jpeg = s->buf + off;
                s->len = len;
            }
        }
    }
    close(fd);
    if (rc == 0 && (s->jpeg[0] != 0xff || s->jpeg[1] != 0xd8 || s->jpeg[s->len - 2] != 0xff || s->jpeg[s->len - 1] != 0xd9))
        rc = -EPROTO;
    if (rc == 0)
        return 0;
fail:
    q20_still_free(s);
    return rc;
}

void q20_still_free(struct q20_still *s)
{
    free(s->buf);
    free(s->yuv);
    memset(s, 0, sizeof(*s));
}

int q20_still_copy(const struct q20_still *s, const uint8_t *app1, size_t app1_len, uint8_t *dst, size_t cap)
{
    size_t skip = 2, n = 0;

    /* the chip's own APP segments go: the EXIF block replaces them */
    while (skip + 4 <= s->len && s->jpeg[skip] == 0xff && s->jpeg[skip + 1] >= 0xe0 && s->jpeg[skip + 1] <= 0xef)
        skip += 2 + ((size_t)s->jpeg[skip + 2] << 8 | s->jpeg[skip + 3]);
    if (skip >= s->len || 2 + 4 + app1_len + s->len - skip > cap)
        return -ENOSPC;
    dst[n++] = 0xff;
    dst[n++] = 0xd8;
    if (app1 != NULL && app1_len > 0) {
        dst[n++] = 0xff;
        dst[n++] = 0xe1;
        dst[n++] = (uint8_t)((app1_len + 2) >> 8);
        dst[n++] = (uint8_t)(app1_len + 2);
        memcpy(dst + n, app1, app1_len);
        n += app1_len;
    }
    memcpy(dst + n, s->jpeg + skip, s->len - skip);
    return (int)(n + s->len - skip);
}

struct err {
    struct jpeg_error_mgr pub;
    jmp_buf jump;
};

static void err_exit(j_common_ptr cinfo)
{
    longjmp(((struct err *)cinfo->err)->jump, 1);
}

static void err_output(j_common_ptr cinfo)
{
    (void)cinfo;
}

int q20_still_decode(struct q20_still *s, int denom, struct q20_raw *raw)
{
    struct jpeg_decompress_struct c;
    struct err e;
    uint8_t *volatile line = NULL;

    memset(&c, 0, sizeof(c));
    c.err = jpeg_std_error(&e.pub);
    e.pub.error_exit = err_exit;
    e.pub.output_message = err_output;
    if (setjmp(e.jump)) {
        jpeg_destroy_decompress(&c);
        free(line);
        return -EIO;
    }
    jpeg_create_decompress(&c);
    jpeg_mem_src(&c, (unsigned char *)s->jpeg, (unsigned long)s->len);
    jpeg_read_header(&c, TRUE);
    c.scale_num = 1;
    c.scale_denom = (unsigned)denom;
    c.out_color_space = JCS_YCbCr;
    c.do_fancy_upsampling = FALSE;
    c.dct_method = JDCT_ISLOW;
    jpeg_start_decompress(&c);
    raw->width = (int)c.output_width & ~1;
    raw->height = (int)c.output_height;
    raw->stride = raw->width * 2;
    raw->packing = Q20_UYVY;
    raw->order = Q20_BAYER_RGGB;
    free(s->yuv);
    s->yuv = malloc((size_t)raw->stride * raw->height);
    line = malloc((size_t)c.output_width * 3);
    if (s->yuv == NULL || line == NULL) {
        jpeg_destroy_decompress(&c);
        free(line);
        return -ENOMEM;
    }
    while (c.output_scanline < c.output_height) {
        uint8_t *d = s->yuv + (size_t)raw->stride * c.output_scanline;
        const uint8_t *p = line;
        JSAMPROW row = line;
        int x;

        jpeg_read_scanlines(&c, &row, 1);
        for (x = 0; x < raw->width; x += 2, p += 6, d += 4) {
            d[0] = (uint8_t)((p[1] + p[4] + 1) >> 1);
            d[1] = p[0];
            d[2] = (uint8_t)((p[2] + p[5] + 1) >> 1);
            d[3] = p[3];
        }
    }
    raw->data = s->yuv;
    jpeg_finish_decompress(&c);
    jpeg_destroy_decompress(&c);
    free(line);
    return 0;
}
