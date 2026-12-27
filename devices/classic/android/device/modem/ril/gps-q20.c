// SPDX-License-Identifier: Apache-2.0
// Copyright The bb2droid Authors
//
// GPS HAL (gps.classic.so, loaded by android.hardware.gnss@1.0-impl) of the BlackBerry Q10: the
// modem's location engine through its QMI LOC service, on a QMUX channel of its own
// (/dev/smdcntl2; the RIL has smdcntl0, mobile data smdcntl0 and 1).
//
//   - Three requests only, the ones the kernel lets through with q20_modem_allow=loc: register
//     events, start, stop.  No setting of the modem is read or changed, no aiding data is
//     injected or deleted, so a first fix under open sky takes minutes, as without a network.
//   - The device is opened at a start and closed at the stop.  While persist.vendor.q10.modem is
//     not "on" a start fails and the modem is left alone.
//   - The log carries no position.
#include "qmi.h"

#include <errno.h>
#include <hardware/gps.h>
#include <hardware/hardware.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <sys/system_properties.h>

#define LOG_TAG "Q20GPS"
#include <log/log.h>

#ifndef DEV  // the test gives a simulated modem
#define DEV "/dev/smdcntl2"
#define SWITCH "persist.vendor.q10.modem"
#endif
#define SVC_LOC 0x10
#define LOC_REG_EVENTS 0x0021
#define LOC_START 0x0022
#define LOC_STOP 0x0023
#define LOC_IND_POSITION 0x0024
#define LOC_IND_SV 0x0025
#define LOC_IND_NMEA 0x0026
#define LOC_IND_ENGINE 0x002B
#define SESSION 1
#define MAX_USED 32

static GpsCallbacks s_cb;
static pthread_mutex_t s_mu = PTHREAD_MUTEX_INITIALIZER;
static int s_client = -1, s_running;
static uint32_t s_interval = 1000;
static int s_single;
static pthread_mutex_t s_used_mu = PTHREAD_MUTEX_INITIALIZER;
static uint16_t s_used[MAX_USED];
static int s_nused;
static unsigned s_npos, s_nsv;

static int get(const struct qmi_msg *m, uint8_t t, void *v, size_t n)
{
    uint16_t l;
    const uint8_t *p = qmi_tlv(m, t, &l);
    if (!p || l < n)
        return 0;
    memcpy(v, p, n);
    return 1;
}

static void status(GpsStatusValue v)
{
    GpsStatus st = { .size = sizeof(st), .status = v };
    if (s_cb.status_cb)
        s_cb.status_cb(&st);
}

static void position(const struct qmi_msg *m)
{
    GpsLocation g;
    uint32_t st = 0xffffffff;
    uint64_t utc;
    double lat, lon;
    float f, f2;
    uint16_t l;
    const uint8_t *u = qmi_tlv(m, 0x2C, &l);

    if (u && l >= 1) {
        pthread_mutex_lock(&s_used_mu);
        s_nused = 0;
        for (int i = 0; i < u[0] && 1 + 2 * (i + 1) <= l && s_nused < MAX_USED; i++)
            s_used[s_nused++] = qmi_le16(u + 1 + 2 * i);
        pthread_mutex_unlock(&s_used_mu);
    }
    get(m, 0x01, &st, 4);
    if (st > 1)  // 0 success, 1 in progress (an intermediate report)
        return;
    if (!get(m, 0x10, &lat, 8) || !get(m, 0x11, &lon, 8) || !(lat >= -90 && lat <= 90) ||
        !(lon >= -180 && lon <= 180))
        return;
    memset(&g, 0, sizeof(g));
    g.size = sizeof(g);
    g.latitude = lat;
    g.longitude = lon;
    g.flags = GPS_LOCATION_HAS_LAT_LONG;
    if (get(m, 0x12, &f, 4) || (get(m, 0x14, &f, 4) && f > 0)) {
        g.accuracy = f;
        g.flags |= GPS_LOCATION_HAS_ACCURACY;
    }
    if (st == 1 && (!(g.flags & GPS_LOCATION_HAS_ACCURACY) || g.accuracy > 500))
        return;  // the engine's first guess, not a fix
    if (get(m, 0x1A, &f, 4)) {
        g.altitude = f;
        g.flags |= GPS_LOCATION_HAS_ALTITUDE;
    }
    if (get(m, 0x18, &f, 4)) {
        g.speed = f;
        g.flags |= GPS_LOCATION_HAS_SPEED;
        if (get(m, 0x20, &f2, 4) && f > 0) {
            g.bearing = f2;
            g.flags |= GPS_LOCATION_HAS_BEARING;
        }
    }
    if (get(m, 0x25, &utc, 8))
        g.timestamp = (GpsUtcTime)utc;
    if (!s_npos++)
        ALOGI("first position (status %u)", st);
    if (s_cb.location_cb)
        s_cb.location_cb(&g);
}

static void satellites(const struct qmi_msg *m)
{
    static GnssSvStatus o;  // the reader thread only
    uint16_t l;
    const uint8_t *p = qmi_tlv(m, 0x10, &l);

    memset(&o, 0, sizeof(o));
    o.size = sizeof(o);
    for (int i = 0; p && l >= 1 && i < p[0] && 1 + 28 * (i + 1) <= l && o.num_svs < GNSS_MAX_SVS; i++) {
        const uint8_t *e = p + 1 + 28 * i;
        uint32_t sys = qmi_le32(e + 4), track = qmi_le32(e + 11);
        uint16_t id = qmi_le16(e + 8);
        GnssSvInfo *v = &o.gnss_sv_list[o.num_svs];

        if (track == 1)  // idle: not searched for
            continue;
        v->size = sizeof(*v);
        v->svid = (int16_t)id;
        switch (sys) {
        case 1: v->constellation = GNSS_CONSTELLATION_GPS; break;
        case 2: v->constellation = GNSS_CONSTELLATION_GALILEO; if (id > 300) v->svid = id - 300; break;
        case 3: v->constellation = GNSS_CONSTELLATION_SBAS; if (id < 120) v->svid = id + 87; break;
        case 4: v->constellation = GNSS_CONSTELLATION_BEIDOU; if (id > 200) v->svid = id - 200; break;
        case 5: v->constellation = GNSS_CONSTELLATION_GLONASS; if (id > 64) v->svid = id - 64; break;
        default: continue;
        }
        v->flags = GNSS_SV_FLAGS_NONE;
        if (e[15] & 1)
            v->flags |= GNSS_SV_FLAGS_HAS_EPHEMERIS_DATA;
        if (e[15] & 2)
            v->flags |= GNSS_SV_FLAGS_HAS_ALMANAC_DATA;
        memcpy(&v->elevation, e + 16, 4);
        memcpy(&v->azimuth, e + 20, 4);
        memcpy(&v->c_n0_dbhz, e + 24, 4);
        if (track != 3)
            v->c_n0_dbhz = 0;
        pthread_mutex_lock(&s_used_mu);
        for (int k = 0; k < s_nused; k++)
            if (s_used[k] == id)
                v->flags |= GNSS_SV_FLAGS_USED_IN_FIX;
        pthread_mutex_unlock(&s_used_mu);
        o.num_svs++;
    }
    if (!s_nsv++)
        ALOGI("first satellite report: %d listed", o.num_svs);
    if (s_cb.gnss_sv_status_cb)
        s_cb.gnss_sv_status_cb(&o);
}

static void indication(const struct qmi_msg *m, void *arg)
{
    if (m->svc != SVC_LOC)
        return;
    switch (m->msg) {
    case LOC_IND_POSITION: position(m); break;
    case LOC_IND_SV: satellites(m); break;
    case LOC_IND_NMEA: {
        uint16_t l;
        const uint8_t *p = qmi_tlv(m, 0x01, &l);
        char b[256];
        struct timespec t;
        if (!p || !l || l >= sizeof(b) || !s_cb.nmea_cb)
            break;
        memcpy(b, p, l);
        b[l] = 0;
        clock_gettime(CLOCK_REALTIME, &t);
        s_cb.nmea_cb((GpsUtcTime)t.tv_sec * 1000 + t.tv_nsec / 1000000, b, (int)strlen(b));
        break;
    }
    case LOC_IND_ENGINE: {
        uint32_t v = 0;
        if (get(m, 0x01, &v, 4))
            status(v == 1 ? GPS_STATUS_ENGINE_ON : GPS_STATUS_ENGINE_OFF);
        break;
    }
    }
}

static int ask(uint16_t msg, const uint8_t *t, size_t n)
{
    struct qmi_msg m;
    int err = 0, rc = qmi_request(SVC_LOC, (uint8_t)s_client, msg, t, n, &m, &err, 5000);
    if (rc || err)
        ALOGE("request 0x%04x: %d, QMI error %d", msg, rc, err);
    return rc ? rc : err ? -EIO : 0;
}

static void shut(void)
{
    if (s_client > 0)
        qmi_release_client(SVC_LOC, (uint8_t)s_client);
    s_client = -1;
    qmi_close();
}

static int gps_init(GpsCallbacks *cb)
{
    GnssSystemInfo info = { .size = sizeof(info), .year_of_hw = 2013 };
    s_cb = *cb;
    if (s_cb.set_capabilities_cb)
        s_cb.set_capabilities_cb(GPS_CAPABILITY_SCHEDULING | GPS_CAPABILITY_SINGLE_SHOT);
    if (s_cb.set_system_info_cb)
        s_cb.set_system_info_cb(&info);
    return 0;
}

static int gps_start(void)
{
    char on[PROP_VALUE_MAX] = "";
    uint8_t t[64], id = SESSION;
    uint64_t mask = 0x1 | 0x2 | 0x4 | 0x80;  // position, satellites, NMEA, engine state
    uint32_t v;
    size_t n = 0;
    int rc;

    __system_property_get(SWITCH, on);
    if (strcmp(on, "on")) {
        ALOGI("start refused: persist.vendor.q10.modem is not on");
        return -1;
    }
    pthread_mutex_lock(&s_mu);
    if (s_running) {
        pthread_mutex_unlock(&s_mu);
        return 0;
    }
    s_npos = s_nsv = 0;
    rc = qmi_open(DEV, indication, NULL);
    if (rc) {
        ALOGE("%s: %d", DEV, rc);
        goto out;
    }
    s_client = qmi_get_client(SVC_LOC);
    if (s_client < 0) {
        rc = s_client;
        ALOGE("no location client: %d", rc);
        goto fail;
    }
    qmi_put_tlv(t, sizeof(t), &n, 0x01, &mask, 8);
    rc = ask(LOC_REG_EVENTS, t, n);
    if (rc)
        goto fail;
    n = 0;
    qmi_put_tlv(t, sizeof(t), &n, 0x01, &id, 1);
    v = s_single ? 2 : 1;  // recurrence: periodic, single
    qmi_put_tlv(t, sizeof(t), &n, 0x10, &v, 4);
    v = 3;  // accuracy: high
    qmi_put_tlv(t, sizeof(t), &n, 0x11, &v, 4);
    v = 1;  // intermediate reports: on
    qmi_put_tlv(t, sizeof(t), &n, 0x12, &v, 4);
    v = s_interval;
    qmi_put_tlv(t, sizeof(t), &n, 0x13, &v, 4);
    rc = ask(LOC_START, t, n);
    if (rc)
        goto fail;
    s_running = 1;
    ALOGI("started, every %u ms", s_interval);
    pthread_mutex_unlock(&s_mu);
    status(GPS_STATUS_SESSION_BEGIN);
    return 0;
fail:
    shut();
out:
    pthread_mutex_unlock(&s_mu);
    return -1;
}

static int gps_stop(void)
{
    uint8_t t[8], id = SESSION;
    size_t n = 0;

    pthread_mutex_lock(&s_mu);
    if (!s_running) {
        pthread_mutex_unlock(&s_mu);
        return 0;
    }
    qmi_put_tlv(t, sizeof(t), &n, 0x01, &id, 1);
    ask(LOC_STOP, t, n);
    shut();
    s_running = 0;
    ALOGI("stopped: %u positions, %u satellite reports", s_npos, s_nsv);
    pthread_mutex_unlock(&s_mu);
    status(GPS_STATUS_SESSION_END);
    return 0;
}

static void gps_cleanup(void) { gps_stop(); }
static int gps_inject_time(GpsUtcTime t, int64_t r, int u) { return 0; }
static int gps_inject_location(double a, double b, float c) { return 0; }
static void gps_delete(GpsAidingData f) { }

static int gps_mode(GpsPositionMode mode, GpsPositionRecurrence rec, uint32_t interval, uint32_t acc,
                    uint32_t time)
{
    pthread_mutex_lock(&s_mu);
    s_single = rec == GPS_POSITION_RECURRENCE_SINGLE;
    s_interval = interval < 1000 ? 1000 : interval;
    pthread_mutex_unlock(&s_mu);
    return 0;
}

static const void *gps_ext(const char *name) { return NULL; }

static const GpsInterface s_if = {
    .size = sizeof(GpsInterface), .init = gps_init, .start = gps_start, .stop = gps_stop,
    .cleanup = gps_cleanup, .inject_time = gps_inject_time, .inject_location = gps_inject_location,
    .delete_aiding_data = gps_delete, .set_position_mode = gps_mode, .get_extension = gps_ext,
};

static const GpsInterface *get_if(struct gps_device_t *d) { return &s_if; }

static int dev_close(struct hw_device_t *d)
{
    free(d);
    return 0;
}

static int dev_open(const struct hw_module_t *mod, const char *name, struct hw_device_t **out)
{
    struct gps_device_t *d = calloc(1, sizeof(*d));
    if (!d)
        return -ENOMEM;
    d->common.tag = HARDWARE_DEVICE_TAG;
    d->common.module = (struct hw_module_t *)mod;
    d->common.close = dev_close;
    d->get_gps_interface = get_if;
    *out = &d->common;
    return 0;
}

static struct hw_module_methods_t s_methods = { .open = dev_open };

struct hw_module_t HAL_MODULE_INFO_SYM = {
    .tag = HARDWARE_MODULE_TAG, .version_major = 1, .version_minor = 0,
    .id = GPS_HARDWARE_MODULE_ID, .name = "BlackBerry Q10 GPS (QMI LOC)", .author = "The bb2droid Authors",
    .methods = &s_methods,
};
