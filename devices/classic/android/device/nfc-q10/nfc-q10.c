// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
//
// NFC HAL (nfc_nci.classic.so, loaded by android.hardware.nfc@1.0-impl) of the BlackBerry Q10.
// Its chip, an Inside Secure MicroRead (I2C 0x5E on GSBI8, reset TLMM 73, data-waiting TLMM 106),
// does not speak NCI: it speaks HCI (ETSI TS 102 622) over SHDLC in frames of <length> <payload>
// <xor of all before>.  This file answers Android's NCI 1.0 commands itself and turns discovery and
// data into the chip's reader commands.  The numbers of its pipes, commands and events are those of
// Linux's drivers/nfc/microread.
//
// Reading and writing tags only: no card emulation, no secure element, no peer to peer.  Pipes,
// session identity and registries, which the chip keeps, are never written.
#define _GNU_SOURCE  // pipe2
#include <errno.h>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <linux/i2c.h>
#include <poll.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include <hardware/hardware.h>
#include <hardware/nfc.h>

#define LOG_TAG "Q10NFC"
#include <log/log.h>

#define I2C_DEV "/dev/i2c-8"
#define ADDR 0x5e
#define GPIO "/sys/class/gpio/"
#define HCP_MAX 28  // message bytes in one frame, after the control and pipe bytes

enum { PIPE_B = 0x10, PIPE_T1 = 0x11, PIPE_A = 0x12, PIPE_T3 = 0x15, PIPE_A3 = 0x18 };
enum { CMD_GET = 0x02, CMD_XCHG = 0x10, CMD_SUBSCRIBE = 0x3f };
enum { EVT_STOP = 0x11, EVT_CARD = 0x3d, EVT_START_SOME = 0x3e };
enum { PROTO_T1T = 1, PROTO_T2T = 2, PROTO_T3T = 3, PROTO_ISODEP = 4 };

static nfc_stack_callback_t *s_event;
static nfc_stack_data_callback_t *s_data;

static int s_i2c = -1, s_irq = -1, s_wake[2] = { -1, -1 };
static pthread_t s_thread;
static int s_running, s_link;

// ---- frames --------------------------------------------------------------------------------------
static uint8_t s_ns, s_nr;  // the next frame we send, the next we expect
static uint8_t s_msg[1100];  // the chip's message being put together
static int s_msgn;
static uint8_t s_rsp[1100];
static int s_rspn = -1, s_rsppipe;
static uint8_t s_card[64], s_cardpipe;  // the last card-found event
static int s_cardn;

static int64_t now_ms(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static int put(const char *path, const char *v)
{
    int fd = open(path, O_WRONLY | O_CLOEXEC);
    if (fd < 0)
        return -1;
    ssize_t n = write(fd, v, strlen(v));
    close(fd);
    return n < 0 ? -1 : 0;
}

static int waiting(void)
{
    char c = '0';
    return pread(s_irq, &c, 1, 0) == 1 && c == '1';
}

// 1 when the chip has a frame, 0 at the timeout; with wake, 2 when the host wrote something.
static int wait_chip(int tmo, int wake)
{
    int64_t end = now_ms() + tmo;
    for (;;) {
        if (waiting())
            return 1;
        int left = (int)(end - now_ms());
        if (left <= 0)
            return 0;
        struct pollfd p[2] = { { s_irq, POLLPRI | POLLERR, 0 }, { s_wake[0], POLLIN, 0 } };
        poll(p, wake ? 2 : 1, left > 100 ? 100 : left);
        if (wake && (p[1].revents & POLLIN))
            return 2;
    }
}

static int i2c(int rd, uint8_t *b, int n)
{
    struct i2c_msg m = { .addr = ADDR, .flags = rd ? I2C_M_RD : 0, .len = (uint16_t)n, .buf = b };
    struct i2c_rdwr_ioctl_data d = { &m, 1 };
    return ioctl(s_i2c, I2C_RDWR, &d) < 0 ? -errno : 0;
}

static int frame_tx(const uint8_t *p, int n)
{
    uint8_t b[36], x;
    int rc = -EIO;
    if (n < 1 || n > 32)
        return -EINVAL;
    b[0] = x = (uint8_t)n;
    for (int i = 0; i < n; i++) {
        b[i + 1] = p[i];
        x ^= p[i];
    }
    b[n + 1] = x;
    for (int t = 0; t < 5; t++) {  // it does not acknowledge its address while it has a frame for us
        rc = i2c(0, b, n + 2);
        if (!rc)
            break;
        usleep(2000);
    }
    return rc;
}

static int frame_rx(uint8_t *p)
{
    uint8_t b[36], x = 0;
    int rc = i2c(1, b, 34);
    if (rc)
        return rc;
    if (b[0] < 1 || b[0] > 32)
        return -EBADMSG;
    for (int i = 0; i <= b[0]; i++)
        x ^= b[i];
    if (x != b[b[0] + 1])
        return -EBADMSG;
    memcpy(p, b + 1, b[0]);
    return b[0];
}

// One complete HCI message of the chip: b[0] is type << 6 | instruction.
static void message(uint8_t pipe, const uint8_t *b, int n)
{
    if ((b[0] >> 6) == 2) {
        memcpy(s_rsp, b, n);
        s_rspn = n;
        s_rsppipe = pipe;
    } else if ((b[0] >> 6) == 1) {
        if ((b[0] & 0x3f) == EVT_CARD && n - 1 <= (int)sizeof(s_card)) {
            memcpy(s_card, b + 1, n - 1);
            s_cardn = n - 1;
            s_cardpipe = pipe;
        }
        ALOGI("event 0x%02x on pipe 0x%02x, %d bytes", b[0] & 0x3f, pipe, n - 1);
    }
}

// Takes one frame. Returns the chip's N(R) when it acknowledges something, -1, or -EPIPE after a reset.
static int frame_in(void)
{
    uint8_t p[36], rr;
    int n = frame_rx(p), ack = -1;
    if (n < 0)
        return -1;
    if ((p[0] & 0xc0) == 0x80 && n >= 2) {
        ack = p[0] & 7;
        int fresh = ((p[0] >> 3) & 7) == s_nr;
        if (fresh)
            s_nr = (s_nr + 1) & 7;
        rr = 0xc0 | s_nr;
        frame_tx(&rr, 1);
        if (!fresh)
            return ack;
        if (s_msgn + n - 2 > (int)sizeof(s_msg))
            s_msgn = 0;
        memcpy(s_msg + s_msgn, p + 2, n - 2);
        s_msgn += n - 2;
        if (p[1] & 0x80) {
            if (s_msgn > 0)
                message(p[1] & 0x7f, s_msg, s_msgn);
            s_msgn = 0;
        }
    } else if ((p[0] & 0xe0) == 0xc0) {
        ack = p[0] & 7;
    } else if (p[0] == 0xf9) {
        ALOGE("the chip restarted the link");
        s_link = 0;
        return -EPIPE;
    }
    return ack;
}

static int frame_i(const uint8_t *hcp, int n)
{
    uint8_t f[36];
    for (int t = 0; t < 4; t++) {
        f[0] = 0x80 | s_ns << 3 | s_nr;
        memcpy(f + 1, hcp, n);
        if (frame_tx(f, n + 1))
            continue;
        int64_t end = now_ms() + 200;
        while (now_ms() < end) {
            if (wait_chip((int)(end - now_ms()), 0) != 1)
                break;
            int a = frame_in();
            if (a == -EPIPE)
                return -EPIPE;
            if (a == ((s_ns + 1) & 7)) {
                s_ns = (uint8_t)a;
                return 0;
            }
        }
    }
    return -ETIMEDOUT;
}

static int hci_send(uint8_t pipe, uint8_t head, const uint8_t *d, int n)
{
    uint8_t h[HCP_MAX + 2];
    int first = 1, off = 0, rc;
    if (!s_link)
        return -ENOLINK;
    do {
        int k = 1;
        if (first)
            h[k++] = head;
        while (k < HCP_MAX + 1 && off < n)
            h[k++] = d[off++];
        first = 0;
        h[0] = pipe | (off == n ? 0x80 : 0);
        rc = frame_i(h, k);
        if (rc)
            return rc;
    } while (off < n);
    return 0;
}

static int hci_event(uint8_t pipe, uint8_t e, const uint8_t *d, int n) { return hci_send(pipe, 0x40 | e, d, n); }

// The answer's bytes after its code in *out; their number, or -errno.
static int hci_cmd(uint8_t pipe, uint8_t c, const uint8_t *d, int n, const uint8_t **out, int tmo)
{
    s_rspn = -1;
    int rc = hci_send(pipe, c, d, n);
    if (rc)
        return rc;
    int64_t end = now_ms() + tmo;
    while (s_rspn < 0 || s_rsppipe != pipe) {
        int left = (int)(end - now_ms());
        if (left <= 0)
            return -ETIMEDOUT;
        if (wait_chip(left, 0) == 1 && frame_in() == -EPIPE)
            return -EPIPE;
    }
    if ((s_rsp[0] & 0x3f) != 0)
        return -EIO;
    if (out)
        *out = s_rsp + 1;
    return s_rspn - 1;
}

static int link_up(void)
{
    uint8_t p[36], ua = 0xe6;
    s_link = 0;
    s_ns = s_nr = 0;
    s_msgn = s_cardn = 0;
    if (put(GPIO "gpio73/direction", "high"))
        return -errno;
    usleep(1500);
    put(GPIO "gpio73/value", "0");
    int64_t end = now_ms() + 3000;
    while (now_ms() < end) {
        if (wait_chip(1000, 0) != 1)
            continue;
        int n = frame_rx(p);
        if (n > 0 && p[0] == 0xf9) {
            if (frame_tx(&ua, 1))
                continue;
            usleep(5000);
            s_link = 1;
            int rc = hci_cmd(PIPE_A, CMD_SUBSCRIBE, (const uint8_t *)"\x03", 1, NULL, 1000);
            if (rc >= 0) rc = hci_cmd(PIPE_A3, CMD_SUBSCRIBE, NULL, 0, NULL, 1000);
            if (rc >= 0) rc = hci_cmd(PIPE_B, CMD_SUBSCRIBE, (const uint8_t *)"\x00\x03\x00", 3, NULL, 1000);
            if (rc >= 0) rc = hci_cmd(PIPE_T1, CMD_SUBSCRIBE, NULL, 0, NULL, 1000);
            if (rc >= 0) rc = hci_cmd(PIPE_T3, CMD_SUBSCRIBE, (const uint8_t *)"\xff\xff\x00\x00", 4, NULL, 1000);
            ALOGI("link up, reader gates: %d", rc);
            return rc < 0 ? rc : 0;
        }
    }
    return -ETIMEDOUT;
}

// ---- NCI -----------------------------------------------------------------------------------------
enum { ST_IDLE, ST_DISCOVERY, ST_ACTIVE, ST_SLEEP };
static int s_state;
static uint8_t s_poll[2];  // the chip's search mask
static uint8_t s_proto, s_pipe, s_act[96];  // the active tag and its notification
static int s_actn;
static uint8_t s_out[2048];  // a host message in segments
static int s_outn;

static void nci(const uint8_t *b, int n)
{
    if (s_data)
        s_data((uint16_t)n, (uint8_t *)b);
}

static void nci3(uint8_t a, uint8_t b, uint8_t n, uint8_t x, uint8_t y, uint8_t z)
{
    uint8_t m[6] = { a, b, n, x, y, z };
    nci(m, 3 + n);
}

static void search(int on)
{
    int rc = hci_event(PIPE_A, EVT_STOP, NULL, 0);
    s_cardn = 0;
    if (!rc && on && (s_poll[0] || s_poll[1]))
        rc = hci_event(PIPE_A, EVT_START_SOME, s_poll, 2);
    if (rc)
        ALOGE("search %d: %d", on, rc);
}

// One exchange with the tag: its answer without the chip's trailing RF status, or -errno.
static int tag(const uint8_t *d, int n, const uint8_t **out)
{
    static uint8_t b[2060];
    int k = 0;
    if (n > (int)sizeof(b) - 3)
        return -EMSGSIZE;
    b[k++] = s_pipe == PIPE_T1 ? 0x1b : s_pipe == PIPE_T3 ? 0xdb : 0xcb;  // the frame's CRC and parity
    memcpy(b + k, d, n);
    k += n;
    if (s_pipe == PIPE_T1) {  // CRC_B, which the chip leaves to us
        uint16_t c = 0xffff;
        for (int i = 0; i < n; i++) {
            c ^= d[i];
            for (int j = 0; j < 8; j++)
                c = c & 1 ? c >> 1 ^ 0x8408 : c >> 1;
        }
        c = ~c;
        b[k++] = (uint8_t)c;
        b[k++] = (uint8_t)(c >> 8);
    }
    int rc = hci_cmd(s_pipe, CMD_XCHG, b, k, out, 5000);
    if (rc < 1)
        return rc < 0 ? rc : -EPROTO;
    if ((*out)[rc - 1])
        return -EIO;
    return rc - 1;
}

static int present(void)
{
    const uint8_t *r;
    int rc;
    if (s_proto == PROTO_ISODEP)
        rc = tag((const uint8_t *)"\x00\xb0\x00\x00\x01", 5, &r);  // READ BINARY: any answer will do
    else if (s_proto == PROTO_T2T)
        rc = tag((const uint8_t *)"\x30\x00", 2, &r);
    else
        return 1;
    return rc >= 0;
}

static void activate(void)
{
    const uint8_t *c = s_card, *r;
    int cn = s_cardn, k = 3, lenat, n;
    uint8_t *m = s_act, tech, intf = 1;

    s_cardn = 0;
    s_pipe = s_cardpipe;
    switch (s_pipe) {
    case PIPE_A:
    case PIPE_A3:
        if (cn < 4 || c[3] > 10 || 4 + c[3] > cn)
            goto bad;
        tech = 0;
        s_proto = (c[2] & 0x20) && s_pipe == PIPE_A ? PROTO_ISODEP : PROTO_T2T;
        break;
    case PIPE_B:
        if (cn < 4)
            goto bad;
        tech = 1;
        s_proto = PROTO_ISODEP;
        break;
    case PIPE_T1:
        if (cn < 8)
            goto bad;
        tech = 0;
        s_proto = PROTO_T1T;
        break;
    case PIPE_T3:
        if (cn < 8)
            goto bad;
        tech = 2;
        s_proto = PROTO_T3T;
        break;
    default:
        goto bad;
    }
    if (s_proto == PROTO_ISODEP)
        intf = 2;
    m[0] = 0x61;
    m[1] = 0x05;
    m[k++] = 1;  // discovery ID
    m[k++] = intf;
    m[k++] = s_proto;
    m[k++] = tech;
    m[k++] = 0xff;  // bytes in one data packet
    m[k++] = 1;  // credits
    lenat = k++;
    if (s_proto == PROTO_T1T) {
        m[k++] = c[0]; m[k++] = c[1];
        m[k++] = 4;
        memcpy(m + k, c + 4, 4); k += 4;
        m[k++] = 0;
    } else if (tech == 0) {
        m[k++] = c[0]; m[k++] = c[1];
        m[k++] = c[3];
        memcpy(m + k, c + 4, c[3]); k += c[3];
        m[k++] = 1; m[k++] = c[2];
    } else if (tech == 1) {
        m[k++] = 11;  // SENSB_RES from its second byte: PUPI, application data, protocol info
        memset(m + k, 0, 11);
        memcpy(m + k, c, cn < 11 ? cn : 11); k += 11;
    } else {
        m[k++] = 1;  // 212 kbit/s
        m[k++] = 16;  // NFCID2, PMm
        memset(m + k, 0xff, 16);
        memcpy(m + k, c, cn < 16 ? cn : 16); k += 16;
    }
    m[lenat] = (uint8_t)(k - lenat - 1);
    m[k++] = tech;
    m[k++] = 0;
    m[k++] = 0;
    lenat = k++;
    if (s_proto == PROTO_ISODEP && tech == 0) {
        // The chip keeps the ATS to itself but gives its historical bytes (register 5).
        n = hci_cmd(PIPE_A, CMD_GET, (const uint8_t *)"\x05", 1, &r, 1000);
        if (n < 0 || n > 15)
            n = 0;
        m[k++] = (uint8_t)(4 + n);
        m[k++] = 0x70 | 8;  // TA, TB and TC follow; frames of 256 bytes
        m[k++] = 0x00;
        m[k++] = 0x80;
        m[k++] = 0x02;
        if (n) {
            memcpy(m + k, r, n);
            k += n;
        }
    } else if (s_proto == PROTO_ISODEP) {
        m[k++] = 1;
        m[k++] = 0;  // ATTRIB_RES: no higher layer answer
    }
    m[lenat] = (uint8_t)(k - lenat - 1);
    m[2] = (uint8_t)(k - 3);
    s_actn = k;
    s_state = ST_ACTIVE;
    s_outn = 0;
    ALOGI("tag: pipe 0x%02x, protocol %d", s_pipe, s_proto);
    nci(s_act, s_actn);
    return;
bad:
    ALOGE("card found on pipe 0x%02x not understood (%d bytes)", s_pipe, cn);
    search(1);
}

static void host_data(const uint8_t *b, int n)
{
    static const uint8_t credit[6] = { 0x60, 0x06, 0x03, 0x01, 0x00, 0x01 };
    const uint8_t *r = NULL;
    int rc;

    if (s_outn + n - 3 > (int)sizeof(s_out))
        s_outn = 0;
    memcpy(s_out + s_outn, b + 3, n - 3);
    s_outn += n - 3;
    nci(credit, 6);
    if (b[0] & 0x10)
        return;  // more segments follow
    n = s_outn;
    s_outn = 0;
    if (s_state != ST_ACTIVE)
        return;
    if (s_proto == PROTO_ISODEP && n == 0)
        rc = present() ? 0 : -EIO;  // Android's presence check: an empty I-block
    else
        rc = tag(s_out, n, &r);
    if (rc < 0) {
        ALOGI("exchange of %d bytes: %d", n, rc);
        if (s_proto == PROTO_ISODEP)
            nci3(0x60, 0x08, 2, 0xb2, 0x00, 0);  // interface error: RF timeout
        return;  // for the others the stack's own timer runs out
    }
    int off = 0, total = rc + (s_proto == PROTO_ISODEP ? 0 : 1);  // frame interface: a status byte (0) at the end
    do {
        uint8_t o[258];
        int k = total - off > 255 ? 255 : total - off;
        o[0] = off + k < total ? 0x10 : 0x00;
        o[1] = 0;
        o[2] = (uint8_t)k;
        for (int i = 0; i < k; i++)
            o[3 + i] = off + i < rc ? r[off + i] : 0;
        nci(o, 3 + k);
        off += k;
    } while (off < total);
}

static void host_command(const uint8_t *b, int n)
{
    uint8_t gid = b[0] & 0x0f, oid = b[1];
    switch (gid << 8 | oid) {
    case 0x000:  // CORE_RESET: NCI 1.0, configuration reset
        if (s_state != ST_IDLE)
            search(0);
        s_state = ST_IDLE;
        nci3(0x40, 0x00, 3, 0x00, 0x10, 0x01);
        break;
    case 0x001: {  // CORE_INIT: frame and ISO-DEP interfaces, no other connections, no routing
        static const uint8_t r[] = { 0x40, 0x01, 0x13, 0x00, 0x00, 0x00, 0x00, 0x00, 0x02, 0x01, 0x02,
                                     0x00, 0x00, 0x00, 0xff, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
        nci(r, sizeof(r));
        break;
    }
    case 0x002:
    case 0x003:
        nci3(0x40, oid, 2, 0, 0, 0);
        break;
    case 0x100:
    case 0x101:
        nci3(0x41, oid, 1, 0, 0, 0);
        break;
    case 0x103:  // RF_DISCOVER: number, then (technology and mode, frequency)
        s_poll[0] = s_poll[1] = 0;
        for (int i = 0; n > 3 && i < b[3] && 5 + 2 * i <= n - 1; i++) {
            if (b[4 + 2 * i] == 0) { s_poll[0] |= 0x04 | 0x02; s_poll[1] |= 0x01; }
            if (b[4 + 2 * i] == 1) s_poll[0] |= 0x01;
            if (b[4 + 2 * i] == 2) s_poll[0] |= 0x20;
        }
        search(1);
        s_state = ST_DISCOVERY;
        nci3(0x41, 0x03, 1, 0, 0, 0);
        break;
    case 0x104:  // RF_DISCOVER_SELECT: the tag put to "sleep" below
        nci3(0x41, 0x04, 1, s_state == ST_SLEEP ? 0 : 1, 0, 0);
        if (s_state != ST_SLEEP)
            break;
        if (present()) {
            s_state = ST_ACTIVE;
            nci(s_act, s_actn);
        } else {
            nci3(0x60, 0x07, 1, 0xa1, 0, 0);  // target activation failed
        }
        break;
    case 0x106: {  // RF_DEACTIVATE: 0 idle, 1 and 2 sleep, 3 discovery
        uint8_t type = n > 3 ? b[3] : 0;
        int was = s_state;
        nci3(0x41, 0x06, 1, 0, 0, 0);
        if ((type == 1 || type == 2) && (was == ST_ACTIVE || was == ST_SLEEP)) {
            s_state = ST_SLEEP;  // the chip has no such state: the tag stays selected
        } else {
            search(type == 3);
            s_state = type == 3 ? ST_DISCOVERY : ST_IDLE;
        }
        if (was == ST_ACTIVE || (was == ST_SLEEP && type == 3))
            nci3(0x61, 0x06, 2, type, 0, 0);
        break;
    }
    case 0x200:  // NFCEE_DISCOVER: none
        nci3(0x42, 0x00, 2, 0, 0, 0);
        break;
    default:
        nci3(0x40 | gid, oid, 1, 0x05, 0, 0);  // unknown command
    }
}

// ---- the thread that owns the chip ---------------------------------------------------------------
static pthread_mutex_t s_qmu = PTHREAD_MUTEX_INITIALIZER;
static struct pkt { struct pkt *next; int n; uint8_t b[]; } *s_q, **s_qt = &s_q;

static struct pkt *take(void)
{
    pthread_mutex_lock(&s_qmu);
    struct pkt *p = s_q;
    if (p && !(s_q = p->next))
        s_qt = &s_q;
    pthread_mutex_unlock(&s_qmu);
    return p;
}

static void *worker(void *arg)
{
    int rc = -1;
    (void)arg;
    for (int t = 0; t < 3 && rc; t++)
        rc = link_up();
    if (rc)
        ALOGE("the chip does not answer: %d", rc);
    s_event(HAL_NFC_OPEN_CPLT_EVT, rc ? HAL_NFC_STATUS_FAILED : HAL_NFC_STATUS_OK);
    while (s_running) {
        char junk[16];
        int w = wait_chip(2000, 1);
        if (w == 1 && s_link)
            frame_in();
        else if (w == 2 && read(s_wake[0], junk, sizeof(junk)) < 0)
            usleep(1000);
        for (struct pkt *p; s_running && (p = take());) {
            if ((p->b[0] & 0xe0) == 0x20)
                host_command(p->b, p->n);
            else if ((p->b[0] & 0xe0) == 0x00)
                host_data(p->b, p->n);
            free(p);
        }
        if (!s_link && s_running && !rc) {  // it restarted by itself
            rc = link_up();
            if (s_state == ST_ACTIVE || s_state == ST_SLEEP)
                nci3(0x61, 0x06, 2, 3, 2, 0);  // deactivated to discovery: link loss
            if (!rc && s_state != ST_IDLE) {
                s_state = ST_DISCOVERY;
                search(1);
            }
        }
        if (s_cardn && s_state == ST_DISCOVERY)
            activate();
    }
    if (s_link)
        search(0);
    for (struct pkt *p; (p = take());)
        free(p);
    return NULL;
}

static void shut(void)
{
    if (s_i2c >= 0)
        close(s_i2c);
    if (s_irq >= 0)
        close(s_irq);
    if (s_wake[0] >= 0) {
        close(s_wake[0]);
        close(s_wake[1]);
    }
    s_i2c = s_irq = s_wake[0] = s_wake[1] = -1;
}

static int q_open(const struct nfc_nci_device *d, nfc_stack_callback_t *ev, nfc_stack_data_callback_t *data)
{
    (void)d;
    if (s_running)
        return -EBUSY;
    s_event = ev;
    s_data = data;
    s_state = ST_IDLE;
    put(GPIO "export", "73");
    put(GPIO "export", "106");
    put(GPIO "gpio106/edge", "rising");
    s_i2c = open(I2C_DEV, O_RDWR | O_CLOEXEC);
    s_irq = open(GPIO "gpio106/value", O_RDONLY | O_CLOEXEC);
    if (s_i2c < 0 || s_irq < 0 || pipe2(s_wake, O_CLOEXEC | O_NONBLOCK)) {
        ALOGE("open: i2c %d, irq %d (%s)", s_i2c, s_irq, strerror(errno));
        shut();
        return -ENODEV;
    }
    s_running = 1;
    if (pthread_create(&s_thread, NULL, worker, NULL)) {
        s_running = 0;
        shut();
        return -EAGAIN;
    }
    return 0;
}

static int q_write(const struct nfc_nci_device *d, uint16_t n, const uint8_t *b)
{
    (void)d;
    if (!s_running || n < 3)
        return 0;
    struct pkt *p = malloc(sizeof(*p) + n);
    if (!p)
        return 0;
    p->next = NULL;
    p->n = n;
    memcpy(p->b, b, n);
    pthread_mutex_lock(&s_qmu);
    *s_qt = p;
    s_qt = &p->next;
    pthread_mutex_unlock(&s_qmu);
    if (write(s_wake[1], "x", 1) < 0) {
        // the pipe is full: the thread is awake already
    }
    return n;
}

static int q_core_initialized(const struct nfc_nci_device *d, uint8_t *p)
{
    (void)d;
    (void)p;
    s_event(HAL_NFC_POST_INIT_CPLT_EVT, HAL_NFC_STATUS_OK);
    return 0;
}

static int q_pre_discover(const struct nfc_nci_device *d) { (void)d; return 1; }
static int q_control_granted(const struct nfc_nci_device *d) { (void)d; return 0; }

static int q_close(const struct nfc_nci_device *d)
{
    (void)d;
    if (!s_running)
        return 0;
    s_running = 0;
    if (write(s_wake[1], "x", 1) < 0) {
        // as above
    }
    pthread_join(s_thread, NULL);
    shut();
    s_event(HAL_NFC_CLOSE_CPLT_EVT, HAL_NFC_STATUS_OK);
    return 0;
}

static int q_power_cycle(const struct nfc_nci_device *d)
{
    nfc_stack_callback_t *ev = s_event;
    q_close(d);
    return q_open(d, ev, s_data);
}

static int dev_close(struct hw_device_t *d)
{
    free(d);
    return 0;
}

static int dev_open(const struct hw_module_t *mod, const char *name, struct hw_device_t **out)
{
    if (strcmp(name, NFC_NCI_CONTROLLER))
        return -EINVAL;
    nfc_nci_device_t *d = calloc(1, sizeof(*d));
    if (!d)
        return -ENOMEM;
    d->common.tag = HARDWARE_DEVICE_TAG;
    d->common.version = 0x00010000;
    d->common.module = (struct hw_module_t *)mod;
    d->common.close = dev_close;
    d->open = q_open;
    d->write = q_write;
    d->core_initialized = q_core_initialized;
    d->pre_discover = q_pre_discover;
    d->close = q_close;
    d->control_granted = q_control_granted;
    d->power_cycle = q_power_cycle;
    *out = &d->common;
    return 0;
}

static struct hw_module_methods_t s_methods = { .open = dev_open };

struct nfc_nci_module_t HAL_MODULE_INFO_SYM = {
    .common = {
        .tag = HARDWARE_MODULE_TAG, .module_api_version = 0x0100, .hal_api_version = 0,
        .id = NFC_NCI_HARDWARE_MODULE_ID, .name = "BlackBerry Q10 NFC (MicroRead)",
        .author = "The bb2droid Authors", .methods = &s_methods,
    },
};
