// SPDX-License-Identifier: GPL-2.0-only
/* Copyright The bb2droid Authors */
/* Copyright 2026 boartat (Q10 port) */
/*
 * BlackBerry Q10: camera capture (loadable).  YUV 4:2:2 frames of the Samsung
 * M9MO camera processor (both cameras) into memory, as V4L2 capture nodes and
 * a one-frame test node.  Made from the Classic's board-q20-camera-capture.c:
 * the receiver (clocks, CSIPHY0, CSID0, ISPIF PIX0, VFE CAMIF raw output,
 * write master 0, contiguous memory, V4L2) is that file's; the sensor side is
 * the M9MO's monitor (preview) mode with BB10's commands, in BB10's order.
 *
 * What BB10 uses (its CameraSensorRIMProxy library, measured clocks): CSI port
 * 0, 4 lanes, 266 MHz per lane, data type 0x1E (YUV 4:2:2 8 bit), CSI and
 * CSIPHY timer 177.78 MHz from PLL2, VFE from PLL2.
 *
 * Power and commands: q10_m9mo.ko.  Nothing stored in the chip is written.
 */
#include <linux/kernel.h>
#include <linux/init.h>
#include <linux/module.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/err.h>
#include <linux/interrupt.h>
#include <linux/irq.h>
#include <linux/string.h>
#include <linux/slab.h>
#include <linux/mutex.h>
#include <linux/ratelimit.h>
#include <linux/poll.h>
#include <linux/gcd.h>
#include <linux/spinlock.h>
#include <linux/workqueue.h>
#include <linux/ktime.h>
#include <linux/jiffies.h>
#include <linux/notifier.h>
#include <linux/reboot.h>
#include <linux/suspend.h>
#include <linux/i2c.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/uaccess.h>
#include <linux/mm.h>
#include <linux/dma-mapping.h>
#include <linux/dma-contiguous.h>
#include <linux/videodev2.h>
#include <media/v4l2-device.h>
#include <media/v4l2-dev.h>
#include <media/v4l2-ioctl.h>
#include <media/v4l2-ctrls.h>
#include <media/videobuf2-core.h>
#include <media/videobuf2-memops.h>

#include <asm/mach-types.h>
#include <asm/cacheflush.h>
#include <mach/irqs.h>
#include <mach/msm_iomap.h>

#include <mach/q20_standby.h>
#include <mach/q20_gpu.h>

#include <linux/kallsyms.h>
#include "board-q20-camera.h"
#include "q10_m9mo.h"


/* ======================================================================== */
/* Sensors and modes                                                        */
/* ======================================================================== */

struct q20_cap_mode {
	const char *name;
	u16 width, height;	/* pixels */
	u16 line_length;	/* line_length * frame_length / vt_pix_hz = the frame time */
	u16 frame_length;
	u8 mon;			/* M9MO still size (0b,01) */
	u8 size;		/* M9MO monitor size (01,01) */
};

struct q20_cap_sensor {
	const char *name;
	int cam;
	u32 fourcc;
	u32 vt_pix_hz;
	u8 phy, csid;
	u8 settle;		/* CSIPHY settle count at the 177.78 MHz timer */
	u32 csid_core;		/* CSID CORE_CTRL_0 as BB10 writes it for 4 lanes */
	u32 phy_pwr;		/* CSIPHY GLBL_PWR_CFG */
	const struct q20_cap_mode *modes;
	int nmodes;
};

/* 30 fps nominal; the chip lowers it in the dark */
static const struct q20_cap_mode q10_cam_rear_modes[] = {
	{ "1024x768", 1024, 768, 1000, 1000, 0x25, 0x20 },
};
static const struct q20_cap_mode q10_cam_front_modes[] = {
	{ "1024x768", 1024, 768, 1000, 1000, 0x17, 0x20 },
};

static u32 q10_cam_dt = 0x1E;		/* CSI-2 data type taken: YUV 4:2:2 8 bit */
static u32 q10_cam_vc;			/* virtual channel taken; its first CID is 4 * vc */
static u32 q10_cam_settle = 20;
static u32 q10_cam_core = 0x10003F93;	/* 4 lanes, lane order 0 1 2 3 */
static u32 q10_cam_decode = 0x11;	/* 8-bit decode, pix path */
module_param_named(dt, q10_cam_dt, uint, 0600);
module_param_named(settle, q10_cam_settle, uint, 0600);
module_param_named(core, q10_cam_core, uint, 0600);
module_param_named(decode, q10_cam_decode, uint, 0600);

static const struct q20_cap_sensor q10_cam_rear = {
	.name = "M9MO rear", .cam = Q20_CAM_REAR, .fourcc = V4L2_PIX_FMT_UYVY, .vt_pix_hz = 30000000,
	.phy = 0, .csid = 0, .phy_pwr = 0x3F,
	.modes = q10_cam_rear_modes, .nmodes = ARRAY_SIZE(q10_cam_rear_modes),
};
static const struct q20_cap_sensor q10_cam_front = {
	.name = "M9MO front", .cam = Q20_CAM_FRONT, .fourcc = V4L2_PIX_FMT_UYVY, .vt_pix_hz = 30000000,
	.phy = 0, .csid = 0, .phy_pwr = 0x3F,
	.modes = q10_cam_front_modes, .nmodes = ARRAY_SIZE(q10_cam_front_modes),
};
static const struct q20_cap_sensor *q20_cap_sens[Q20_CAM_NCAMS] = { &q10_cam_rear, &q10_cam_front };

static u32 q20_cap_stride(u32 width)
{
	return ALIGN(width * 2, 16);
}

static u32 q20_cap_size(const struct q20_cap_mode *m)
{
	return q20_cap_stride(m->width) * m->height;
}

/* ns per line and per frame of a mode */
static u32 q20_cap_line_ns(const struct q20_cap_sensor *s, const struct q20_cap_mode *m)
{
	return (u32)div_u64((u64)m->line_length * NSEC_PER_SEC, s->vt_pix_hz);
}

static u32 q20_cap_frame_us(const struct q20_cap_sensor *s, const struct q20_cap_mode *m)
{
	return (u32)div_u64((u64)m->line_length * m->frame_length * USEC_PER_SEC, s->vt_pix_hz);
}

/* ======================================================================== */
/* State                                                                    */
/* ======================================================================== */

static bool q20_cap_pll2 = true;	/* the clock rates BB10 uses */

#define Q20_CAP_SKIP		2	/* frames not delivered after a start (BB10: 3 after a mode change) */
#define Q20_CAP_STALL_MS	1000	/* no frame: stop (or 4 frame times if longer) */
#define Q20_CAP_OVF_MAX		8	/* overflows in a row: stop */
#define Q20_CAP_IRQ_MAX		4000	/* VFE interrupts per second: mask and stop */
#define Q20_CAP_HOLD_MS		2000	/* powered after STREAMOFF for a quick mode switch */
#define Q20_CAP_MEM_MAX		(40 << 20)	/* all capture buffers together */
#define Q20_CAP_BUFS_MIN	2
#define Q20_CAP_BUFS_MAX	6

struct q20_cap_mem {			/* one physically contiguous CMA block */
	unsigned long pfn;
	size_t size;			/* bytes asked */
	int count;			/* pages */
	dma_addr_t dma;
	void *vaddr;			/* lowmem linear mapping (cached) */
	atomic_t refcount;
	struct vb2_vmarea_handler handler;
};

struct q20_cap_vb {
	struct vb2_buffer vb;		/* first: vb2 allocates buf_struct_size */
	struct list_head list;
};

struct q20_cap_node {
	int cam;
	const struct q20_cap_sensor *s;
	struct video_device vdev;
	struct vb2_queue q;
	int mode;
	u32 fourcc;			/* Bayer order reported (echo order ... > /proc/q20_cam_cap) */
	struct file *owner;		/* the handle that asked for buffers */
	struct list_head queued;	/* buffers vb2 gave us, not in the hardware */
	bool streaming;			/* vb2 start_streaming .. stop_streaming */
};

static struct {
	struct mutex lock;		/* the V4L2 nodes' lock and everything below */
	struct platform_device *pdev;
	struct v4l2_device v4l2;
	struct q20_cap_node node[Q20_CAM_NCAMS];
	bool ready;

	void __iomem *vfe, *csid[2], *phy[2], *ispif, *smmu;

	/* power and sensor */
	int held;			/* -1 or the camera held through q20_cam_hold() */
	int sensor_kind, sensor_id;
	bool sensor_init;		/* init table written since the power-up */
	bool sensor_bars;		/* the test pattern is on in the sensor */
	int sensor_mode;		/* mode table written, -1 */
	int focus_now;			/* DRV201 position written, -1 */
	bool dead, asleep;
	struct delayed_work idle_off;	/* Q20_CAP_HOLD_MS after a stop */
	struct delayed_work watchdog;

	/* receiver */
	bool fe_on;			/* clocks and footswitch on */
	bool running;			/* sensor streaming into the VFE */
	bool irq_on;
	int user;			/* who runs it: -1, a camera (V4L2) or Q20_CAP_GRAB */
	const struct q20_cap_mode *mode;
	u32 frame_us;
	int mode_idx;
	u32 irqs_at_start;		/* no interrupt since the start: the VFE port may be halted */
	bool port_tried;		/* the VFE port check was made for this power-up */
	bool rx_only;			/* test node "rx": receiver and VFE input, no write master */
	bool irq_crumb;			/* the first VFE interrupt of a start is logged */
	u32 ovf_irqs;			/* overflow/CAMIF error interrupts since the start */
	bool ovf_masked;		/* their mask bits went off after 16 */
	int plan_force;			/* test node "pll8": -1, or the plan for the next start */
	u64 readout_ns;			/* active lines x line time: frame done -> start of readout */

	/* interrupt side (irq_lock) */
	spinlock_t irq_lock;
	struct q20_cap_vb *slot_vb[2];	/* ping, pong (V4L2) */
	dma_addr_t slot_addr[2];
	u32 seq;			/* frames written since the start */
	u32 delivered, dropped, overflows, ovf_run, errors_bus;
	u32 irqs, irq_window, irq_window_n;
	u32 status0_seen, status1_seen;
	bool ovf_since;			/* overflow since the last frame */
	bool failed;			/* stall, overflows, storm: stopped by the watchdog */
	char fail_why[96];
	ktime_t last_frame;
	ktime_t started;

	/* test node frame */
	struct q20_cap_mem *grab;
	int grab_cam, grab_mode, grab_frames, grab_want;
	u32 grab_stride, grab_bytes;	/* of the last grab: MIPI RAW10, or QCOM-packed for the pix path */
	bool grab_qcom;
	bool grab_bars, grab_done;
	wait_queue_head_t grab_wq;
	char grab_result[640];

	atomic_t mem_pages;		/* all q20_cap_mem blocks (freed also from munmap) */
	unsigned long i2c_writes, i2c_refused, i2c_errors, starts, stops, stalls, storms;
	char last_err[160];
	char log[4096];
	int loglen;
} q20_cap = {
	.lock = __MUTEX_INITIALIZER(q20_cap.lock),
	.held = -1,
	.sensor_mode = -1,
	.focus_now = -1,
	.user = -1,
	.plan_force = -1,
};

#define Q20_CAP_GRAB	Q20_CAM_NCAMS

static char q20_cap_info[12288];		/* the last clocks/smmu/init/dump report */

static void q20_cap_stop_hw(void);
static void (*q10_release_contig)(struct device *, unsigned long, int);
static void q20_cap_power_off(const char *why);
static void q20_cap_frame_done(int slot, ktime_t now);
static void q20_cap_return_all(struct q20_cap_node *n, enum vb2_buffer_state st);

static DEFINE_RATELIMIT_STATE(q20_cap_rs, 10 * HZ, 60);

/* One line in the kernel log and in the step log shown by /proc/q20_cam_cap. */
static __printf(1, 2) void q20_cap_note(const char *fmt, ...)
{
	char line[200];
	va_list ap;
	int n;

	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	if (__ratelimit(&q20_cap_rs))
		pr_info("q10: cam: %s\n", line);
	n = strlen(line) + 2;
	if (q20_cap.loglen + n >= (int)sizeof(q20_cap.log)) {
		/* keep the newer half */
		int keep = sizeof(q20_cap.log) / 2;

		memmove(q20_cap.log, q20_cap.log + q20_cap.loglen - keep, keep);
		q20_cap.loglen = keep;
		q20_cap.log[keep] = 0;
	}
	q20_cap.loglen += scnprintf(q20_cap.log + q20_cap.loglen, sizeof(q20_cap.log) - q20_cap.loglen,
				    "  %s\n", line);
}

static unsigned int q20_cap_crumb_n;

/*
 * A breadcrumb before a hardware step of a start or a stop: printk, so that
 * it reaches the RAM console even when the next step hangs the CPU (the
 * last crumb then names it).  Not rate-limited.
 */
static __printf(1, 2) void q20_cap_crumb(const char *fmt, ...)
{
	char line[200];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	printk(KERN_INFO "q10: cam: step %u cpu%u: %s\n", ++q20_cap_crumb_n, raw_smp_processor_id(), line);
}

/* ======================================================================== */
/* M9MO monitor mode: BB10's commands in BB10's order                       */
/* ======================================================================== */

static void q20_cap_wait_us(unsigned int us)
{
	if (us >= 20000)
		msleep(us / 1000);
	else if (us)
		usleep_range(us, us + us / 8 + 50);
}

static bool q10_cam_lens_on;

struct q10_cmd { u8 cat, byte, n; u32 v; };

static int q10_cam_run(const struct q10_cmd *c, int n, const char *what)
{
	int i, rc;

	for (i = 0; i < n; i++) {
		rc = q10_m9mo_wr(c[i].cat, c[i].byte, c[i].n, c[i].v);
		if (rc) {
			q20_cap_note("%s: write %02x,%02x = 0x%x failed (%d)", what, c[i].cat, c[i].byte, c[i].v, rc);
			return rc;
		}
	}
	return 0;
}

static int q10_cam_poll(u8 cat, u8 byte, u32 want, int ms)
{
	u32 v = ~0;
	int i, rc = 0;

	for (i = 0; i < ms; i += 5) {
		rc = q10_m9mo_rd(cat, byte, 1, &v);
		if (!rc && v == want)
			return 0;
		usleep_range(5000, 5500);
	}
	q20_cap_note("poll %02x,%02x for 0x%x: 0x%x after %d ms (%d)", cat, byte, want, v, ms, rc);
	return -ETIMEDOUT;
}

/* everything before the change to monitor mode */
static int q10_cam_setup(const struct q20_cap_sensor *s, const struct q20_cap_mode *m)
{
	bool front = s->cam == Q20_CAM_FRONT;
	const struct q10_cmd c[] = {
		{ 0x0d, 0xc6, 1, 1 }, { 0x03, 0x4f, 1, 0 }, { 0x09, 0x02, 1, 0x0a }, { 0x09, 0x5a, 1, 0x14 },
		{ 0x00, 0x17, 1, front ? 0 : 1 }, { 0x02, 0x01, 1, 1 }, { 0x02, 0x59, 1, 1 }, { 0x02, 0x6b, 1, 0 },
		{ 0x02, 0x6d, 1, 0x17 }, { 0x02, 0x6e, 1, front ? 3 : 9 }, { 0x03, 0x34, 1, 0x11 },
		{ 0x02, 0x00, 1, 0 }, { 0x00, 0x11, 1, 0x80 }, { 0x01, 0x04, 2, 0 },
		{ 0x01, 0x0e, 2, front ? 0x0a : 0x09 }, { 0x00, 0x10, 1, 1 },
		{ 0x0b, 0x01, 1, m->mon }, { 0x0b, 0x06, 1, 0x15 },
		{ 0x0b, 0x0f, 4, front ? 0x200000 : 0x380000 }, { 0x0b, 0x13, 4, 0x1400 },
		{ 0x01, 0x6e, 1, 2 }, { 0x01, 0x1c, 1, 1 }, { 0x01, 0x68, 1, 2 }, { 0x01, 0x01, 1, m->size },
	};

	return q10_cam_run(c, ARRAY_SIZE(c), "set-up");
}

static int q10_cam_monitor_on(const struct q20_cap_sensor *s)
{
	static const struct q10_cmd go[] = { { 0x00, 0x0b, 1, 2 } };
	static const struct q10_cmd a1[] = { { 0x03, 0x50, 1, 2 }, { 0x03, 0x36, 1, 0 } };
	int rc = q10_cam_run(go, 1, "monitor");

	if (!rc)
		rc = q10_m9mo_wait(1, 3000);
	if (rc < 0) {
		q20_cap_note("monitor mode not reached (%d)", rc);
		return rc;
	}
	return q10_cam_run(a1, ARRAY_SIZE(a1), "after monitor");
}

/* the lens (rear): BB10's mode 6, continuous focus for pictures */
static void q10_cam_af_start(void)
{
	static const struct q10_cmd c0[] = { { 0x0a, 0x02, 1, 0 } }, c1[] = { { 0x0a, 0x01, 1, 1 } };
	static const struct q10_cmd c2[] = { { 0x0a, 0x00, 1, 6 }, { 0x00, 0x10, 1, 3 }, { 0x00, 0x11, 1, 0x80 },
					     { 0x0a, 0x02, 1, 1 } };

	if (q10_cam_run(c0, 1, "lens") || q10_cam_poll(0x0a, 0x02, 0, 200) || q10_cam_poll(0x0a, 0x0b, 0, 500) ||
	    q10_cam_run(c1, 1, "lens") || q10_cam_poll(0x0a, 0x01, 1, 1000))
		return;
	q10_cam_run(c2, ARRAY_SIZE(c2), "lens");
	q10_cam_lens_on = true;
}

static void q10_cam_monitor_off(const struct q20_cap_sensor *s)
{
	static const struct q10_cmd lens[] = { { 0x00, 0x11, 1, 0 }, { 0x0a, 0x02, 1, 0 }, { 0x0a, 0x00, 1, 0 },
					       { 0x0a, 0x01, 1, 5 } };
	static const struct q10_cmd stop[] = { { 0x00, 0x10, 1, 1 }, { 0x00, 0x0b, 1, 1 } };
	int rc;

	if (q10_cam_lens_on)
		q10_cam_run(lens, ARRAY_SIZE(lens), "stop");
	q10_cam_run(stop, ARRAY_SIZE(stop), "stop");
	rc = q10_m9mo_wait(1, 1000);
	if (rc < 0)
		q20_cap_note("parameter mode not reached (%d)", rc);
	if (q10_cam_lens_on)
		q10_cam_poll(0x0a, 0x01, 5, 1000);
	q10_cam_lens_on = false;
}

/* ======================================================================== */
/* Memory: contiguous blocks from the default CMA area, cached             */
/* ======================================================================== */

#define Q20_CAP_CMA_TRIES	3	/* busy CMA ranges before an allocation fails */

static DEFINE_RATELIMIT_STATE(q20_cap_mem_rs, 5 * HZ, 1);

/*
 * Freed blocks are kept for Q20_CAP_POOL_MS and handed to the next
 * allocation of the same number of pages.  A HAL that starts a stream again
 * and again (STREAMON refused, or no frame) asks for the same buffers every
 * time, 4 x 496 pages up to ten times a second, and each used to be an
 * alloc_contig_range() and a free_contig_range().  On the phone such a loop
 * ended with the Normal zone's free counter at 0 while its free lists held
 * 563 MB, and the kernel out of memory.  With the pool the loop takes the
 * blocks from the CMA area once.  Kept blocks stay counted in mem_pages; an
 * allocation of another size, or one the limit refuses, gives them all back
 * first.
 */
#define Q20_CAP_POOL_MAX	6
#define Q20_CAP_POOL_MS		10000

static DEFINE_MUTEX(q20_cap_pool_lock);
static struct q20_cap_mem *q20_cap_pool[Q20_CAP_POOL_MAX];
static void q20_cap_pool_fn(struct work_struct *w);
static DECLARE_DELAYED_WORK(q20_cap_pool_work, q20_cap_pool_fn);

static void q20_cap_mem_release(struct q20_cap_mem *m)
{
	q10_release_contig(&q20_cap.pdev->dev, m->pfn, m->count);
	atomic_sub(m->count, &q20_cap.mem_pages);
	kfree(m);
}

/* Every kept block back to the CMA area; how many. */
static int q20_cap_pool_flush(void)
{
	struct q20_cap_mem *m[Q20_CAP_POOL_MAX];
	int i, n = 0;

	mutex_lock(&q20_cap_pool_lock);
	for (i = 0; i < Q20_CAP_POOL_MAX; i++) {
		if (q20_cap_pool[i])
			m[n++] = q20_cap_pool[i];
		q20_cap_pool[i] = NULL;
	}
	mutex_unlock(&q20_cap_pool_lock);
	for (i = 0; i < n; i++)
		q20_cap_mem_release(m[i]);
	return n;
}

static void q20_cap_pool_fn(struct work_struct *w)
{
	q20_cap_pool_flush();
}

static struct q20_cap_mem *q20_cap_pool_take(int count)
{
	struct q20_cap_mem *m = NULL;
	int i;

	mutex_lock(&q20_cap_pool_lock);
	for (i = 0; i < Q20_CAP_POOL_MAX && !m; i++)
		if (q20_cap_pool[i] && q20_cap_pool[i]->count == count) {
			m = q20_cap_pool[i];
			q20_cap_pool[i] = NULL;
		}
	mutex_unlock(&q20_cap_pool_lock);
	return m;
}

static void q20_cap_mem_free(struct q20_cap_mem *m)
{
	int i;

	if (!m)
		return;
	mutex_lock(&q20_cap_pool_lock);
	for (i = 0; i < Q20_CAP_POOL_MAX; i++)
		if (!q20_cap_pool[i]) {
			q20_cap_pool[i] = m;
			m = NULL;
			break;
		}
	mutex_unlock(&q20_cap_pool_lock);
	if (m) {
		q20_cap_mem_release(m);
		return;
	}
	/* the time counts from the last block kept */
	cancel_delayed_work(&q20_cap_pool_work);
	schedule_delayed_work(&q20_cap_pool_work, msecs_to_jiffies(Q20_CAP_POOL_MS));
}

static struct q20_cap_mem *q20_cap_mem_alloc(size_t size)
{
	struct q20_cap_mem *m;
	int count = PAGE_ALIGN(size) >> PAGE_SHIFT;
	int err;

	m = size ? q20_cap_pool_take(count) : NULL;
	if (m) {
		/* as a new block: the same pages, pfn, dma and vaddr */
		m->size = size;
		atomic_set(&m->refcount, 1);
		memset(&m->handler, 0, sizeof(m->handler));
		return m;
	}
	/* another size: what is kept goes back first, for the limit and for room in the area */
	q20_cap_pool_flush();
	if (!size || ((unsigned long)(atomic_read(&q20_cap.mem_pages) + count) << PAGE_SHIFT) > Q20_CAP_MEM_MAX) {
		q20_cap_note("memory: %zu bytes refused (%d pages in use, limit %d bytes)", size,
			     atomic_read(&q20_cap.mem_pages), Q20_CAP_MEM_MAX);
		return NULL;
	}
	m = kzalloc(sizeof(*m), GFP_KERNEL);
	if (!m)
		return NULL;
	/*
	 * Bounded: dma_alloc_from_contiguous() with align 0 tries again one page
	 * further on after each busy range, over the whole area and three times,
	 * and every try isolates pageblocks, migrates and drains all CPUs.  One
	 * page in the way that cannot be migrated kept it going for over a
	 * minute after a stop, until lowmem ran out.
	 */
	m->pfn = dma_alloc_from_contiguous_tries(&q20_cap.pdev->dev, count, 0, Q20_CAP_CMA_TRIES, &err);
	if (!m->pfn) {
		if (__ratelimit(&q20_cap_mem_rs))
			q20_cap_note("memory: %zu bytes (%d pages) not allocated from the CMA area: %d (%s)",
				     size, count, err, err == -EBUSY ? "every range tried was busy" :
				     err == -ENOMEM ? "no free range that large" : "error");
		kfree(m);
		return NULL;
	}
	if (PageHighMem(pfn_to_page(m->pfn))) {
		/* the default area is in lowmem (0xbe000000 on the phone); refuse anything else */
		q10_release_contig(&q20_cap.pdev->dev, m->pfn, count);
		kfree(m);
		q20_cap_note("memory: CMA block in highmem, not used");
		return NULL;
	}
	m->count = count;
	m->size = size;
	m->dma = (dma_addr_t)m->pfn << PAGE_SHIFT;
	m->vaddr = page_address(pfn_to_page(m->pfn));
	atomic_set(&m->refcount, 1);
	atomic_add(count, &q20_cap.mem_pages);
	return m;
}

/* Before the VFE writes a block: no dirty or valid CPU lines over it. */
static void q20_cap_mem_for_device(struct q20_cap_mem *m)
{
	dma_sync_single_for_device(&q20_cap.pdev->dev, m->dma, m->count << PAGE_SHIFT, DMA_FROM_DEVICE);
}

/* After the VFE wrote it: drop lines fetched meanwhile. */
static void q20_cap_mem_for_cpu(struct q20_cap_mem *m)
{
	dma_sync_single_for_cpu(&q20_cap.pdev->dev, m->dma, m->count << PAGE_SHIFT, DMA_FROM_DEVICE);
}

/* vb2 memory operations: MMAP only, cached user mapping. */
static void q20_cap_vb2_put(void *p)
{
	struct q20_cap_mem *m = p;

	if (atomic_dec_and_test(&m->refcount))
		q20_cap_mem_free(m);
}

static void *q20_cap_vb2_alloc(void *ctx, unsigned long size)
{
	struct q20_cap_mem *m;

	/* (q20_cap.lock held: REQBUFS) an idle test-node frame goes before new blocks are taken */
	if (q20_cap.grab && q20_cap.user != Q20_CAP_GRAB) {
		q20_cap_note("memory: test-node frame (%zu bytes) freed for V4L2 buffers", q20_cap.grab->size);
		q20_cap_mem_free(q20_cap.grab);
		q20_cap.grab = NULL;
	}
	m = q20_cap_mem_alloc(size);
	if (!m)
		return ERR_PTR(-ENOMEM);
	m->handler.refcount = &m->refcount;
	m->handler.put = q20_cap_vb2_put;
	m->handler.arg = m;
	return m;
}

static void *q20_cap_vb2_cookie(void *p)
{
	return &((struct q20_cap_mem *)p)->dma;
}

static void *q20_cap_vb2_vaddr(void *p)
{
	return ((struct q20_cap_mem *)p)->vaddr;
}

static unsigned int q20_cap_vb2_num_users(void *p)
{
	return atomic_read(&((struct q20_cap_mem *)p)->refcount);
}

static int q20_cap_vb2_mmap(void *p, struct vm_area_struct *vma)
{
	struct q20_cap_mem *m = p;
	unsigned long size = vma->vm_end - vma->vm_start;
	int rc;

	if (size > ((unsigned long)m->count << PAGE_SHIFT))
		return -EINVAL;
	vma->vm_flags |= VM_IO | VM_RESERVED;
	rc = remap_pfn_range(vma, vma->vm_start, m->pfn, size, vma->vm_page_prot);
	if (rc)
		return rc;
	vma->vm_private_data = &m->handler;
	vma->vm_ops = &vb2_common_vm_ops;
	vma->vm_ops->open(vma);
	return 0;
}

static const struct vb2_mem_ops q20_cap_vb2_mem = {
	.alloc = q20_cap_vb2_alloc,
	.put = q20_cap_vb2_put,
	.cookie = q20_cap_vb2_cookie,
	.vaddr = q20_cap_vb2_vaddr,
	.num_users = q20_cap_vb2_num_users,
	.mmap = q20_cap_vb2_mmap,
};

static struct q20_cap_mem *q20_cap_vb_mem(struct vb2_buffer *vb)
{
	return vb->planes[0].mem_priv;
}

/* ======================================================================== */
/* SoC camera blocks                                                        */
/* ======================================================================== */

/*
 * Multimedia clock controller (MSM_MMSS_CLK_CTL_BASE), clock-8960.c and
 * footswitch-8x60.c of this tree.  Linux runs no clock driver on the Q20
 * (board-q20.c), so these are raw writes, as board-q20-display.c and
 * board-q20-gpu.c do.  Halt bits read 1 = halted.
 */
#define Q20_CAP_MM(off)		(MSM_MMSS_CLK_CTL_BASE + (off))
#define MM_AHB_EN		0x008	/* b7 csi_p, b13 vfe_p, b15 smmu_p */
#define MM_MAXI_EN		0x018	/* b18 vfe_axi */
#define MM_MISC_CC		0x058	/* b26 csi_pix, b25 csi_pix from CSID1, b13 csi_rdi, b12 csi_rdi from CSID1 */
#define MISC_PIX_EN		BIT(26)
#define MISC_PIX_SEL1		BIT(25)
#define MISC_RDI_EN		BIT(13)
#define MISC_RDI_SEL1		BIT(12)
#define MM_VFE_CC		0x104	/* b0 branch, b2 root, b5 M/N, b12 csi_vfe */
#define MM_VFE_MD		0x108
#define MM_VFE_NS		0x10C
#define MM_PHYT_CC		0x160	/* CSIPHY timer: b0 timer0, b9 timer1, b2 root, b5 M/N, b8 M/N reset */
#define MM_PHYT_MD		0x164
#define MM_PHYT_NS		0x168
#define MM_GFS_VFE		0x198	/* b5 clamp, b8 enable */
#define MM_RST_AXI		0x208	/* b9 vfe_axi */
#define MM_RST_AHB		0x20C	/* b0 vfe_p */
#define MM_RST_CORE		0x210	/* b15 vfe */
#define MM_RST_CORE2		0x214	/* b1 csi_rdi1, b0 csi_rdi2 (clock-8960.c) */
#define MM_MISC_CC3		0x238	/* b13/b12 csi_pix/csi_rdi from CSID2 (kept 0); b10 csi_pix1, b6 csi_rdi2, b2 csi_rdi1 */
#define MISC3_ISPIF_EN		(BIT(10) | BIT(6) | BIT(2))	/* BB10's 0x444 with a camera open */
#define MISC3_SEL		(BIT(13) | BIT(12) | BIT(9) | BIT(8) | BIT(5) | BIT(4) | BIT(1) | BIT(0))
#define MM_VFE_CC2		0x23C	/* b31 retention */
#define MM_VEC_B		0x1CC	/* b6 vfe, b8 csi_vfe, b13 csi0, b14 csi1 */
#define MM_VEC_E		0x1D8	/* b0 vfe_axi */
#define MM_VEC_F		0x1DC	/* b14 vfe_p, b16 csi_p, b22 smmu_p */
#define MM_VEC_I		0x1E8	/* b9 csi0_phy, b10 csi1_phy, b17 csi0phy_timer, b18 csi1phy_timer */
#define MM_PLL2_MODE		0x31C	/* MM_PLL1 = PLL2: b0 OUTCTRL, b1 BYPASSNL, b2 RESET_N */
#define MM_PLL2_L		0x320
#define MM_PLL2_M		0x324
#define MM_PLL2_N		0x328
#define MM_PLL2_CONFIG		0x32C
#define MM_PLL2_TEST_CTL	0x330	/* read only, for the log */
#define MM_PLL2_STATUS		0x334	/* b0 lock on the phone; b16 never seen */
#define Q20_CAP_PLL8_STATUS	(MSM_CLK_CTL_BASE + 0x3158)	/* b16 active */

#define CC_BRANCH	BIT(0)
#define CC_ROOT		BIT(2)
#define CC_MND		BIT(5)
#define CC_MODE_MASK	0xC0
#define CC_MODE_DUAL	0x80
#define NS_MND_RESET	BIT(7)

/* Per CSI receiver (index = CSIPHY/CSID number) */
static const struct {
	u16 cc, md, ns;
	u8 halt_core, halt_phy, halt_timer;	/* VEC_B, VEC_I, VEC_I */
	u32 timer_en;
} q20_cap_csi_clk[2] = {
	{ 0x040, 0x044, 0x048, 13,  9, 17, BIT(0) },	/* CSI0 */
	{ 0x024, 0x028, 0x010, 14, 10, 18, BIT(9) },	/* CSI1 */
};
#define CSI_CC_PHY	BIT(8)

/*
 * Clock plans.  pll8 (default): only PLL8, which runs; the CSI receiver
 * and CSIPHY timer at 85.33 MHz (BB10's M/N 2/9 of PLL8 instead of PLL2),
 * so BB10's settle counts (in timer clocks) are rescaled, rounded up (S5K3H7
 * 15 -> 8, OV8835 22 -> 11, A2030 14 -> 7); the VFE
 * at BB10's 76.8 MHz for the front and 153.6 MHz for the rear.  pll2
 * (q20_cam=v4l2,pll2): BB10's own rates (177.78 MHz CSI and timer,
 * 228.57 MHz rear VFE) from PLL2, which is off after the handoff and is
 * then started here (only if its L/M/N read as 800 MHz) and stopped again.
 */
struct q20_cap_plan {
	const char *name;
	u32 csi_ns, csi_md;
	u32 vfe_ns[Q20_CAM_NCAMS], vfe_md[Q20_CAM_NCAMS];
	u32 timer_khz;		/* CSIPHY timer: BB10's settle counts are rescaled to it */
	bool pll2;
};

static const struct q20_cap_plan q20_cap_plans[] = {
	{ "pll8: CSI 85.33 MHz, VFE rear 153.6 / front 76.8 MHz",
	  0xF8000002, 0x000002F6, { 0x00FC0002, 0x00FB0002 }, { 0x000002FA, 0x000001FA }, 85333, false },
	{ "pll2: CSI 177.78 MHz, VFE 266.67 MHz (BB10's)",
	  0xF8000001, 0x000002F6, { 0x00FD0001, 0x00FD0001 }, { 0x000001FC, 0x000001FC }, 177780, true },
};
static int q20_cap_plan_idx;		/* asked for on the command line */
static int q20_cap_plan_now;		/* of the running stream: pll8 when PLL2 cannot be had */

/* PLL2 as found at boot (BB10's left values: MODE 0, L 29, M 17, N 27 on the phone) */
static u32 q20_cap_pll2_boot[5];	/* MODE, L, M, N, CONFIG */

/* CSID CID 0 configuration: 0x13 decode 8-bit (payload bytes), 0x23 decode 10-bit, 0x21 BB10's (PIX path) */
static u32 q20_cap_cid_cfg = 0x13;

/* Block addresses (devices-8960.c) */
#define Q20_CAP_VFE_PHYS	0x04500000
#define Q20_CAP_CSID_PHYS(n)	(0x04800000 + 0x400 * (n))
#define Q20_CAP_ISPIF_PHYS	0x04800800
#define Q20_CAP_PHY_PHYS(n)	(0x04800C00 + 0x400 * (n))
#define Q20_CAP_SMMU_PHYS	0x07900000

/* VFE32 (msm_vfe32.c/.h; camera_v2 msm_isp32.c) */
#define VFE_HW_VERSION		0x000
#define VFE_GLOBAL_RESET	0x004
#define VFE_CGC_OVERRIDE	0x00C
#define VFE_IRQ_CMD		0x018
#define VFE_IRQ_MASK_0		0x01C
#define VFE_IRQ_MASK_1		0x020
#define VFE_IRQ_CLEAR_0		0x024
#define VFE_IRQ_CLEAR_1		0x028
#define VFE_IRQ_STATUS_0	0x02C
#define VFE_IRQ_STATUS_1	0x030
#define VFE_IRQ_COMP_MASK	0x034
#define VFE_BUS_CMD		0x038
#define VFE_BUS_CFG		0x03C
#define VFE_XBAR_CFG_0		0x040
#define VFE_WM0_CFG		0x04C
#define VFE_WM0_PING		0x050
#define VFE_WM0_PONG		0x054
#define VFE_WM0_UB		0x058
#define VFE_BUS_WR_SKIP		0x048	/* BB10 writes 0 */
#define VFE_WM0_IMAGE_SIZE	0x05C
#define VFE_WM0_BUF_CFG		0x060
#define VFE_PINGPONG		0x180
#define VFE_AXI_CMD		0x1D8
#define VFE_AXI_STATUS		0x1DC
#define VFE_AXI_CFG		0x600	/* msm_vfe32.c vfe32_start_common: 0x80000000 (VFE_AXI_CFG_MASK) */
#define VFE_MODULE_CFG		0x010
#define VFE_CFG			0x014
#define VFE_BUS_PM_0		0x188	/* BB10 writes 1 to both with the write-master set-up */
#define VFE_BUS_PM_1		0x18C
#define VFE_CAMIF_CMD		0x1E0
#define VFE_CAMIF_CFG		0x1E4
#define VFE_RDI2_CFG		0x7A4	/* BB10: RDI2 (msm_vfe32.h names it RDI1_CFG) */
#define VFE_S0_COMP0_DONE	BIT(21)
#define VFE_REG_UPDATE		0x260
#define VFE_BUS_IO_FORMAT	0x6F8
#define VFE_PIXEL_IF_CFG	0x6FC	/* VFE32: also RDI0's fields (camera_v2 msm_isp32.c) */
#define VFE33_RDI0_CFG		0x734	/* RDI0_CFG for VFE33 (0x30408, this phone) in msm_vfe32.h; RDI1 in camera_v2 */
#define VFE_HW_VFE33		0x30408
#define VFE_S0_WM0_DONE		BIT(6)
#define VFE_S1_VIOLATION	BIT(7)
#define VFE_S1_WM_OVERFLOW	0x00007F00
#define VFE_S1_AXI_ERROR	BIT(22)
#define VFE_S1_RESET_ACK	BIT(23)
#define VFE_S1_RDI0_UPDATE	BIT(26)
#define VFE_REG_UPDATE_RDI0	BIT(1)

/* ISPIF (msm_ispif.c, csi2.0/msm_ispif_hwreg.h) */
#define ISPIF_RST_CMD		0x000
#define ISPIF_INTF_CMD		0x004
#define ISPIF_CTRL		0x008	/* msm_ispif.c:291 writes 0x40 after the interface set-up */
#define ISPIF_INPUT_SEL		0x00C
#define ISPIF_IRQ_MASK		0x100
#define ISPIF_IRQ_CLEAR		0x104
#define ISPIF_IRQ_STATUS	0x108
#define ISPIF_IRQ_MASK_1	0x10C
#define ISPIF_IRQ_CLEAR_1	0x110
#define ISPIF_IRQ_STATUS_1	0x114
#define ISPIF_IRQ_MASK_2	0x118
#define ISPIF_GLOBAL_CLEAR	0x124
#define ISPIF_S_RESET_DONE	BIT(27)
#define ISPIF_S_RDI0_OVERFLOW	BIT(25)
#define ISPIF_S_RDI0_SOF	0x00492000	/* csi2.0 msm_ispif_hwreg.h ISPIF_IRQ_STATUS_RDI0_SOF_MASK */

/* SMMU of the VFE (iommu_hw-8xxx.h): CB0 image write masters (MIDs 2-8), CB1 the others */
#define SMMU_SCTLR(cb)		((cb) << 12)
#define SMMU_TTBR0(cb)		(((cb) << 12) + 0x010)
#define SMMU_FSR(cb)		(((cb) << 12) + 0x020)
#define SMMU_M2VCBR(mid)	(0xFF000 + 4 * (mid))
#define SMMU_CBACR(cb)		(0xFF800 + 4 * (cb))
#define SMMU_CR			0xFFF80
#define SMMU_ESR		0xFFF88
#define SMMU_IDR		0xFFFF8
#define SMMU_SCTLR_M		BIT(0)

/* RPM request/acknowledge words 88/89: the MM fabric's port halt value/mask (msm_bus_rpm.c); read only */
#define Q20_CAP_RPM_REQ(id)	(MSM_RPM_BASE + 0x600 + 4 * (id))
#define Q20_CAP_RPM_ACK(id)	(MSM_RPM_BASE + 0xA00 + 4 * (id))

static u32 mm_r(u32 off)
{
	return readl_relaxed(Q20_CAP_MM(off));
}

static void mm_w(u32 v, u32 off)
{
	writel_relaxed(v, Q20_CAP_MM(off));
	mb();
}

static void mm_set(u32 off, u32 bits)
{
	mm_w(mm_r(off) | bits, off);
}

static void mm_clr(u32 off, u32 bits)
{
	mm_w(mm_r(off) & ~bits, off);
}

/* A branch runs (its halt bit clears) within 200 us? */
static bool q20_cap_runs(u32 vec, int bit)
{
	int i;

	for (i = 0; i < 200; i++) {
		if (!(mm_r(vec) & BIT(bit)))
			return true;
		udelay(1);
	}
	return false;
}

static void vfe_w(u32 v, u32 off)
{
	writel_relaxed(v, q20_cap.vfe + off);
}

static u32 vfe_r(u32 off)
{
	return readl_relaxed(q20_cap.vfe + off);
}

/* What fe_on found, written back by fe_off. */
static struct {
	u32 ahb, maxi, misc, misc3, vfe_cc, vfe_md, vfe_ns, phyt_cc, phyt_md, phyt_ns;
	u32 csi_cc, csi_md, csi_ns, gfs, cc2, rst_axi, rst_ahb, rst_core;
	u32 csi0_cc, csi0_md, csi0_ns;	/* front: CSI0 also runs while the mux points at CSID1 */
	u32 rst_core2;
	int csi;
	bool csi0_on;
	bool pll2_started;
	bool pll2_shared;	/* the GPU code keeps PLL2 running, or it was found running: not ours to stop */
	bool pll2_found_on;	/* pll2_shared because it was found running (BB10 left it on) */
	u32 vfe_version;
} q20_cap_found;

static u32 q20_cap_rdi_reg = VFE33_RDI0_CFG;	/* echo rdi 734|6fc; set from the VFE version */
static bool q20_cap_rdi_reg_forced;

/*
 * Variants for the phone test of the first set-up (ISPIF RDI0 gets frames, the VFE
 * raises no interrupt and writes nothing): "echo var <name> 0|1"; cat
 * /proc/q20_cam_cap lists them.  The defaults follow BB10's own RDI0 set-up
 * (BB10's register values);
 * each one turned off gives the first set-up's value.  All write only VFE or ISPIF
 * registers, or set the trigger type of the VFE interrupt line; pll2legacy
 * changes only the order of PLL2's MODE writes (the same three bits).
 */
enum {
	Q20_VAR_DUMP,		/* register dump 300 ms after the start (reads only) */
	Q20_VAR_IRQEDGE,	/* VFE interrupt rising edge, as msm_vfe32.c requests it (else level) */
	Q20_VAR_BB10RDI,	/* 0x6FC = 0x10007 (b1:0 = 3, enable, CID 0, frame based), 0x734 = 0x30000000,
				 * 0x7A4 = 0x60000000 (BB10's words); else the first set-up's RDI0 word */
	Q20_VAR_AXICFG,		/* AXI_CFG 0x600 = 0x80000000 (BB10; vfe32_start_common) */
	Q20_VAR_REGALL,		/* REG_UPDATE 0xF (BB10, camera_v2) instead of 0x2 */
	Q20_VAR_BB10BUS,	/* 0x048 = 0, BUS_CFG 0x82AAA771, BUS_IO_FORMAT 0x1000, 0x188/0x18C = 1 (BB10) */
	Q20_VAR_BB10WM,		/* WM0 UB 0x217, IMAGE_SIZE written, BUFFER_CFG burst 1 (BB10) */
	Q20_VAR_ISPIFFIRST,	/* ISPIF RDI0 go before the VFE set-up (BB10's order) */
	Q20_VAR_COMP,		/* WM0 done through composite group 0 (COMP_MASK 1, MASK_0 b21), as BB10 */
	Q20_VAR_CAMIF,		/* MODULE_CFG 0x14, CFG 0, CAMIF_CFG 0x40, CAMIF go after the reg update (BB10 preview) */
	Q20_VAR_ISPIFCTRL,	/* ISPIF CTRL (0x08) = 0x40 after the RDI0 set-up (msm_ispif.c:291; BB10 never) */
	Q20_VAR_WMLINE,		/* WM0 and RDI0 line based instead of frame based */
	Q20_VAR_INTFCMD1,	/* ISPIF INTF_CMD_1 (0x30) = 0x0000FFFF with every go and stop, as BB10 */
	Q20_VAR_BB10RST,	/* ISPIF RST_CMD 0x1FF (BB10) instead of the interface's strobes */
	Q20_VAR_WMDUMP,		/* WM0 and CAMIF registers read 5 ms after the sensor starts (reads only) */
	Q20_VAR_BURST2,		/* WM0 burst length 2 (camera_v2) instead of BB10's 1 */
	Q20_VAR_PIXFRAME,	/* pix: WM0 frame based instead of BB10's line based */
	Q20_VAR_SKIP0,		/* pix: CAMIF skip patterns 0 instead of BB10's 0xFFFFFFFF */
	Q20_VAR_UBBIG,		/* WM0 UB 0x3BF (all of BB10's image UB space) instead of 0x217 */
	Q20_VAR_VFEFAST,	/* front: VFE at the plan's rear rate (153.6 / 228.57 MHz) instead of BB10's 76.8 */
	Q20_VAR_PLL2LEGACY,	/* PLL2 started bypass off first (__pll_clk_enable_reg) instead of sr_pll_clk_enable's order */
	Q20_VAR_N
};
static const char * const q20_cap_var_name[Q20_VAR_N] = {
	"dump", "irqedge", "bb10rdi", "axicfg", "regall", "bb10bus", "bb10wm", "ispiffirst", "comp", "camif",
	"ispifctrl", "wmline", "intfcmd1", "bb10rst", "wmdump", "burst2", "pixframe", "skip0", "ubbig", "vfefast",
	"pll2legacy",
};
static unsigned long q20_cap_var = BIT(Q20_VAR_DUMP) | BIT(Q20_VAR_IRQEDGE) | BIT(Q20_VAR_BB10RDI) |
	BIT(Q20_VAR_AXICFG) | BIT(Q20_VAR_REGALL) | BIT(Q20_VAR_BB10BUS) | BIT(Q20_VAR_BB10WM) |
	BIT(Q20_VAR_ISPIFFIRST) | BIT(Q20_VAR_INTFCMD1) | BIT(Q20_VAR_WMDUMP);
#define Q20_VAR(v)	test_bit(Q20_VAR_##v, &q20_cap_var)
static bool q20_cap_camif_on;

/*
 * The ISPIF interface and VFE input a start uses ("echo path rdi0|rdi1|pix").
 * On the phone, with RDI0 ISPIF counts frames, the VFE never applies the RDI0
 * register update.  RDI1 is the same kind of path on the second interface;
 * pix is the path BB10's own viewfinder uses (ISPIF PIX0 -> CAMIF), here
 * with the CAMIF raw output (camera_v2 msm_vfe32_cfg_camif) to write
 * master 0, QCOM-packed (6 pixels in 64 bits).  Register fields:
 * csi2.0 msm_ispif_hwreg.h, msm_ispif.c msm_ispif_intf_cmd (VC0 of each
 * interface), BB10's values.
 */
enum { Q20_PATH_RDI0, Q20_PATH_RDI1, Q20_PATH_PIX0, Q20_PATH_N };
static const struct q20_cap_ifc {
	const char *name;
	u32 rst;			/* ISPIF RST_CMD: strobed reset of the interface's CSID and VFE sides */
	u8 sel_shift;			/* INPUT_SEL field (CSID number) */
	u16 cid_reg;			/* CID mask */
	u8 cmd_shift;			/* INTF_CMD field of VC0 */
	u16 status_reg;			/* interface status (0xF = all VCs idle) */
	u16 irq_status, irq_mask;	/* ISPIF IRQ status/mask register of its SOF and overflow bits */
	u32 sof, ovf;
	u32 upd_s0, upd_s1;		/* VFE status bits that show the VFE got a frame start */
	u8 xbar;			/* XBAR select byte for WM0 */
} q20_cap_ifcs[Q20_PATH_N] = {
	{ "RDI0", 0x000000C1,  4, 0x014,  8, 0x028, 0x108, 0x100, 0x00492000, BIT(25), 0, BIT(26), 0xA0 },
	{ "RDI1", 0x00003001, 12, 0x03C, 24, 0x064, 0x114, 0x10C, 0x00492000, BIT(25), 0, BIT(27), 0xC0 },
	{ "PIX0", 0x00000019,  0, 0x010,  0, 0x024, 0x108, 0x100, 0x00000249, BIT(12), BIT(0) | BIT(5), 0, 0x60 },
};
static int q20_cap_path = Q20_PATH_PIX0;	/* for the next start (pix: the path that delivered frames on the phone) */
static int q20_cap_path_now;		/* of the running one */
#define Q20_IFC			(&q20_cap_ifcs[q20_cap_path_now])
#define Q10_VCS(i)		((i)->cmd_shift + 2 * q10_cam_vc)
#define ISPIF_GO(i)		((0xFFFFFFFFu & ~(3u << Q10_VCS(i))) | (1u << Q10_VCS(i)))
#define ISPIF_HALT(i)		((0xFFFFFFFFu & ~(3u << Q10_VCS(i))) | (2u << Q10_VCS(i)))
#define ISPIF_INTF_CMD_1	0x030
#define VFE_CAMIF_EFS		0x1E8	/* BB10 writes 0 */
#define VFE_CAMIF_FRAME		0x1EC
#define VFE_CAMIF_PIXELS	0x1F0
#define VFE_CAMIF_LINES		0x1F4
#define VFE_CAMIF_SKIP		0x1F8	/* skip patterns: BB10 0xFFFFFFFF (keep every pixel and line) */
#define VFE_CAMIF_IRQ_SUB	0x1FC
#define VFE_CAMIF_EPOCH		0x200
#define VFE_S0_CAMIF_SOF	BIT(0)
#define VFE_S1_CAMIF_ERROR	BIT(0)

/* line-based write master: wmline, or the pix path (BB10's raw snapshot) unless pixframe */
static bool q20_cap_wm_line(void)
{
	return Q20_VAR(WMLINE) || (q20_cap_path_now == Q20_PATH_PIX0 && !Q20_VAR(PIXFRAME));
}

/* ISPIF interface command; BB10 writes INTF_CMD_1 (RDI2's VCs) as 0x0000FFFF (no change) with each one */
static void q20_cap_ispif_cmd(u32 cmd)
{
	writel_relaxed(cmd, q20_cap.ispif + ISPIF_INTF_CMD);
	if (Q20_VAR(INTFCMD1))
		writel_relaxed(0x0000FFFF, q20_cap.ispif + ISPIF_INTF_CMD_1);
}

/*
 * CSID CID 0 decode: the RDI paths take the payload bytes (8-bit decode,
 * 0x13: the write master stores the MIPI-packed lines); the CAMIF needs real
 * 10-bit pixels, so the pix path uses BB10's viewfinder value 0x21 (10-bit
 * decode).  A phone test ran the pix path with 0x13: the CAMIF then saw 2015
 * one-byte "pixels" per 1612-pixel line.  "echo csid df8|df10|bb10" forces
 * a value, "echo csid auto" goes back to this choice.
 */
static bool q20_cap_cid_forced;

static u32 q20_cap_cid_now(void)
{
	if (q20_cap_cid_forced)
		return q20_cap_cid_cfg;
	return q10_cam_decode;
}

/* QCOM-packed RAW10 of the CAMIF raw output: 6 pixels per 64-bit word */
static u32 q20_cap_stride_qcom(u32 width)
{
	return ALIGN(width * 2, 16);
}

/* The layout V4L2 and the test node use: QCOM-packed on the pix path, MIPI RAW10 on the RDI paths */
static bool q20_cap_qcom(void)
{
	return q20_cap_path == Q20_PATH_PIX0;
}

static u32 q20_cap_mode_stride(const struct q20_cap_mode *m)
{
	return q20_cap_qcom() ? q20_cap_stride_qcom(m->width) : q20_cap_stride(m->width);
}

static u32 q20_cap_mode_size(const struct q20_cap_mode *m)
{
	return q20_cap_mode_stride(m) * m->height;
}

static u32 q20_cap_fourcc_now(u32 f)
{
	return f;
}

static u32 q20_cap_ispif_ctrl_found;
static bool q20_cap_ispif_ctrl_set;
#define Q20_VAR(v)	test_bit(Q20_VAR_##v, &q20_cap_var)

enum { Q20_BLK_VFE, Q20_BLK_CSID, Q20_BLK_PHY, Q20_BLK_ISPIF, Q20_BLK_SMMU };
static const char * const q20_cap_blk_name[] = { "VFE", "CSID", "CSIPHY", "ISPIF", "SMMU" };

/*
 * Before a block is touched: its branch clocks run (halt bits clear), its
 * power domain is on and its resets are released.  Clock controller reads
 * only, which never stall.  @why gets the reason.
 */
static bool q20_cap_ready(int blk, int n, char *why, size_t len)
{
	u32 vb = mm_r(MM_VEC_B), ve = mm_r(MM_VEC_E), vf = mm_r(MM_VEC_F), vi = mm_r(MM_VEC_I);
	u32 rax = mm_r(MM_RST_AXI), rah = mm_r(MM_RST_AHB), rco = mm_r(MM_RST_CORE);
	u32 gfs = mm_r(MM_GFS_VFE), misc = mm_r(MM_MISC_CC);
	const char *bad = NULL;

	switch (blk) {
	case Q20_BLK_VFE:
		if (!(gfs & BIT(8)) || (gfs & BIT(5)))
			bad = "power domain off or clamped";
		else if (vf & BIT(14))
			bad = "vfe_p halted";
		else if (vb & BIT(6))
			bad = "vfe clock halted";
		else if (ve & BIT(0))
			bad = "vfe_axi halted";
		else if (vb & BIT(8))
			bad = "csi_vfe halted";
		else if ((rco & (BIT(15) | BIT(24))) || (rah & BIT(0)) || (rax & BIT(9)))
			bad = "in reset";
		break;
	case Q20_BLK_CSID:
		if (vf & BIT(16))
			bad = "csi_p halted";
		else if (vb & BIT(q20_cap_csi_clk[n].halt_core))
			bad = "csi clock halted";
		else if ((rah & BIT(17)) || (rco & BIT(n ? 18 : 8)))
			bad = "in reset";
		break;
	case Q20_BLK_PHY:
		if (vf & BIT(16))
			bad = "csi_p halted";
		else if (vi & BIT(q20_cap_csi_clk[n].halt_phy))
			bad = "phy clock halted";
		else if (vi & BIT(q20_cap_csi_clk[n].halt_timer))
			bad = "phy timer halted";
		else if (rco & BIT(n ? 28 : 29))
			bad = "in reset";
		break;
	case Q20_BLK_ISPIF:
		if (vf & BIT(16))
			bad = "csi_p halted";
		else if ((misc & (MISC_PIX_EN | MISC_RDI_EN)) != (MISC_PIX_EN | MISC_RDI_EN) ||
			 (mm_r(MM_MISC_CC3) & MISC3_ISPIF_EN) != MISC3_ISPIF_EN)
			bad = "an ISPIF clock (csi_pix, csi_rdi, csi_pix1, csi_rdi1, csi_rdi2) off";
		else if ((rco & (BIT(26) | BIT(27) | BIT(30))) || (mm_r(MM_RST_CORE2) & 0x3))
			bad = "a pix/rdi clock in reset";
		else if ((vb & BIT(q20_cap_csi_clk[n].halt_core)) || (n == 1 && (vb & BIT(q20_cap_csi_clk[0].halt_core))))
			bad = "a CSI clock of the pix/rdi mux halted";
		break;
	case Q20_BLK_SMMU:
		if (vf & BIT(22))
			bad = "smmu_p halted";
		else if (ve & BIT(0))
			bad = "vfe_axi halted";
		break;
	}
	if (bad && why)
		snprintf(why, len, "%s%d not ready: %s (VEC_B 0x%08x E 0x%08x F 0x%08x I 0x%08x RST AXI 0x%x AHB 0x%x CORE 0x%x GFS 0x%x MISC 0x%x)",
			 q20_cap_blk_name[blk], n, bad, vb, ve, vf, vi, rax, rah, rco, gfs, misc);
	return !bad;
}

/* clock-local.c's rate change of an M/N root that is off: reset, MD, mode, NS, out of reset. */
static void q20_cap_rcg_rate(u32 cc, u32 md, u32 ns, u32 md_val, u32 ns_val, bool reset_in_cc)
{
	if (reset_in_cc)
		mm_set(cc, BIT(8));
	else
		mm_set(ns, NS_MND_RESET);
	mm_w(md_val, md);
	mm_w((mm_r(cc) & ~CC_MODE_MASK) | CC_MODE_DUAL, cc);
	if (reset_in_cc) {
		mm_w(ns_val, ns);
		mm_clr(cc, BIT(8));
	} else {
		mm_w(ns_val | NS_MND_RESET, ns);
		mm_clr(ns, NS_MND_RESET);
	}
}

/*
 * PLL2 (MM_PLL1) for the pll2 plan, while a camera is held: started only
 * when it is found off (MODE 0: nothing uses it; it has no vote register)
 * and its L, M, N and CONFIG still hold the values found at boot, which are
 * BB10's (L 29, M 17, N 27: 800 MHz from PXO).  Only MODE is written, in
 * the order the 8960 tree uses for this PLL: msm8960_clock_pre_init()
 * (clock-8960.c) replaces clk_ops_local_pll.enable with sr_pll_clk_enable()
 * (clock-pll.c): out of reset, 10 us, bypass off, 60 us, output on.  The
 * generic __pll_clk_enable_reg() order (bypass off first) is not what the
 * tree runs on 8960; with it PLL2 locked at the first start after BB10 and
 * not after our own stop (two phone tests).  "var pll2legacy 1" brings
 * that order back for a comparison.  The stop is clock-pll.c's
 * __pll_clk_disable_reg(), the tree's disable for this PLL.  Without the
 * lock the stream runs on the pll8 plan.
 */
#define Q20_PLL2_LOCK	(BIT(0) | BIT(16))

static int q20_cap_pll2_start(char *why, size_t len)
{
	u32 mode = mm_r(MM_PLL2_MODE), l = mm_r(MM_PLL2_L), m = mm_r(MM_PLL2_M), n = mm_r(MM_PLL2_N);
	u32 cfg = mm_r(MM_PLL2_CONFIG), tc = mm_r(MM_PLL2_TEST_CTL);
	bool legacy = Q20_VAR(PLL2LEGACY), on, was;
	int i, held, stale, rises, first;

	q20_cap_found.pll2_started = false;
	if (mode & 0xF) {
		snprintf(why, len, "PLL2 found in use (MODE 0x%x)", mode);
		return -EBUSY;
	}
	if (l != 29 || m != 17 || n != 27 || l != q20_cap_pll2_boot[1] || m != q20_cap_pll2_boot[2] ||
	    n != q20_cap_pll2_boot[3] || cfg != q20_cap_pll2_boot[4]) {
		snprintf(why, len, "PLL2 L/M/N/CONFIG %u/%u/%u/0x%x, not BB10's 29/17/27/0x%x found at boot",
			 l, m, n, cfg, q20_cap_pll2_boot[4]);
		return -EINVAL;
	}
	/*
	 * sr_pll_clk_enable()'s order and its 60 us lock time, then the lock in
	 * STATUS (bit 0 on the phone; bit 16, the vote-active bit of the voted
	 * PLLs, is accepted too), held for 50 us in a row, at most 5 ms; checked
	 * again after the output is on.  On the phone a second start read bit 0 set
	 * 3 us after the reset release and clear after the output went on; CSI0
	 * (an M/N root on PLL2) then did not start.  The bit is waited for to be
	 * clear before the start (it can linger), and a single reading of it is
	 * not taken as the lock.  How often the bit came and when it came first
	 * are logged: a bit that comes and goes is a transient lock, one that
	 * never comes is none at all.
	 */
	for (i = 0; i < 2000 && (mm_r(MM_PLL2_STATUS) & Q20_PLL2_LOCK); i++)
		udelay(1);
	stale = i;
	q20_cap_crumb("PLL2: %s (MODE 0x%x STATUS 0x%x TEST_CTL 0x%x, lock bit clear after %d us)",
		      legacy ? "bypass off, out of reset (legacy order)" : "out of reset, bypass off", mode,
		      mm_r(MM_PLL2_STATUS), tc, stale);
	mm_w(mode | (legacy ? BIT(1) : BIT(2)), MM_PLL2_MODE);	/* BYPASSNL first, or RESET_N first */
	udelay(10);
	mm_w(mode | BIT(1) | BIT(2), MM_PLL2_MODE);
	udelay(legacy ? 50 : 60);
	for (i = 0, held = 0, rises = 0, first = -1, was = false; i < 5000 && held < 50; i++) {
		on = !!(mm_r(MM_PLL2_STATUS) & Q20_PLL2_LOCK);
		if (on && !was && rises++ == 0)
			first = i;
		was = on;
		held = on ? held + 1 : 0;
		udelay(1);
	}
	if (held < 50) {
		u32 st = mm_r(MM_PLL2_STATUS);

		mm_w(mode, MM_PLL2_MODE);
		snprintf(why, len, "PLL2 not locked (held 50 us) 5 ms after %s (STATUS 0x%x, bit came %d times, first +%d us, TEST_CTL 0x%x): stopped, MODE 0x%x",
			 legacy ? "reset release" : "bypass off", st, rises, first, tc, mm_r(MM_PLL2_MODE));
		return -ETIMEDOUT;
	}
	if (stale >= 2000)
		udelay(200);	/* the bit never cleared: it says nothing; 4x clock-pll.c's lock time */
	mm_w(mode | 7, MM_PLL2_MODE);
	udelay(10);
	if (!(mm_r(MM_PLL2_STATUS) & Q20_PLL2_LOCK)) {
		u32 st = mm_r(MM_PLL2_STATUS);

		mm_w(mode, MM_PLL2_MODE);
		snprintf(why, len, "PLL2 lost its lock when its output went on (STATUS 0x%x): stopped", st);
		return -EIO;
	}
	q20_cap_found.pll2_started = true;
	q20_cap_note("PLL2 started (L 29 M 17 N 27 CONFIG 0x%x as found, %s): locked and held 50 us after %d us (bit came %d times, first +%d us), MODE 0x%x STATUS 0x%x",
		     cfg, legacy ? "legacy order" : "reset first", (legacy ? 50 : 60) + i, rises, first,
		     mm_r(MM_PLL2_MODE), mm_r(MM_PLL2_STATUS));
	return 0;
}

/*
 * PLL2 for a stream.  board-q20-gpu.c is asked first (mach/q20_gpu.h): when
 * it keeps PLL2 running for the GPU's clock, PLL2 is only looked at (output
 * on, locked, BB10's L, M and N) and used; q20_cap_pll2_off() then leaves
 * it alone.  The same when nobody in this kernel has started PLL2 and it
 * is found running all the same: BB10 hands the phone over that way when
 * its GPU, which it clocks from PLL2, was busy (one handoff 20 s after the
 * unlock; the GPU code then moved the GPU's clock to PLL8 and PLL2 ran on).
 * A PLL that runs locked with BB10's L, M, N and CONFIG gives the 800 MHz
 * the plan needs whoever else uses it, and using it writes nothing to it;
 * it is not stopped afterwards because this file cannot know that nothing
 * else runs from it (it has no vote register).  Before, such a stream fell
 * back to the pll8 plan, which delivered no frame for the 1640x926 mode.
 * Otherwise PLL2 is started as before, and the GPU code will not start it
 * until q20_cap_pll2_off() has stopped it.
 */
static int q20_cap_pll2_on(char *why, size_t len)
{
	int rc = q20_gpu_pll2_camera(true);

	q20_cap_found.pll2_started = false;
	q20_cap_found.pll2_shared = false;
	q20_cap_found.pll2_found_on = false;
	if (rc < 0) {
		snprintf(why, len, "the GPU code is starting PLL2 at this moment");
		return -EBUSY;
	}
	if (!rc) {
		u32 mode = mm_r(MM_PLL2_MODE), st = mm_r(MM_PLL2_STATUS);
		u32 l = mm_r(MM_PLL2_L), m = mm_r(MM_PLL2_M), n = mm_r(MM_PLL2_N);
		u32 cfg = mm_r(MM_PLL2_CONFIG);

		if ((mode & 0xF) == 7 && (st & Q20_PLL2_LOCK) && l == 29 && m == 17 && n == 27 &&
		    l == q20_cap_pll2_boot[1] && m == q20_cap_pll2_boot[2] && n == q20_cap_pll2_boot[3] &&
		    cfg == q20_cap_pll2_boot[4]) {
			q20_cap_found.pll2_shared = true;
			q20_cap_found.pll2_found_on = true;
			q20_cap_note("PLL2 found running, not started by this kernel (MODE 0x%x at boot, 0x%x now, STATUS 0x%x, L 29 M 17 N 27 CONFIG 0x%x): used as it is, not started and not stopped here",
				     q20_cap_pll2_boot[0], mode, st, cfg);
			return 0;
		}
	}
	if (rc > 0) {
		u32 mode = mm_r(MM_PLL2_MODE), st = mm_r(MM_PLL2_STATUS);
		u32 l = mm_r(MM_PLL2_L), m = mm_r(MM_PLL2_M), n = mm_r(MM_PLL2_N);

		if ((mode & 7) != 7 || !(st & Q20_PLL2_LOCK) || l != 29 || m != 17 || n != 27) {
			q20_gpu_pll2_camera(false);
			snprintf(why, len, "PLL2 is the GPU's (q20_gpu_mhz) but does not run locked at 800 MHz (MODE 0x%x STATUS 0x%x L/M/N %u/%u/%u)",
				 mode, st, l, m, n);
			return -EIO;
		}
		q20_cap_found.pll2_shared = true;
		q20_cap_note("PLL2 runs for the GPU's clock (q20_gpu_mhz): used as it is, not started and not stopped here (MODE 0x%x STATUS 0x%x)",
			     mode, st);
		return 0;
	}
	rc = q20_cap_pll2_start(why, len);
	if (rc)
		q20_gpu_pll2_camera(false);
	return rc;
}

static void q20_cap_pll2_off(void)
{
	int i;

	if (q20_cap_found.pll2_shared) {
		q20_cap_found.pll2_shared = false;
		q20_gpu_pll2_camera(false);
		q20_cap_note("PLL2 left running %s: MODE 0x%x, STATUS 0x%x",
			     q20_cap_found.pll2_found_on ? "as it was found" : "for the GPU's clock",
			     mm_r(MM_PLL2_MODE), mm_r(MM_PLL2_STATUS));
		q20_cap_found.pll2_found_on = false;
		return;
	}
	if (!q20_cap_found.pll2_started)
		return;
	mm_clr(MM_PLL2_MODE, 0xF);
	q20_cap_found.pll2_started = false;
	q20_gpu_pll2_camera(false);
	/* the lock bit lingers after the stop; the next start waits for it too */
	for (i = 0; i < 2000 && (mm_r(MM_PLL2_STATUS) & Q20_PLL2_LOCK); i++)
		udelay(1);
	q20_cap_note("PLL2 stopped: MODE 0x%x, STATUS 0x%x (lock bit clear after %d us), TEST_CTL 0x%x", mm_r(MM_PLL2_MODE),
		     mm_r(MM_PLL2_STATUS), i, mm_r(MM_PLL2_TEST_CTL));
}

/* footswitch-8x60.c's enable, with the VFE core, AHB and AXI clocks running */
static void q20_cap_gfs_on(void)
{
	mm_set(MM_RST_AXI, BIT(9));
	mm_set(MM_RST_AHB, BIT(0));
	mm_set(MM_RST_CORE, BIT(15));
	udelay(1);
	mm_set(MM_GFS_VFE, BIT(8));
	udelay(1);
	mm_clr(MM_GFS_VFE, BIT(5));
	mm_clr(MM_RST_CORE, BIT(15));
	mm_clr(MM_RST_AHB, BIT(0));
	mm_clr(MM_RST_AXI, BIT(9));
	mm_set(MM_VFE_CC2, BIT(31));
}

/* and its disable: retention off, resets, clamp, power off; resets back as found */
static void q20_cap_gfs_off(void)
{
	mm_clr(MM_VFE_CC2, BIT(31));
	mm_set(MM_RST_AXI, BIT(9));
	mm_set(MM_RST_AHB, BIT(0));
	mm_set(MM_RST_CORE, BIT(15));
	udelay(1);
	mm_set(MM_GFS_VFE, BIT(5));
	udelay(1);
	mm_clr(MM_GFS_VFE, BIT(8));
	mm_w((mm_r(MM_RST_CORE) & ~BIT(15)) | (q20_cap_found.rst_core & BIT(15)), MM_RST_CORE);
	mm_w((mm_r(MM_RST_AHB) & ~BIT(0)) | (q20_cap_found.rst_ahb & BIT(0)), MM_RST_AHB);
	mm_w((mm_r(MM_RST_AXI) & ~BIT(9)) | (q20_cap_found.rst_axi & BIT(9)), MM_RST_AXI);
	mm_w((mm_r(MM_VFE_CC2) & ~BIT(31)) | (q20_cap_found.cc2 & BIT(31)), MM_VFE_CC2);
}

/*
 * The VFE SMMU (nothing in this kernel touches it: devices-iommu.c and
 * msm_iommu.c return early on this board).  Context banks with translation
 * on would send the VFE's writes through QNX's page tables: switched off
 * here, as board-q20-display.c does for the MDP SMMUs.  vfe_axi and smmu_p
 * must run.  @fix false: read only.
 */
static int q20_cap_smmu(bool fix, char *out, size_t len)
{
	void __iomem *b = q20_cap.smmu;
	int cb, n = 0, on = 0;
	u32 s;

	n += scnprintf(out + n, len - n, "smmu: IDR 0x%08x CR 0x%08x ESR 0x%08x\n",
		       readl_relaxed(b + SMMU_IDR), readl_relaxed(b + SMMU_CR), readl_relaxed(b + SMMU_ESR));
	n += scnprintf(out + n, len - n, "smmu: M2VCBR mid 0..9: %08x %08x %08x %08x %08x %08x %08x %08x %08x %08x\n",
		       readl_relaxed(b + SMMU_M2VCBR(0)), readl_relaxed(b + SMMU_M2VCBR(1)),
		       readl_relaxed(b + SMMU_M2VCBR(2)), readl_relaxed(b + SMMU_M2VCBR(3)),
		       readl_relaxed(b + SMMU_M2VCBR(4)), readl_relaxed(b + SMMU_M2VCBR(5)),
		       readl_relaxed(b + SMMU_M2VCBR(6)), readl_relaxed(b + SMMU_M2VCBR(7)),
		       readl_relaxed(b + SMMU_M2VCBR(8)), readl_relaxed(b + SMMU_M2VCBR(9)));
	for (cb = 0; cb < 2; cb++) {
		s = readl_relaxed(b + SMMU_SCTLR(cb));
		n += scnprintf(out + n, len - n, "smmu: ctx %d SCTLR 0x%08x TTBR0 0x%08x FSR 0x%08x CBACR 0x%08x%s\n",
			       cb, s, readl_relaxed(b + SMMU_TTBR0(cb)), readl_relaxed(b + SMMU_FSR(cb)),
			       readl_relaxed(b + SMMU_CBACR(cb)), (s & SMMU_SCTLR_M) ? " TRANSLATION ON" : "");
		if (!(s & SMMU_SCTLR_M))
			continue;
		on++;
		if (!fix)
			continue;
		writel_relaxed(s & ~SMMU_SCTLR_M, b + SMMU_SCTLR(cb));
		mb();
		s = readl_relaxed(b + SMMU_SCTLR(cb));
		n += scnprintf(out + n, len - n, "smmu: ctx %d translation switched off: SCTLR 0x%08x\n", cb, s);
		if (s & SMMU_SCTLR_M)
			return -EIO;
	}
	n += scnprintf(out + n, len - n, "smmu: %d context(s) had translation on%s\n", on,
		       on ? (fix ? ", now off" : " (read only)") : ": the VFE writes by physical address");
	return 0;
}

/* "smmu": its two clocks on, the registers read, the clocks back as found. */
static int q20_cap_smmu_report(char *out, size_t len)
{
	u32 ahb = mm_r(MM_AHB_EN), maxi = mm_r(MM_MAXI_EN);
	int rc = 0;

	if (q20_cap.fe_on)
		return q20_cap_smmu(false, out, len);
	mm_set(MM_MAXI_EN, BIT(18));
	mm_set(MM_AHB_EN, BIT(15));
	if (!q20_cap_runs(MM_VEC_E, 0) || !q20_cap_runs(MM_VEC_F, 22)) {
		scnprintf(out, len, "smmu: vfe_axi or smmu_p does not run (VEC_E 0x%08x VEC_F 0x%08x): not read\n",
			  mm_r(MM_VEC_E), mm_r(MM_VEC_F));
		rc = -EIO;
	} else {
		q20_cap_smmu(false, out, len);
	}
	mm_w((mm_r(MM_AHB_EN) & ~BIT(15)) | (ahb & BIT(15)), MM_AHB_EN);
	mm_w((mm_r(MM_MAXI_EN) & ~BIT(18)) | (maxi & BIT(18)), MM_MAXI_EN);
	return rc;
}

static void q20_cap_clocks_report(char *out, size_t len)
{
	int n = 0, i;

	n += scnprintf(out + n, len - n, "clocks: plan %s; CSID CID0 cfg 0x%02x%s\n",
		       q20_cap_plans[q20_cap_plan_idx].name, q20_cap_cid_now(), q20_cap_cid_forced ? " (echo csid)" : " (by path)");
	n += scnprintf(out + n, len - n, "  PLL2 at boot: MODE 0x%08x L %u M %u N %u CONFIG 0x%08x\n",
		       q20_cap_pll2_boot[0], q20_cap_pll2_boot[1], q20_cap_pll2_boot[2], q20_cap_pll2_boot[3],
		       q20_cap_pll2_boot[4]);
	n += scnprintf(out + n, len - n, "  AHB_EN 0x%08x MAXI_EN 0x%08x MISC_CC 0x%08x MISC_CC3 0x%08x\n",
		       mm_r(MM_AHB_EN), mm_r(MM_MAXI_EN), mm_r(MM_MISC_CC), mm_r(MM_MISC_CC3));
	for (i = 0; i < 2; i++)
		n += scnprintf(out + n, len - n, "  CSI%d CC 0x%08x MD 0x%08x NS 0x%08x\n", i,
			       mm_r(q20_cap_csi_clk[i].cc), mm_r(q20_cap_csi_clk[i].md), mm_r(q20_cap_csi_clk[i].ns));
	n += scnprintf(out + n, len - n, "  CSIPHY timer CC 0x%08x MD 0x%08x NS 0x%08x\n",
		       mm_r(MM_PHYT_CC), mm_r(MM_PHYT_MD), mm_r(MM_PHYT_NS));
	n += scnprintf(out + n, len - n, "  VFE CC 0x%08x MD 0x%08x NS 0x%08x CC2 0x%08x GFS 0x%08x\n",
		       mm_r(MM_VFE_CC), mm_r(MM_VFE_MD), mm_r(MM_VFE_NS), mm_r(MM_VFE_CC2), mm_r(MM_GFS_VFE));
	n += scnprintf(out + n, len - n, "  SW_RESET AXI 0x%08x AHB 0x%08x CORE 0x%08x CORE2 0x%08x\n",
		       mm_r(MM_RST_AXI), mm_r(MM_RST_AHB), mm_r(MM_RST_CORE), mm_r(MM_RST_CORE2));
	n += scnprintf(out + n, len - n, "  halt VEC_B 0x%08x VEC_E 0x%08x VEC_F 0x%08x VEC_I 0x%08x\n",
		       mm_r(MM_VEC_B), mm_r(MM_VEC_E), mm_r(MM_VEC_F), mm_r(MM_VEC_I));
	n += scnprintf(out + n, len - n, "  PLL2 MODE 0x%08x L %u M %u N %u CONFIG 0x%08x STATUS 0x%08x; PLL8 status 0x%08x\n",
		       mm_r(MM_PLL2_MODE), mm_r(MM_PLL2_L), mm_r(MM_PLL2_M), mm_r(MM_PLL2_N),
		       mm_r(MM_PLL2_CONFIG), mm_r(MM_PLL2_STATUS), readl_relaxed(Q20_CAP_PLL8_STATUS));
	n += scnprintf(out + n, len - n, "  RPM status word 27 (MM fabric ports halted; VFE = bit 7) 0x%08x; words 88/89 (halt value/mask) request 0x%08x 0x%08x ack 0x%08x 0x%08x\n",
		       __raw_readl(MSM_RPM_BASE + 4 * 27),
		       __raw_readl(Q20_CAP_RPM_REQ(88)), __raw_readl(Q20_CAP_RPM_REQ(89)),
		       __raw_readl(Q20_CAP_RPM_ACK(88)), __raw_readl(Q20_CAP_RPM_ACK(89)));
}

static void q20_cap_fe_off(void);

/*
 * Clocks, the VFE power domain and the SMMU for camera @s; the VFE reset.
 * Refused unless the blocks are found off, as BB10 leaves them closed.
 */
static int q20_cap_fe_on(const struct q20_cap_sensor *s)
{
	const struct q20_cap_plan *p;
	int c = s->csid, i, rc = 0, vcam;
	char why[160];
	u32 v;

	if (q20_cap.fe_on)
		return 0;
	why[0] = 0;
	q20_cap_found.ahb = mm_r(MM_AHB_EN);
	q20_cap_found.maxi = mm_r(MM_MAXI_EN);
	q20_cap_found.misc = mm_r(MM_MISC_CC);
	q20_cap_found.misc3 = mm_r(MM_MISC_CC3);
	q20_cap_found.vfe_cc = mm_r(MM_VFE_CC);
	q20_cap_found.vfe_md = mm_r(MM_VFE_MD);
	q20_cap_found.vfe_ns = mm_r(MM_VFE_NS);
	q20_cap_found.phyt_cc = mm_r(MM_PHYT_CC);
	q20_cap_found.phyt_md = mm_r(MM_PHYT_MD);
	q20_cap_found.phyt_ns = mm_r(MM_PHYT_NS);
	q20_cap_found.csi = c;
	q20_cap_found.csi_cc = mm_r(q20_cap_csi_clk[c].cc);
	q20_cap_found.csi_md = mm_r(q20_cap_csi_clk[c].md);
	q20_cap_found.csi_ns = mm_r(q20_cap_csi_clk[c].ns);
	q20_cap_found.csi0_cc = mm_r(q20_cap_csi_clk[0].cc);
	q20_cap_found.csi0_md = mm_r(q20_cap_csi_clk[0].md);
	q20_cap_found.csi0_ns = mm_r(q20_cap_csi_clk[0].ns);
	q20_cap_found.csi0_on = false;
	q20_cap_found.gfs = mm_r(MM_GFS_VFE);
	q20_cap_found.cc2 = mm_r(MM_VFE_CC2);
	q20_cap_found.rst_axi = mm_r(MM_RST_AXI);
	q20_cap_found.rst_ahb = mm_r(MM_RST_AHB);
	q20_cap_found.rst_core = mm_r(MM_RST_CORE);
	q20_cap_found.rst_core2 = mm_r(MM_RST_CORE2);

	/* as BB10 leaves them closed (camera finder): everything of the camera off */
	if (q20_cap_found.gfs & BIT(8))
		snprintf(why, sizeof(why), "VFE power domain on (GFS 0x%x)", q20_cap_found.gfs);
	else if (q20_cap_found.vfe_cc & (CC_BRANCH | CC_ROOT | BIT(12)))
		snprintf(why, sizeof(why), "VFE clock running (CC 0x%x)", q20_cap_found.vfe_cc);
	else if (q20_cap_found.csi_cc & (CC_BRANCH | CC_ROOT | CSI_CC_PHY))
		snprintf(why, sizeof(why), "CSI%d clock running (CC 0x%x)", c, q20_cap_found.csi_cc);
	else if (c == 1 && (q20_cap_found.csi0_cc & (CC_BRANCH | CC_ROOT | CSI_CC_PHY)))
		snprintf(why, sizeof(why), "CSI0 clock running (CC 0x%x)", q20_cap_found.csi0_cc);
	else if (q20_cap_found.phyt_cc & (CC_ROOT | q20_cap_csi_clk[c].timer_en))
		snprintf(why, sizeof(why), "CSIPHY timer running (CC 0x%x)", q20_cap_found.phyt_cc);
	else if (q20_cap_found.misc & (MISC_PIX_EN | MISC_RDI_EN))
		snprintf(why, sizeof(why), "CSI pix/rdi clocks running (MISC_CC 0x%x)", q20_cap_found.misc);
	else if (q20_cap_found.misc3 & (MISC3_ISPIF_EN | MISC3_SEL))
		snprintf(why, sizeof(why), "CSI pix1/rdi1/rdi2 clocks running or switched (MISC_CC3 0x%x)", q20_cap_found.misc3);
	else if (!(readl_relaxed(Q20_CAP_PLL8_STATUS) & BIT(16)))
		snprintf(why, sizeof(why), "PLL8 not active");
	if (why[0]) {
		snprintf(q20_cap.last_err, sizeof(q20_cap.last_err), "front end refused: %s", why);
		q20_cap_note("front end refused: %s", why);
		return -EBUSY;
	}
	q20_cap_plan_now = q20_cap.plan_force >= 0 ? q20_cap.plan_force : q20_cap_plan_idx;
	q20_cap_crumb("front end: found AHB_EN 0x%x MAXI_EN 0x%x MISC_CC 0x%x GFS 0x%x RST AXI 0x%x AHB 0x%x CORE 0x%x CORE2 0x%x; plan %s",
		      q20_cap_found.ahb, q20_cap_found.maxi, q20_cap_found.misc, q20_cap_found.gfs,
		      q20_cap_found.rst_axi, q20_cap_found.rst_ahb, q20_cap_found.rst_core, q20_cap_found.rst_core2,
		      q20_cap_plans[q20_cap_plan_now].pll2 ? "pll2" : "pll8");
	if (q20_cap_plans[q20_cap_plan_now].pll2 && q20_cap_pll2_on(why, sizeof(why))) {
		q20_cap_note("%s: this stream runs on PLL8 alone", why);
		pr_info("q10: cam: %s: this stream runs on PLL8 alone\n", why);
		why[0] = 0;
		q20_cap_plan_now = 0;
	}
	p = &q20_cap_plans[q20_cap_plan_now];
	vcam = Q20_VAR(VFEFAST) ? Q20_CAM_REAR : s->cam;
	if (!p->pll2 && s->cam == Q20_CAM_FRONT) {
		/*
		 * On the phone, at 85.33 MHz the CSID lost 2 of every 27 bytes of the A2030's
		 * single lane (tools/camera-probe/mipi-phase.py); BB10 runs CSI at 177.78
		 * MHz (pll2).
		 */
		q20_cap_note("front on PLL8: CSI 85.33 MHz is slower than the A2030's lane (about 92 MB/s): bytes will be lost");
		pr_warn("q10: cam: front on PLL8: CSI 85.33 MHz is slower than the A2030's lane: bytes will be lost\n");
	}
	q20_cap.fe_on = true;	/* from here fe_off undoes what is on */

	/* AHB (register access) and AXI (bus) clocks */
	q20_cap_crumb("clocks: csi_p, vfe_p, smmu_p, vfe_axi on");
	mm_set(MM_AHB_EN, BIT(7) | BIT(13) | BIT(15));
	mm_set(MM_MAXI_EN, BIT(18));
	if (!q20_cap_runs(MM_VEC_F, 16) || !q20_cap_runs(MM_VEC_F, 14) ||
	    !q20_cap_runs(MM_VEC_F, 22) || !q20_cap_runs(MM_VEC_E, 0)) {
		snprintf(why, sizeof(why), "AHB/AXI clocks do not run (VEC_E 0x%x VEC_F 0x%x)",
			 mm_r(MM_VEC_E), mm_r(MM_VEC_F));
		goto fail;
	}
	/* VFE core clock, then its power domain */
	q20_cap_crumb("clocks: VFE core NS 0x%08x MD 0x%08x on", p->vfe_ns[vcam], p->vfe_md[vcam]);
	q20_cap_rcg_rate(MM_VFE_CC, MM_VFE_MD, MM_VFE_NS, p->vfe_md[vcam], p->vfe_ns[vcam], false);
	mm_set(MM_VFE_CC, CC_MND);
	mm_set(MM_VFE_CC, CC_ROOT);
	mm_set(MM_VFE_CC, CC_BRANCH);
	if (!q20_cap_runs(MM_VEC_B, 6)) {
		snprintf(why, sizeof(why), "VFE clock does not run (CC 0x%x VEC_B 0x%x)", mm_r(MM_VFE_CC),
			 mm_r(MM_VEC_B));
		goto fail;
	}
	q20_cap_crumb("VFE footswitch on, VFE resets released");
	q20_cap_gfs_on();
	/* CSI receiver clock and its PHY branch */
	q20_cap_crumb("clocks: CSI%d and CSIPHY timer NS 0x%08x MD 0x%08x on", c, p->csi_ns, p->csi_md);
	q20_cap_rcg_rate(q20_cap_csi_clk[c].cc, q20_cap_csi_clk[c].md, q20_cap_csi_clk[c].ns,
			 p->csi_md, p->csi_ns, false);
	mm_set(q20_cap_csi_clk[c].cc, CC_MND);
	mm_set(q20_cap_csi_clk[c].cc, CC_ROOT);
	mm_set(q20_cap_csi_clk[c].cc, CC_BRANCH | CSI_CC_PHY);
	/* CSIPHY timer */
	q20_cap_rcg_rate(MM_PHYT_CC, MM_PHYT_MD, MM_PHYT_NS, p->csi_md, p->csi_ns, true);
	mm_set(MM_PHYT_CC, CC_MND);
	mm_set(MM_PHYT_CC, CC_ROOT);
	mm_set(MM_PHYT_CC, q20_cap_csi_clk[c].timer_en);
	if (!q20_cap_runs(MM_VEC_B, q20_cap_csi_clk[c].halt_core) ||
	    !q20_cap_runs(MM_VEC_I, q20_cap_csi_clk[c].halt_phy) ||
	    !q20_cap_runs(MM_VEC_I, q20_cap_csi_clk[c].halt_timer)) {
		snprintf(why, sizeof(why), "CSI%d clocks do not run (VEC_B 0x%x VEC_I 0x%x)", c,
			 mm_r(MM_VEC_B), mm_r(MM_VEC_I));
		goto fail;
	}
	/*
	 * The pix/rdi clock muxes (MISC_CC) pick CSI0 or CSI1, glitch-free: both
	 * inputs must run while one switches (clock-8960.c pix_rdi_clk_set_rate
	 * turns on csi0, csi1 and csi2 for it).  For the front, CSI0 runs too,
	 * at the same rate, for as long as the mux points at CSID1 (BB10 runs
	 * CSI0 with the front viewfinder as well).  The CSI2 selects
	 * (MISC_CC3) stay 0.
	 */
	if (c == 1) {
		q20_cap_crumb("clocks: CSI0 on as well, for the pix/rdi mux");
		q20_cap_rcg_rate(q20_cap_csi_clk[0].cc, q20_cap_csi_clk[0].md, q20_cap_csi_clk[0].ns,
				 p->csi_md, p->csi_ns, false);
		mm_set(q20_cap_csi_clk[0].cc, CC_MND);
		mm_set(q20_cap_csi_clk[0].cc, CC_ROOT);
		mm_set(q20_cap_csi_clk[0].cc, CC_BRANCH);
		q20_cap_found.csi0_on = true;
		if (!q20_cap_runs(MM_VEC_B, q20_cap_csi_clk[0].halt_core)) {
			/* Seen once on the phone after a PLL2 restart; the root is set up again, once */
			q20_cap_crumb("clocks: CSI0 does not run (VEC_B 0x%x, PLL2 MODE 0x%x STATUS 0x%x): its root again",
				      mm_r(MM_VEC_B), mm_r(MM_PLL2_MODE), mm_r(MM_PLL2_STATUS));
			mm_clr(q20_cap_csi_clk[0].cc, CC_BRANCH);
			mm_clr(q20_cap_csi_clk[0].cc, CC_ROOT);
			mm_clr(q20_cap_csi_clk[0].cc, CC_MND);
			udelay(10);
			q20_cap_rcg_rate(q20_cap_csi_clk[0].cc, q20_cap_csi_clk[0].md, q20_cap_csi_clk[0].ns,
					 p->csi_md, p->csi_ns, false);
			mm_set(q20_cap_csi_clk[0].cc, CC_MND);
			mm_set(q20_cap_csi_clk[0].cc, CC_ROOT);
			mm_set(q20_cap_csi_clk[0].cc, CC_BRANCH);
		}
		if (!q20_cap_runs(MM_VEC_B, q20_cap_csi_clk[0].halt_core)) {
			snprintf(why, sizeof(why), "CSI0 clock does not run (VEC_B 0x%x, CC 0x%x, PLL2 MODE 0x%x STATUS 0x%x)",
				 mm_r(MM_VEC_B), mm_r(q20_cap_csi_clk[0].cc), mm_r(MM_PLL2_MODE), mm_r(MM_PLL2_STATUS));
			goto fail;
		}
	}
	q20_cap_crumb("clocks: the five pix/rdi muxes to CSID%d, the five ISPIF clocks on (msm_ispif.c 8960 list); csi_vfe on", c);
	/* csi_pix1 (b8), csi_rdi1 (b0), csi_rdi2 (b4) from CSID1 as well for the front; CSI2 selects 0 */
	mm_w((mm_r(MM_MISC_CC3) & ~MISC3_SEL) | (c == 1 ? BIT(8) | BIT(4) | BIT(0) : 0), MM_MISC_CC3);
	udelay(1);
	mm_w((mm_r(MM_MISC_CC) & ~(MISC_PIX_SEL1 | MISC_RDI_SEL1)) |
	     (c == 1 ? MISC_PIX_SEL1 | MISC_RDI_SEL1 : 0), MM_MISC_CC);
	udelay(1);
	mm_set(MM_MISC_CC, MISC_PIX_EN | MISC_RDI_EN);
	mm_set(MM_MISC_CC3, MISC3_ISPIF_EN);
	if (q20_cap_found.rst_core2 & 0x3) {
		/* csi_rdi1/csi_rdi2 found in reset (SW_RESET_CORE2 b1/b0): released, put back at the stop */
		q20_cap_crumb("clocks: SW_RESET_CORE2 0x%x: csi_rdi1/rdi2 out of reset", q20_cap_found.rst_core2);
		mm_clr(MM_RST_CORE2, 0x3);
	}
	udelay(10);
	mm_set(MM_VFE_CC, BIT(12));
	if (!q20_cap_runs(MM_VEC_B, 8)) {
		snprintf(why, sizeof(why), "csi_vfe does not run (VEC_B 0x%x)", mm_r(MM_VEC_B));
		goto fail;
	}
	if (!q20_cap_ready(Q20_BLK_VFE, 0, why, sizeof(why)))
		goto fail;
	q20_cap_crumb("VFE: version read");
	v = vfe_r(VFE_HW_VERSION);
	if (v != 0x3030B && v != VFE_HW_VFE33) {
		snprintf(why, sizeof(why), "VFE version 0x%x, not VFE32 (0x3030b) or VFE33 (0x30408)", v);
		goto fail;
	}
	q20_cap_found.vfe_version = v;
	if (!q20_cap_rdi_reg_forced)
		q20_cap_rdi_reg = v == VFE_HW_VFE33 ? VFE33_RDI0_CFG : VFE_PIXEL_IF_CFG;
	if (!q20_cap_ready(Q20_BLK_SMMU, 0, why, sizeof(why)))
		goto fail;
	q20_cap_crumb("VFE SMMU: read (and translation off if on)");
	rc = q20_cap_smmu(true, q20_cap_info, sizeof(q20_cap_info));
	{
		char *l = q20_cap_info, *e;

		while (*l && (e = strchr(l, '\n'))) {
			*e = 0;
			pr_info("q10: cam: %s\n", l);
			*e = '\n';
			l = e + 1;
		}
	}
	if (rc) {
		snprintf(why, sizeof(why), "VFE SMMU translation stays on");
		goto fail;
	}
	q20_cap_crumb("VFE: reset 0x3ff (AXI_STATUS 0x%x)", vfe_r(VFE_AXI_STATUS));
	/* VFE reset (msm_vfe32.c axi_reset), the ack polled */
	vfe_w(0, VFE_IRQ_MASK_0);
	vfe_w(0, VFE_IRQ_MASK_1);
	vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_0);
	vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_1);
	vfe_w(1, VFE_IRQ_CMD);
	vfe_w(VFE_S1_RESET_ACK, VFE_IRQ_MASK_1);
	mb();
	vfe_w(0x3FF, VFE_GLOBAL_RESET);
	mb();
	for (i = 0; i < 500; i++) {
		if (vfe_r(VFE_IRQ_STATUS_1) & VFE_S1_RESET_ACK)
			break;
		udelay(100);
	}
	vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_0);
	vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_1);
	vfe_w(1, VFE_IRQ_CMD);
	vfe_w(0, VFE_IRQ_MASK_1);
	mb();
	if (i == 500) {
		snprintf(why, sizeof(why), "VFE reset not acknowledged in 50 ms");
		goto fail;
	}
	vfe_w(0x7FFF, VFE_BUS_CMD);
	mb();
	q20_cap_note("front end on: %s; VFE 0x%x reset in %d us; %s", p->name, v, i * 100,
		     q20_cap_info[0] ? "SMMU read (see report)" : "");
	return 0;
fail:
	snprintf(q20_cap.last_err, sizeof(q20_cap.last_err), "front end: %s", why);
	q20_cap_note("front end failed: %s", why);
	q20_cap_fe_off();
	return -EIO;
}

/* Everything of fe_on off and back to the values found (only what fe_on turned on). */
static void q20_cap_fe_off(void)
{
	int c = q20_cap_found.csi;

	if (!q20_cap.fe_on)
		return;
	q20_cap_crumb("front end off: csi_vfe, csi_pix, csi_rdi off, mux back as found");
	mm_clr(MM_VFE_CC, BIT(12));
	mm_clr(MM_MISC_CC, MISC_PIX_EN | MISC_RDI_EN);
	mm_clr(MM_MISC_CC3, MISC3_ISPIF_EN);
	mm_w((mm_r(MM_RST_CORE2) & ~0x3) | (q20_cap_found.rst_core2 & 0x3), MM_RST_CORE2);
	udelay(1);
	/* the muxes switch back while CSI0 and CSI1 still run */
	mm_w((mm_r(MM_MISC_CC3) & ~(MISC3_SEL | MISC3_ISPIF_EN)) |
	     (q20_cap_found.misc3 & (MISC3_SEL | MISC3_ISPIF_EN)), MM_MISC_CC3);
	udelay(1);
	mm_w((mm_r(MM_MISC_CC) & ~(MISC_PIX_SEL1 | MISC_RDI_SEL1 | MISC_PIX_EN | MISC_RDI_EN)) |
	     (q20_cap_found.misc & (MISC_PIX_SEL1 | MISC_RDI_SEL1 | MISC_PIX_EN | MISC_RDI_EN)), MM_MISC_CC);
	udelay(1);
	if (q20_cap_found.csi0_on) {
		mm_clr(q20_cap_csi_clk[0].cc, CC_BRANCH);
		mm_clr(q20_cap_csi_clk[0].cc, CC_ROOT);
		mm_clr(q20_cap_csi_clk[0].cc, CC_MND);
		mm_w(q20_cap_found.csi0_md, q20_cap_csi_clk[0].md);
		mm_w(q20_cap_found.csi0_ns, q20_cap_csi_clk[0].ns);
		mm_w(q20_cap_found.csi0_cc, q20_cap_csi_clk[0].cc);
		q20_cap_found.csi0_on = false;
	}
	q20_cap_crumb("front end off: CSI and CSIPHY timer clocks off");
	mm_clr(MM_PHYT_CC, q20_cap_csi_clk[c].timer_en);
	mm_clr(MM_PHYT_CC, CC_ROOT);
	mm_clr(MM_PHYT_CC, CC_MND);
	mm_w(q20_cap_found.phyt_md, MM_PHYT_MD);
	mm_w(q20_cap_found.phyt_ns, MM_PHYT_NS);
	mm_w(q20_cap_found.phyt_cc, MM_PHYT_CC);
	mm_clr(q20_cap_csi_clk[c].cc, CC_BRANCH | CSI_CC_PHY);
	mm_clr(q20_cap_csi_clk[c].cc, CC_ROOT);
	mm_clr(q20_cap_csi_clk[c].cc, CC_MND);
	mm_w(q20_cap_found.csi_md, q20_cap_csi_clk[c].md);
	mm_w(q20_cap_found.csi_ns, q20_cap_csi_clk[c].ns);
	mm_w(q20_cap_found.csi_cc, q20_cap_csi_clk[c].cc);
	q20_cap_crumb("front end off: VFE footswitch off, VFE clocks off");
	if (mm_r(MM_GFS_VFE) & BIT(8))
		q20_cap_gfs_off();
	mm_clr(MM_VFE_CC, CC_BRANCH);
	mm_clr(MM_VFE_CC, CC_ROOT);
	mm_clr(MM_VFE_CC, CC_MND);
	mm_w(q20_cap_found.vfe_md, MM_VFE_MD);
	mm_w(q20_cap_found.vfe_ns, MM_VFE_NS);
	mm_w(q20_cap_found.vfe_cc, MM_VFE_CC);
	mm_w((mm_r(MM_MAXI_EN) & ~BIT(18)) | (q20_cap_found.maxi & BIT(18)), MM_MAXI_EN);
	mm_w((mm_r(MM_AHB_EN) & ~(BIT(7) | BIT(13) | BIT(15))) |
	     (q20_cap_found.ahb & (BIT(7) | BIT(13) | BIT(15))), MM_AHB_EN);
	q20_cap_pll2_off();
	q20_cap.fe_on = false;
	q20_cap_note("front end off");
}

/* ---- the receiver ----------------------------------------------------------------- */

static irqreturn_t q20_cap_irq(int irq, void *d);

/* BB10's settle count (at 177.78 MHz) for the plan's timer, rounded up: the same time */
static u8 q20_cap_settle(const struct q20_cap_sensor *s)
{
	return DIV_ROUND_UP(q10_cam_settle * q20_cap_plans[q20_cap_plan_now].timer_khz, 177780);
}

/* The CSID start as BB10 does it, with the CID 0 configuration chosen above */
static void q20_cap_csid_on(const struct q20_cap_sensor *s)
{
	void __iomem *b = q20_cap.csid[s->csid];
	u32 off;

	writel_relaxed(0xFFFFFFFF, b + 0x008);
	mb();
	udelay(1);
	writel_relaxed(0x00000001, b + 0x008);
	writel_relaxed(q10_cam_core, b + 0x004);
	for (off = 0x00C; off <= 0x018; off += 4)
		writel_relaxed(off == 0x00C + 4 * q10_cam_vc ? q10_cam_dt : 0, b + off);
	for (off = 0x01C; off <= 0x058; off += 4)
		writel_relaxed(off == 0x01C + 16 * q10_cam_vc ? q20_cap_cid_now() : 0, b + off);
	writel_relaxed(0xFFFFFFFF, b + 0x05C);	/* status bits, for the report (its interrupt line is not used) */
	writel_relaxed(0x7FFFFFFF, b + 0x060);
	mb();
}

static void q20_cap_csid_off(int csid)
{
	void __iomem *b = q20_cap.csid[csid];

	writel_relaxed(0xFFFFFFFF, b + 0x008);
	mb();
	udelay(1);
	writel_relaxed(0x00000001, b + 0x008);
	mb();
}

/* BB10's CSIPHY start: all four data lanes and the clock lane, the settle count of the plan */
static void q20_cap_phy_on(const struct q20_cap_sensor *s)
{
	void __iomem *b = q20_cap.phy[s->phy];
	u8 settle = q20_cap_settle(s);
	int n;

	writel_relaxed(1, b + 0x140);
	mb();
	udelay(1);
	writel_relaxed(0, b + 0x140);
	for (n = 0; n < 4; n++) {
		writel_relaxed(0x00, b + 0x40 * n + 0x00);
		writel_relaxed(0x5F, b + 0x40 * n + 0x04);
		writel_relaxed(settle, b + 0x40 * n + 0x08);
		writel_relaxed(0x05, b + 0x40 * n + 0x0C);
		writel_relaxed(0x22, b + 0x40 * n + 0x10);
	}
	writel_relaxed(0x00, b + 0x100);
	writel_relaxed(0x1F, b + 0x104);
	writel_relaxed(settle, b + 0x108);
	writel_relaxed(0xFF, b + 0x10C);
	writel_relaxed(0x52, b + 0x110);
	writel_relaxed(s->phy_pwr, b + 0x144);
	writel_relaxed(0x01, b + 0x1E0);
	mb();
}

static void q20_cap_phy_off(int phy)
{
	void __iomem *b = q20_cap.phy[phy];

	writel_relaxed(1, b + 0x140);
	mb();
	udelay(1);
	writel_relaxed(0, b + 0x140);
	writel_relaxed(0, b + 0x144);
	mb();
}

/* WM0 address of @slot (0 ping, 1 pong); irq_lock or the receiver stopped */
static void q20_cap_wm_addr(int slot, dma_addr_t a)
{
	vfe_w((u32)a, slot ? VFE_WM0_PONG : VFE_WM0_PING);
	wmb();
}

/* No further frame into memory: WM0 off at the next frame boundary */
static void q20_cap_wm_disable(void)
{
	vfe_w(0, VFE_WM0_CFG);
	if (q20_cap_camif_on) {
		vfe_w(0x6, VFE_CAMIF_CMD);	/* camera_v2: 6 = stop now (the AXI halt and reset follow) */
		q20_cap_camif_on = false;
	}
	vfe_w(Q20_VAR(REGALL) ? 0xF : VFE_REG_UPDATE_RDI0, VFE_REG_UPDATE);
	wmb();
}

static int q20_cap_rx_start(const struct q20_cap_sensor *s, const struct q20_cap_mode *m,
			    dma_addr_t a0, dma_addr_t a1)
{
	u32 bytes = m->width * 2;	/* the CAMIF sees one 8-bit "pixel" per byte */
	u32 wpl = DIV_ROUND_UP(bytes, 4), st = 0;
	const struct q20_cap_ifc *ifc = Q20_IFC;
	unsigned long flags;
	char why[220];
	int rc, i;

	if (!q20_cap_ready(Q20_BLK_CSID, s->csid, why, sizeof(why)))
		goto refused;
	q20_cap_crumb("CSID%d: reset, core 0x%08x, CID0, cfg 0x%02x", s->csid, q10_cam_core, q20_cap_cid_now());
	q20_cap_csid_on(s);
	if (!q20_cap_ready(Q20_BLK_PHY, s->phy, why, sizeof(why)))
		goto refused_csid;
	q20_cap_crumb("CSIPHY%d: reset, lanes, settle %u, power 0x%02x", s->phy, q20_cap_settle(s), s->phy_pwr);
	q20_cap_phy_on(s);
	/* ISPIF: reset the interface, CSID -> it, CID 0 (no ISPIF interrupt is requested) */
	if (!q20_cap_ready(Q20_BLK_ISPIF, s->csid, why, sizeof(why)))
		goto refused_phy;
	q20_cap_path_now = q20_cap_path;
	ifc = Q20_IFC;
	q20_cap_crumb("ISPIF: %s reset 0x%x, reset-done polled", ifc->name, Q20_VAR(BB10RST) ? 0x1FF : ifc->rst);
	writel_relaxed(ISPIF_S_RESET_DONE | (ifc->irq_mask == ISPIF_IRQ_MASK ? ifc->sof | ifc->ovf : 0),
		       q20_cap.ispif + ISPIF_IRQ_MASK);
	writel_relaxed(ifc->irq_mask == ISPIF_IRQ_MASK_1 ? ifc->sof | ifc->ovf : 0, q20_cap.ispif + ISPIF_IRQ_MASK_1);
	writel_relaxed(0, q20_cap.ispif + ISPIF_IRQ_MASK_2);
	writel_relaxed(Q20_VAR(BB10RST) ? 0x1FF : ifc->rst, q20_cap.ispif + ISPIF_RST_CMD);
	mb();
	for (i = 0; i < 100; i++) {
		usleep_range(100, 120);
		st = readl_relaxed(q20_cap.ispif + ISPIF_IRQ_STATUS);
		if (st & ISPIF_S_RESET_DONE)
			break;
	}
	writel_relaxed(st, q20_cap.ispif + ISPIF_IRQ_CLEAR);
	writel_relaxed(readl_relaxed(q20_cap.ispif + ISPIF_IRQ_STATUS_1), q20_cap.ispif + ISPIF_IRQ_CLEAR_1);
	writel_relaxed(1, q20_cap.ispif + ISPIF_GLOBAL_CLEAR);
	mb();
	if (!(st & ISPIF_S_RESET_DONE)) {
		snprintf(why, sizeof(why), "ISPIF %s reset not done in 10 ms (status 0x%08x): a clock of its path does not run",
			 ifc->name, st);
		goto refused_phy;
	}
	q20_cap_crumb("ISPIF: reset done after about %d us; CSID%d -> %s, CID 0", (i + 1) * 110, s->csid, ifc->name);
	writel_relaxed((readl_relaxed(q20_cap.ispif + ISPIF_INPUT_SEL) & ~(3u << ifc->sel_shift)) |
		       (s->csid << ifc->sel_shift), q20_cap.ispif + ISPIF_INPUT_SEL);
	writel_relaxed(1 << 4 * q10_cam_vc, q20_cap.ispif + ifc->cid_reg);
	if (Q20_VAR(ISPIFCTRL)) {
		q20_cap_ispif_ctrl_found = readl_relaxed(q20_cap.ispif + ISPIF_CTRL);
		q20_cap_crumb("ISPIF: CTRL 0x%x -> 0x40 (msm_ispif.c)", q20_cap_ispif_ctrl_found);
		writel_relaxed(0x40, q20_cap.ispif + ISPIF_CTRL);
		q20_cap_ispif_ctrl_set = true;
	}
	mb();
	q20_cap_note("receiver: CSID%d core 0x%08x CID0 cfg 0x%02x, CSIPHY%d settle %u, ISPIF %s, reset status 0x%08x (reset done)",
		     s->csid, q10_cam_core, q20_cap_cid_now(), s->phy, q20_cap_settle(s), ifc->name, st);

	if (Q20_VAR(ISPIFFIRST)) {
		/* BB10's order: the ISPIF interface starts before the VFE */
		q20_cap_crumb("ISPIF: %s go 0x%08x at the next frame boundary (before the VFE set-up)", ifc->name,
			      ISPIF_GO(ifc));
		q20_cap_ispif_cmd(ISPIF_GO(ifc));
		mb();
	}

	/* VFE: RDI0 -> WM0, ping/pong (rx only: no write master) */
	if (!q20_cap_ready(Q20_BLK_VFE, 0, why, sizeof(why)))
		goto refused_phy;
	q20_cap_crumb("VFE: %s set-up, variants 0x%lx (VFE 0x%x)%s", ifc->name, q20_cap_var, q20_cap_found.vfe_version,
		      q20_cap.rx_only ? ", no write master" : "");
	vfe_w(0x07FFFFFF, VFE_CGC_OVERRIDE);
	if (Q20_VAR(BB10BUS)) {
		vfe_w(0, VFE_BUS_WR_SKIP);
		vfe_w(0x82AAA771, VFE_BUS_CFG);
		vfe_w(0x00001000, VFE_BUS_IO_FORMAT);
	} else {
		vfe_w(0x9, VFE_BUS_CFG);
		vfe_w(0, VFE_BUS_IO_FORMAT);
	}
	if (q20_cap_path_now == Q20_PATH_PIX0) {
		/* camera_v2 msm_vfe32_cfg_camif / update_camif_state: the whole frame, CAMIF raw out (b7), no pipeline */
		/* BB10's raw snapshot set-up, for 1612x1208 */
		vfe_w(0x14, VFE_MODULE_CFG);
		vfe_w(0, VFE_CFG);
		vfe_w(0, VFE_CAMIF_EFS);
		vfe_w(m->height << 16 | bytes, VFE_CAMIF_FRAME);
		vfe_w(bytes - 1, VFE_CAMIF_PIXELS);
		vfe_w(m->height - 1, VFE_CAMIF_LINES);
		vfe_w(Q20_VAR(SKIP0) ? 0 : 0xFFFFFFFF, VFE_CAMIF_SKIP);
		vfe_w(0, VFE_CAMIF_IRQ_SUB);
		vfe_w(0, VFE_CAMIF_EPOCH);
		vfe_w(0x80, VFE_CAMIF_CFG);
		vfe_w(0, VFE_BUS_IO_FORMAT);	/* CAMIF raw 8 bits per pixel */
	} else if (Q20_VAR(CAMIF)) {
		vfe_w(0x14, VFE_MODULE_CFG);
		vfe_w(0, VFE_CFG);
		vfe_w(0x40, VFE_CAMIF_CFG);
	}
	vfe_w(Q20_VAR(COMP) ? 0x1 : 0, VFE_IRQ_COMP_MASK);
	if (q20_cap_path_now == Q20_PATH_RDI1) {
		/* BB10's RDI words: RDI1 word at 0x734, its frame-based bit 17 in 0x6FC */
		vfe_w(0x00000003 | (Q20_VAR(WMLINE) ? 0 : BIT(17) | BIT(18)), VFE_PIXEL_IF_CFG);
		vfe_w(0x30000004, VFE33_RDI0_CFG);					/* CID 0, on */
		vfe_w(0x60000000, VFE_RDI2_CFG);
	} else if (q20_cap_path_now == Q20_PATH_PIX0) {
		vfe_w(0x00000003, VFE_PIXEL_IF_CFG);	/* CAMIF input 3 as BB10's viewfinder, RDIs off */
		vfe_w(0x30000000, VFE33_RDI0_CFG);
		vfe_w(0x60000000, VFE_RDI2_CFG);
	} else if (Q20_VAR(BB10RDI)) {
		vfe_w(0x00000007 | (Q20_VAR(WMLINE) ? 0 : BIT(16)), VFE_PIXEL_IF_CFG);	/* CID 0 */
		vfe_w(0x30000000, VFE33_RDI0_CFG);					/* BB10: RDI1, off */
		vfe_w(0x60000000, VFE_RDI2_CFG);					/* BB10: RDI2, off */
	} else {
		vfe_w((vfe_r(q20_cap_rdi_reg) & (q20_cap_rdi_reg == VFE_PIXEL_IF_CFG ? 0x3 : 0x70003)) | 0x00010004,
		      q20_cap_rdi_reg);
	}
	if (Q20_VAR(AXICFG))
		vfe_w(0x80000000, VFE_AXI_CFG);
	if (q20_cap_path_now == Q20_PATH_PIX0)
		wpl = DIV_ROUND_UP(bytes, 8);
	if (!q20_cap.rx_only) {
		u32 h1 = m->height - 1;
		u32 stride = q20_cap_path_now == Q20_PATH_PIX0 ? q20_cap_stride_qcom(m->width) : q20_cap_stride(m->width);
		u32 dw = DIV_ROUND_UP(bytes, 16);

		q20_cap_crumb("VFE: write master 0 (XBAR 0x%02x) at 0x%08x/0x%08x, %u words x %u lines", ifc->xbar,
			      (u32)a0, (u32)a1, wpl, m->height);
		vfe_w((vfe_r(VFE_XBAR_CFG_0) & ~0xFF) | ifc->xbar, VFE_XBAR_CFG_0);
		vfe_w(q20_cap_wm_line() ? 0x0 : 0x2, VFE_WM0_CFG);
		vfe_w((u32)a0, VFE_WM0_PING);
		vfe_w((u32)a1, VFE_WM0_PONG);
		if (Q20_VAR(BB10WM)) {
			/* WM image size: 16-byte units per line - 1; row increment in 8 bytes; burst 1 */
			vfe_w(Q20_VAR(UBBIG) ? 0x000003BF : 0x00000217, VFE_WM0_UB);
			vfe_w((dw - 1) << 16 | h1, VFE_WM0_IMAGE_SIZE);
			vfe_w(((stride + 7) >> 3) << 16 | h1 << 4 | (Q20_VAR(BURST2) ? 2 : 1), VFE_WM0_BUF_CFG);
			vfe_w(1, VFE_BUS_PM_1);
			vfe_w(1, VFE_BUS_PM_0);
		} else {
			vfe_w(0x000000C1, VFE_WM0_UB);
			if (q20_cap_wm_line())	/* camera_v2 msm_vfe32_axi_cfg_wm_reg, line based (the first pix test missed it) */
				vfe_w(((wpl + 1) / 2 - 1) << 16 | h1, VFE_WM0_IMAGE_SIZE);
			vfe_w(((stride + 7) >> 3) << 16 | h1 << 4 | (Q20_VAR(BURST2) || !Q20_VAR(BB10WM) ? 2 : 1),
			      VFE_WM0_BUF_CFG);
		}
	}
	vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_0);
	vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_1);
	vfe_w(1, VFE_IRQ_CMD);
	vfe_w((q20_cap.rx_only ? 0 : Q20_VAR(COMP) ? VFE_S0_COMP0_DONE : VFE_S0_WM0_DONE) | ifc->upd_s0, VFE_IRQ_MASK_0);
	vfe_w(VFE_S1_RESET_ACK | ifc->upd_s1 | VFE_S1_WM_OVERFLOW | VFE_S1_AXI_ERROR | VFE_S1_VIOLATION |
	      (q20_cap_path_now == Q20_PATH_PIX0 ? VFE_S1_CAMIF_ERROR : 0), VFE_IRQ_MASK_1);
	mb();
	q20_cap_crumb("VFE: interrupt %d requested (%s), pinned to CPU0", VFE_IRQ, Q20_VAR(IRQEDGE) ? "rising edge" : "level");
	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	q20_cap.irq_on = true;
	q20_cap.irq_crumb = true;
	q20_cap.ovf_irqs = 0;
	q20_cap.ovf_masked = false;
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
	/* msm_vfe32.c requests it rising edge; the GIC default is level */
	rc = request_irq(VFE_IRQ, q20_cap_irq, Q20_VAR(IRQEDGE) ? IRQF_TRIGGER_RISING : IRQF_TRIGGER_HIGH,
			 "q20-cam-vfe", &q20_cap);
	if (rc) {
		q20_cap.irq_on = false;
		q20_cap_note("VFE interrupt %d not requested (%d)", VFE_IRQ, rc);
		vfe_w(0, VFE_IRQ_MASK_0);
		vfe_w(0, VFE_IRQ_MASK_1);
		q20_cap_ispif_cmd(ISPIF_HALT(ifc));
		if (q20_cap_ispif_ctrl_set) {
			writel_relaxed(q20_cap_ispif_ctrl_found, q20_cap.ispif + ISPIF_CTRL);
			q20_cap_ispif_ctrl_set = false;
		}
		q20_cap_phy_off(s->phy);
		q20_cap_csid_off(s->csid);
		return rc;
	}
	if (!q20_cap.rx_only) {
		q20_cap_crumb("VFE: write master 0 on, reg update 0x%x", Q20_VAR(REGALL) ? 0xF : 0x2);
		vfe_w(0x1, VFE_BUS_CMD);		/* reload WM0 */
		vfe_w(q20_cap_wm_line() ? 0x1 : 0x3, VFE_WM0_CFG);
	} else {
		q20_cap_crumb("VFE: reg update 0x%x (no write master)", Q20_VAR(REGALL) ? 0xF : 0x2);
	}
	vfe_w(Q20_VAR(REGALL) ? 0xF : q20_cap_path_now == Q20_PATH_RDI1 ? 0x4 :
	      q20_cap_path_now == Q20_PATH_PIX0 ? 0x1 : VFE_REG_UPDATE_RDI0, VFE_REG_UPDATE);
	if (Q20_VAR(CAMIF) || q20_cap_path_now == Q20_PATH_PIX0) {
		vfe_w(1, VFE_CAMIF_CMD);
		q20_cap_camif_on = true;
	}
	mb();
	if (!Q20_VAR(ISPIFFIRST)) {
		q20_cap_crumb("ISPIF: %s go 0x%08x at the next frame boundary", ifc->name, ISPIF_GO(ifc));
		q20_cap_ispif_cmd(ISPIF_GO(ifc));
		mb();
	}
	return 0;

refused_phy:
	if (q20_cap_ready(Q20_BLK_ISPIF, s->csid, NULL, 0))
		q20_cap_ispif_cmd(ISPIF_HALT(ifc));
	q20_cap_phy_off(s->phy);
refused_csid:
	q20_cap_csid_off(s->csid);
refused:
	snprintf(q20_cap.last_err, sizeof(q20_cap.last_err), "receiver: %s", why);
	q20_cap_note("receiver refused: %s", why);
	pr_err("q10: cam: receiver refused: %s\n", why);
	return -EIO;
}

/*
 * VFE halt (msm_vfe32.c axi_abort, with time limits), ISPIF stop, CSIPHY and
 * CSID reset.  A block that is found without its clocks or in reset is not
 * touched (logged): a register access there would stall the CPU.
 */
static void q20_cap_rx_stop(void)
{
	unsigned long flags;
	int i = 0, j = 0, csid = q20_cap_found.csi;
	bool vfe_ok, ispif_ok;
	char why[220];
	u32 st = 0;

	if (!q20_cap.fe_on)
		return;
	ispif_ok = q20_cap_ready(Q20_BLK_ISPIF, csid, why, sizeof(why));
	if (ispif_ok) {
		q20_cap_crumb("stop: ISPIF %s halt", Q20_IFC->name);
		q20_cap_ispif_cmd(ISPIF_HALT(Q20_IFC));
		mb();
		for (i = 0; i < 50; i++) {
			if ((readl_relaxed(q20_cap.ispif + Q20_IFC->status_reg) & 0xF) == 0xF)
				break;
			usleep_range(1000, 1100);
		}
		st = readl_relaxed(q20_cap.ispif + ISPIF_IRQ_STATUS);
		if (q20_cap_ispif_ctrl_set) {
			writel_relaxed(q20_cap_ispif_ctrl_found, q20_cap.ispif + ISPIF_CTRL);
			q20_cap_ispif_ctrl_set = false;
		}
	} else {
		q20_cap_note("stop: %s; ISPIF not touched", why);
	}
	vfe_ok = q20_cap_ready(Q20_BLK_VFE, 0, why, sizeof(why));
	q20_cap_crumb("stop: VFE write master off, interrupts masked%s", vfe_ok ? "" : " (VFE not ready: not touched)");
	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	if (vfe_ok) {
		q20_cap_wm_disable();
		vfe_w(0, VFE_IRQ_MASK_0);
		vfe_w(VFE_S1_RESET_ACK, VFE_IRQ_MASK_1);
	}
	q20_cap.irq_on = false;			/* the handler touches nothing from now on */
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
	free_irq(VFE_IRQ, &q20_cap);
	if (vfe_ok) {
		q20_cap_crumb("stop: VFE AXI halt");
		vfe_w(1, VFE_AXI_CMD);
		mb();
		for (j = 0; j < 500; j++) {
			if (vfe_r(VFE_AXI_STATUS) & BIT(0))
				break;
			udelay(100);
		}
		vfe_w(0, VFE_AXI_CMD);
		q20_cap_crumb("stop: VFE reset 0x3ef (AXI halt %s)", j < 500 ? "acknowledged" : "NOT acknowledged");
		vfe_w(0x3EF, VFE_GLOBAL_RESET);
		mb();
		for (i = 0; i < 500; i++) {
			udelay(100);
			if (vfe_r(VFE_IRQ_STATUS_1) & VFE_S1_RESET_ACK)
				break;
		}
		if (i < 500) {
			/* no further VFE access while a reset may still run */
			vfe_w(0, VFE_IRQ_MASK_1);
			vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_0);
			vfe_w(0xFFFFFFFF, VFE_IRQ_CLEAR_1);
			vfe_w(1, VFE_IRQ_CMD);
			mb();
		}
	}
	if (q20_cap_ready(Q20_BLK_PHY, csid, why, sizeof(why))) {
		q20_cap_crumb("stop: CSIPHY%d reset, power off", csid);
		q20_cap_phy_off(csid);
	} else {
		q20_cap_note("stop: %s; CSIPHY not touched", why);
	}
	if (q20_cap_ready(Q20_BLK_CSID, csid, why, sizeof(why))) {
		q20_cap_crumb("stop: CSID%d reset", csid);
		q20_cap_csid_off(csid);
	} else {
		q20_cap_note("stop: %s; CSID not touched", why);
	}
	q20_cap_note("receiver stopped: ISPIF irq status 0x%08x, AXI halt %s, VFE reset %s", st,
		     !vfe_ok ? "not tried" : j < 500 ? "acknowledged" : "NOT acknowledged in 50 ms",
		     !vfe_ok ? "not tried" : i < 500 ? "acknowledged" : "NOT acknowledged in 50 ms");
}

static irqreturn_t q20_cap_irq(int irq, void *d)
{
	ktime_t now = ktime_get();
	u32 s0, s1;

	spin_lock(&q20_cap.irq_lock);
	if (!q20_cap.irq_on) {
		spin_unlock(&q20_cap.irq_lock);
		return IRQ_NONE;
	}
	if (!q20_cap_ready(Q20_BLK_VFE, 0, NULL, 0)) {
		/* no VFE access without its clocks: the line is masked at the GIC and the stream stops */
		q20_cap.irq_on = false;
		q20_cap.failed = true;
		strlcpy(q20_cap.fail_why, "VFE interrupt with the VFE not ready: masked", sizeof(q20_cap.fail_why));
		spin_unlock(&q20_cap.irq_lock);
		disable_irq_nosync(irq);
		return IRQ_HANDLED;
	}
	s0 = vfe_r(VFE_IRQ_STATUS_0);
	s1 = vfe_r(VFE_IRQ_STATUS_1);
	if (q20_cap.irq_crumb) {
		q20_cap.irq_crumb = false;
		printk(KERN_INFO "q10: cam: first VFE interrupt on cpu%u: STATUS_0 0x%08x STATUS_1 0x%08x\n",
		       raw_smp_processor_id(), s0, s1);
	}
	vfe_w(s0, VFE_IRQ_CLEAR_0);
	vfe_w(s1, VFE_IRQ_CLEAR_1);
	vfe_w(1, VFE_IRQ_CMD);
	wmb();
	q20_cap.irqs++;
	q20_cap.status0_seen |= s0;
	q20_cap.status1_seen |= s1;
	if (time_after(jiffies, (unsigned long)q20_cap.irq_window + HZ)) {
		q20_cap.irq_window = jiffies;
		q20_cap.irq_window_n = 0;
	}
	if (++q20_cap.irq_window_n > Q20_CAP_IRQ_MAX) {
		vfe_w(0, VFE_IRQ_MASK_0);
		vfe_w(0, VFE_IRQ_MASK_1);
		wmb();
		q20_cap.irq_on = false;
		q20_cap.failed = true;
		q20_cap.storms++;
		strlcpy(q20_cap.fail_why, "VFE interrupt storm: masked", sizeof(q20_cap.fail_why));
		spin_unlock(&q20_cap.irq_lock);
		disable_irq_nosync(irq);
		return IRQ_HANDLED;
	}
	if (s1 & (VFE_S1_WM_OVERFLOW | VFE_S1_AXI_ERROR | VFE_S1_VIOLATION | VFE_S1_CAMIF_ERROR)) {
		q20_cap.overflows++;
		/*
		 * On the phone, one overflow per line (WM0 overflow and CAMIF error at the
		 * same time) reached the interrupt limit.  After 16 in a start their
		 * mask bits go off (the status is still read at the end); the frame
		 * interrupts stay on.
		 */
		if (++q20_cap.ovf_irqs == 16) {
			vfe_w(vfe_r(VFE_IRQ_MASK_1) & ~(VFE_S1_WM_OVERFLOW | VFE_S1_VIOLATION | VFE_S1_CAMIF_ERROR),
			      VFE_IRQ_MASK_1);
			q20_cap.ovf_masked = true;
		}
		if (s1 & VFE_S1_AXI_ERROR)
			q20_cap.errors_bus++;
		q20_cap.ovf_since = true;
		if (++q20_cap.ovf_run >= Q20_CAP_OVF_MAX && !q20_cap.failed && q20_cap.user != Q20_CAP_GRAB) {
			q20_cap.failed = true;
			snprintf(q20_cap.fail_why, sizeof(q20_cap.fail_why),
				 "%d bus overflows/errors in a row (IRQ_STATUS_1 0x%08x)", Q20_CAP_OVF_MAX, s1);
		}
	}
	if (s0 & (VFE_S0_WM0_DONE | VFE_S0_COMP0_DONE))
		q20_cap_frame_done((vfe_r(VFE_PINGPONG) & BIT(0)) ? 0 : 1, now);
	spin_unlock(&q20_cap.irq_lock);
	return IRQ_HANDLED;
}

/* Panic: no lock, no sleep.  The VFE stops writing; the receiver is powered off. */
/* ---- read-only register dump (echo var dump 1: 300 ms after a start; echo dump while streaming) ---- */

static void q20_cap_dump_range(const char *name, void __iomem *b, u32 from, u32 to, size_t *n)
{
	char line[128];
	u32 off, k;
	int l;

	for (off = from; off < to; off += 16) {
		l = scnprintf(line, sizeof(line), "%s 0x%03x:", name, off);
		for (k = off; k < off + 16 && k < to; k += 4)
			l += scnprintf(line + l, sizeof(line) - l, " %08x", readl_relaxed(b + k));
		pr_info("q10: cam: dump %s\n", line);
		*n += scnprintf(q20_cap_info + *n, sizeof(q20_cap_info) - *n, "  %s\n", line);
	}
}

/*
 * Reads only, of documented registers (msm_vfe32.h, csi2.0 msm_ispif_hwreg.h
 * and msm_csid_hwreg.h, iommu_hw-8xxx.h), each block only when q20_cap_ready()
 * shows it clocked and out of reset.
 */
static void q20_cap_dump(const char *when)
{
	static const u16 vfe_win[][2] = {
		{ 0x000, 0x080 }, { 0x180, 0x190 }, { 0x1D8, 0x208 }, { 0x260, 0x264 },
		{ 0x600, 0x620 }, { 0x6F8, 0x700 }, { 0x734, 0x73C }, { 0x7A4, 0x7A8 }, { 0x7B4, 0x7B8 },
	};
	size_t n = strlen(q20_cap_info);
	int c = q20_cap_found.csi, i, cb;
	char why[220];

	n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "dump %s (VFE 0x%x, RDI0 config at 0x%03x, variants 0x%lx):\n",
		       when, q20_cap_found.vfe_version, q20_cap_rdi_reg, q20_cap_var);
	pr_info("q10: cam: dump %s (variants 0x%lx)\n", when, q20_cap_var);
	if (q20_cap_ready(Q20_BLK_VFE, 0, why, sizeof(why))) {
		for (i = 0; i < ARRAY_SIZE(vfe_win); i++)
			q20_cap_dump_range("vfe", q20_cap.vfe, vfe_win[i][0], vfe_win[i][1], &n);
	} else {
		n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "  %s\n", why);
	}
	if (q20_cap_ready(Q20_BLK_ISPIF, c, why, sizeof(why))) {
		q20_cap_dump_range("ispif", q20_cap.ispif, 0x000, 0x300, &n);
	} else {
		n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "  %s\n", why);
	}
	if (q20_cap_ready(Q20_BLK_CSID, c, why, sizeof(why)))
		q20_cap_dump_range(c ? "csid1" : "csid0", q20_cap.csid[c], 0x000, 0x0A0, &n);
	else
		n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "  %s\n", why);
	if (q20_cap_ready(Q20_BLK_SMMU, 0, why, sizeof(why))) {
		for (cb = 0; cb < 2; cb++)
			n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n,
				       "  smmu ctx %d SCTLR 0x%08x FSR 0x%08x FAR 0x%08x\n", cb,
				       readl_relaxed(q20_cap.smmu + SMMU_SCTLR(cb)), readl_relaxed(q20_cap.smmu + SMMU_FSR(cb)),
				       readl_relaxed(q20_cap.smmu + SMMU_FSR(cb) + 8));
		n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "  smmu ESR 0x%08x\n",
			       readl_relaxed(q20_cap.smmu + SMMU_ESR));
	} else {
		n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "  %s\n", why);
	}
}

/* WM0 (0x04C-0x063), PINGPONG, XBAR and the CAMIF registers (0x1E0-0x204); reads only, VFE clocked */
static void q20_cap_wmdump(const char *when)
{
	size_t n = strlen(q20_cap_info);
	char why[220];

	n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "wmdump %s:\n", when);
	if (!q20_cap_ready(Q20_BLK_VFE, 0, why, sizeof(why))) {
		scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "  %s\n", why);
		return;
	}
	q20_cap_dump_range("wm0", q20_cap.vfe, 0x04C, 0x064, &n);
	q20_cap_dump_range("xbar", q20_cap.vfe, 0x040, 0x04C, &n);
	q20_cap_dump_range("pingpong", q20_cap.vfe, 0x180, 0x184, &n);
	q20_cap_dump_range("camif", q20_cap.vfe, 0x1E0, 0x208, &n);
	q20_cap_dump_range("status", q20_cap.vfe, 0x02C, 0x034, &n);
}

/* "echo ispif": ISPIF 0x000-0x2FF while a stream runs (reads only, ISPIF clocked) */
static void q20_cap_dump_ispif(void)
{
	size_t n = strlen(q20_cap_info);
	char why[220];

	if (!q20_cap_ready(Q20_BLK_ISPIF, q20_cap_found.csi, why, sizeof(why))) {
		scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "ispif: %s\n", why);
		return;
	}
	n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n, "ispif 0x000-0x2ff (path %s):\n", Q20_IFC->name);
	q20_cap_dump_range("ispif", q20_cap.ispif, 0x000, 0x300, &n);
}

static void q20_cap_emergency(void)
{
	int i;

	q20_cap.irq_on = false;
	/* only blocks whose clocks run and that are out of reset (else the access would stall) */
	if (q20_cap_ready(Q20_BLK_VFE, 0, NULL, 0)) {
		vfe_w(0, VFE_IRQ_MASK_0);
		vfe_w(0, VFE_IRQ_MASK_1);
		vfe_w(0, VFE_WM0_CFG);
		vfe_w(VFE_REG_UPDATE_RDI0, VFE_REG_UPDATE);
		vfe_w(1, VFE_AXI_CMD);
		mb();
		for (i = 0; i < 100 && !(vfe_r(VFE_AXI_STATUS) & BIT(0)); i++)
			udelay(1);
	}
	if (q20_cap_ready(Q20_BLK_ISPIF, q20_cap_found.csi, NULL, 0))
		q20_cap_ispif_cmd(ISPIF_HALT(Q20_IFC));
	if (q20_cap_ready(Q20_BLK_PHY, q20_cap_found.csi, NULL, 0))
		writel_relaxed(0, q20_cap.phy[q20_cap_found.csi] + 0x144);
	mb();
	if (q20_cap_found.pll2_started) {
		writel_relaxed(readl_relaxed(Q20_CAP_MM(MM_PLL2_MODE)) & ~0xF, Q20_CAP_MM(MM_PLL2_MODE));
		mb();
		q20_cap_found.pll2_started = false;
	}
}

static int __init q20_cap_map(void)
{
	int i;

	q20_cap.vfe = ioremap(Q20_CAP_VFE_PHYS, SZ_4K);
	q20_cap.ispif = ioremap(Q20_CAP_ISPIF_PHYS, SZ_1K);
	q20_cap.smmu = ioremap(Q20_CAP_SMMU_PHYS, SZ_1M);
	for (i = 0; i < 2; i++) {
		q20_cap.csid[i] = ioremap(Q20_CAP_CSID_PHYS(i), SZ_1K);
		q20_cap.phy[i] = ioremap(Q20_CAP_PHY_PHYS(i), SZ_1K);
	}
	if (!q20_cap.vfe || !q20_cap.ispif || !q20_cap.smmu || !q20_cap.csid[0] || !q20_cap.csid[1] ||
	    !q20_cap.phy[0] || !q20_cap.phy[1])
		return -ENOMEM;
	return 0;
}

/* ======================================================================== */
/* Power and sensor set-up (lock held)                                      */
/* ======================================================================== */

/* Receiver stopped first, then BB10's power-down. */
static void q20_cap_power_off(const char *why)
{
	int cam = q20_cap.held;

	if (cam < 0)
		return;
	cancel_delayed_work(&q20_cap.idle_off);
	if (q20_cap.running)
		q20_cap_stop_hw();
	q10_m9mo_power(false);
	q20_cap.held = -1;
	q20_cap.sensor_mode = -1;
	q20_cap_note("%s powered down: %s", q20_cap_sens[cam]->name, why);
}

static int q20_cap_power_on(int cam)
{
	int rc;

	if (q20_cap.held == cam) {
		cancel_delayed_work(&q20_cap.idle_off);
		return 0;
	}
	if (q20_cap.held >= 0) {
		if (q20_cap.user >= 0)
			return -EBUSY;
		/* one chip: the other camera needs only its own set-up */
		cancel_delayed_work(&q20_cap.idle_off);
		q20_cap.held = cam;
		q20_cap.sensor_mode = -1;
		return 0;
	}
	if (q20_cap.dead || q20_cap.asleep)
		return -EBUSY;
	rc = q10_m9mo_power(true);
	q20_cap_note("power %s: %d", q20_cap_sens[cam]->name, rc);
	if (rc) {
		snprintf(q20_cap.last_err, sizeof(q20_cap.last_err), "power: %d (see /proc/q10_m9mo)", rc);
		return rc;
	}
	q20_cap.held = cam;
	q20_cap.port_tried = false;
	q20_cap.sensor_mode = -1;
	return 0;
}

static int q20_cap_sensor_prepare(const struct q20_cap_sensor *s, int mode, bool bars,
				  struct q20_cap_node *n)
{
	int rc = q10_cam_setup(s, &s->modes[mode]);

	if (!rc)
		q20_cap.sensor_mode = mode;
	return rc;
}

/* ======================================================================== */
/* Frames (interrupt side, irq_lock held)                                   */
/* ======================================================================== */

/* Write master 0 wrote a frame into @slot (0 ping, 1 pong). */
static void q20_cap_frame_done(int slot, ktime_t now)
{
	struct q20_cap_node *n;
	struct q20_cap_vb *done, *other, *next = NULL;
	u32 seq = q20_cap.seq++;
	bool bad = q20_cap.ovf_since;

	q20_cap.ovf_since = false;
	if (!bad)
		q20_cap.ovf_run = 0;
	q20_cap.last_frame = now;

	if (q20_cap.user == Q20_CAP_GRAB) {
		q20_cap.grab_frames++;
		if (!q20_cap.grab_done && !bad && seq >= Q20_CAP_SKIP) {
			q20_cap_wm_disable();		/* nothing more into the buffer */
			q20_cap.grab_done = true;
			wake_up(&q20_cap.grab_wq);
		}
		return;
	}
	if (q20_cap.user < 0 || q20_cap.user >= Q20_CAM_NCAMS)
		return;
	n = &q20_cap.node[q20_cap.user];
	done = q20_cap.slot_vb[slot];
	other = q20_cap.slot_vb[!slot];
	if (!done || !other)
		return;
	if (!list_empty(&n->queued)) {
		next = list_first_entry(&n->queued, struct q20_cap_vb, list);
		list_del(&next->list);
	}
	/*
	 * The slot gets a queued buffer, or else the buffer the other slot
	 * holds (written by the frame now coming in, so the slot's next frame
	 * may land in it again only after that one is complete).  A buffer is
	 * handed out only when no slot points at it.
	 */
	q20_cap.slot_vb[slot] = next ? next : other;
	q20_cap_wm_addr(slot, *(dma_addr_t *)vb2_plane_cookie(&q20_cap.slot_vb[slot]->vb, 0));
	if (done == other) {
		q20_cap.dropped++;		/* both slots on one buffer: the next frame is in it */
		return;
	}
	if (bad || seq < Q20_CAP_SKIP) {
		q20_cap.dropped++;
		list_add(&done->list, &n->queued);	/* not handed out: used again first */
		return;
	}
	done->vb.v4l2_buf.timestamp = ktime_to_timeval(ktime_sub_ns(now, q20_cap.readout_ns));
	done->vb.v4l2_buf.sequence = seq;
	done->vb.v4l2_buf.field = V4L2_FIELD_NONE;
	vb2_buffer_done(&done->vb, VB2_BUF_STATE_DONE);
	q20_cap.delivered++;
}

/* ======================================================================== */
/* Start and stop (lock held)                                               */
/* ======================================================================== */

static void q20_cap_watchdog_arm(unsigned int ms)
{
	schedule_delayed_work(&q20_cap.watchdog, msecs_to_jiffies(ms));
}

static void q10_cam_af_fn(struct work_struct *w)
{
	mutex_lock(&q20_cap.lock);
	if (q20_cap.running && q20_cap.held == Q20_CAM_REAR)
		q10_cam_af_start();
	mutex_unlock(&q20_cap.lock);
}
static DECLARE_WORK(q10_cam_af_work, q10_cam_af_fn);

/*
 * Front end on, CSI receiver and VFE set up with the two addresses, the
 * sensor streaming.  @user: a camera (V4L2) or Q20_CAP_GRAB.
 */
static int q20_cap_start_hw(int user, const struct q20_cap_sensor *s, int mode,
			    dma_addr_t a0, dma_addr_t a1)
{
	const struct q20_cap_mode *m = &s->modes[mode];
	unsigned long flags;
	int rc;

	if (q20_cap.running)
		return -EBUSY;
	q20_cap_crumb_n = 0;
	q20_cap_crumb("start: %s %s%s", s->name, m->name, q20_cap.rx_only ? " (receiver only)" : "");
	rc = q20_cap_fe_on(s);
	if (rc)
		return rc;
	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	q20_cap.user = user;
	q20_cap.mode = m;
	q20_cap.frame_us = q20_cap_frame_us(s, m);
	q20_cap.readout_ns = (u64)q20_cap_line_ns(s, m) * m->height;
	q20_cap.mode_idx = mode;
	q20_cap.irqs_at_start = q20_cap.irqs;
	q20_cap.seq = 0;
	q20_cap.ovf_since = false;
	q20_cap.ovf_run = 0;
	q20_cap.failed = false;
	q20_cap.fail_why[0] = 0;
	q20_cap.started = ktime_get();
	q20_cap.last_frame = q20_cap.started;
	q20_cap.irq_window = jiffies;
	q20_cap.irq_window_n = 0;
	q20_cap.slot_addr[0] = a0;
	q20_cap.slot_addr[1] = a1;
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
	rc = q20_cap_rx_start(s, m, a0, a1);
	if (rc) {
		q20_cap_fe_off();
		q20_cap.user = -1;
		return rc;
	}
	q20_cap.running = true;
	usleep_range(1000, 1100);
	q20_cap_crumb("sensor %s: stream on", s->name);
	rc = q10_cam_monitor_on(s);
	if (!rc && s->cam == Q20_CAM_REAR)
		schedule_work(&q10_cam_af_work);
	if (rc) {
		q20_cap_stop_hw();
		return rc;
	}
	q20_cap.starts++;
	q20_cap_note("%s streaming %s into 0x%08x/0x%08x, frame %u us", s->name, m->name,
		     (u32)a0, (u32)a1, q20_cap.frame_us);
	q20_cap_watchdog_arm(250);
	return 0;
}

/* Sensor stream off, one frame, receiver and VFE stopped, front end off. */
static void q20_cap_stop_hw(void)
{
	const struct q20_cap_sensor *s;

	if (!q20_cap.running)
		return;
	cancel_delayed_work(&q20_cap.watchdog);
	if (q20_cap.held >= 0) {
		s = q20_cap_sens[q20_cap.held];
		q20_cap_crumb("stop: sensor %s stream off", s->name);
		q10_cam_monitor_off(s);
		/* BB10's OutputStop: one frame time, 1 ms, then the CSI stop */
		q20_cap_wait_us(q20_cap.frame_us + 1000);
	}
	q20_cap_rx_stop();
	q20_cap_fe_off();
	q20_cap.running = false;
	q20_cap.user = -1;
	q20_cap.stops++;
	q20_cap_note("stopped: %u frames, %u delivered, %u dropped, %u overflows", q20_cap.seq,
		     q20_cap.delivered, q20_cap.dropped, q20_cap.overflows);
}

static int q20_cap_start_node(struct q20_cap_node *n)
{
	struct q20_cap_vb *b[2];
	unsigned long flags;
	int rc, i;

	if (q20_cap.dead || q20_cap.asleep)
		return -EBUSY;
	if (q20_cap.user >= 0)
		return -EBUSY;
	rc = q20_cap_power_on(n->cam);
	if (rc)
		return rc;
	rc = q20_cap_sensor_prepare(n->s, n->mode, false, n);
	if (rc) {
		snprintf(q20_cap.last_err, sizeof(q20_cap.last_err), "sensor set-up failed (%d)", rc);
		q20_cap_power_off("sensor set-up failed");
		return -EIO;
	}
	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	for (i = 0; i < 2; i++) {
		b[i] = list_first_entry(&n->queued, struct q20_cap_vb, list);
		list_del(&b[i]->list);
		q20_cap.slot_vb[i] = b[i];
	}
	q20_cap.delivered = 0;
	q20_cap.dropped = 0;
	q20_cap.overflows = 0;
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
	rc = q20_cap_start_hw(n->cam, n->s, n->mode,
			      *(dma_addr_t *)vb2_plane_cookie(&b[0]->vb, 0),
			      *(dma_addr_t *)vb2_plane_cookie(&b[1]->vb, 0));
	if (rc) {
		spin_lock_irqsave(&q20_cap.irq_lock, flags);
		q20_cap.slot_vb[0] = q20_cap.slot_vb[1] = NULL;
		spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
		snprintf(q20_cap.last_err, sizeof(q20_cap.last_err), "receiver start failed (%d)", rc);
		q20_cap_power_off("receiver start failed");
		return rc == -EBUSY ? rc : -EIO;
	}
	return 0;
}

static void q20_cap_stop_node(struct q20_cap_node *n)
{
	if (q20_cap.user == n->cam)
		q20_cap_stop_hw();
	if (q20_cap.held == n->cam)
		schedule_delayed_work(&q20_cap.idle_off, msecs_to_jiffies(Q20_CAP_HOLD_MS));
}

/* After a stall, a storm or overflows: the stream ends with error buffers. */
static void q20_cap_fail(const char *why)
{
	int user = q20_cap.user;

	q20_cap.stalls++;
	snprintf(q20_cap.last_err, sizeof(q20_cap.last_err), "stopped: %s", why);
	q20_cap_note("STOP: %s (frames %u, overflows %u)", why, q20_cap.seq, q20_cap.overflows);
	q20_cap_stop_hw();
	if (user >= 0 && user < Q20_CAM_NCAMS)
		q20_cap_return_all(&q20_cap.node[user], VB2_BUF_STATE_ERROR);
	if (user == Q20_CAP_GRAB)
		wake_up(&q20_cap.grab_wq);
	q20_cap_power_off(why);
}

/*
 * The first start of a power-up that gets no interrupt at all: if the RPM
 * shows the VFE port halted on the multimedia fabric, board-q20-camera.c
 * un-halts it (and halts it again at the power-down), and the receiver is
 * started again with the same buffers.  true: restarted.
 */
static bool q20_cap_port_retry(void)
{
	int user = q20_cap.user, mode = q20_cap.mode_idx, rc;
	const struct q20_cap_sensor *s;
	dma_addr_t a0 = q20_cap.slot_addr[0], a1 = q20_cap.slot_addr[1];
	char why[160];

	if (q20_cap.port_tried || q20_cap.irqs != q20_cap.irqs_at_start || q20_cap.held < 0 || user < 0)
		return false;
	q20_cap.port_tried = true;
	s = q20_cap_sens[q20_cap.held];
	q20_cap_stop_hw();
	why[0] = 0;
	q20_cap_crumb("no VFE interrupt: VFE port status read from the RPM");
	snprintf(why, sizeof(why), "RPM status word 27 is 0x%08x (bit 7 = halted)", __raw_readl(MSM_RPM_BASE + 4 * 27));
	rc = 0;
	q20_cap_note("no VFE interrupt since the start; VFE port: %s (%d)", why, rc);
	if (rc != 1)
		return false;
	rc = q20_cap_start_hw(user, s, mode, a0, a1);
	if (rc) {
		q20_cap_note("restart after the un-halt failed (%d)", rc);
		return false;
	}
	return true;
}

static void q20_cap_watchdog_fn(struct work_struct *w)
{
	u32 stall_ms;
	s64 since;
	bool failed;
	char why[96];

	mutex_lock(&q20_cap.lock);
	if (!q20_cap.running)
		goto out;
	stall_ms = max_t(u32, Q20_CAP_STALL_MS, 4 * q20_cap.frame_us / 1000);
	spin_lock_irq(&q20_cap.irq_lock);
	since = ktime_to_ms(ktime_sub(ktime_get(), q20_cap.last_frame));
	failed = q20_cap.failed;
	strlcpy(why, q20_cap.fail_why, sizeof(why));
	spin_unlock_irq(&q20_cap.irq_lock);
	if (failed) {
		q20_cap_fail(why);
	} else if (since > stall_ms + (q20_cap.seq ? 0 : 500)) {
		if (!q20_cap_port_retry()) {
			snprintf(why, sizeof(why), "no frame for %lld ms", since);
			q20_cap_fail(why);
		}
	} else {
		q20_cap_watchdog_arm(250);
	}
out:
	mutex_unlock(&q20_cap.lock);
}

static void q20_cap_idle_fn(struct work_struct *w)
{
	mutex_lock(&q20_cap.lock);
	if (q20_cap.held >= 0 && q20_cap.user < 0)
		q20_cap_power_off("idle hold over");
	mutex_unlock(&q20_cap.lock);
}

/* ======================================================================== */
/* V4L2: one capture node per camera                                        */
/* ======================================================================== */

static struct q20_cap_node *q20_cap_vb_node(struct vb2_buffer *vb)
{
	return vb2_get_drv_priv(vb->vb2_queue);
}

static int q20_cap_queue_setup(struct vb2_queue *q, const struct v4l2_format *fmt,
			       unsigned int *nbufs, unsigned int *nplanes,
			       unsigned int sizes[], void *alloc_ctxs[])
{
	struct q20_cap_node *n = vb2_get_drv_priv(q);

	*nbufs = clamp_t(unsigned int, *nbufs, Q20_CAP_BUFS_MIN, Q20_CAP_BUFS_MAX);
	*nplanes = 1;
	sizes[0] = q20_cap_mode_size(&n->s->modes[n->mode]);
	alloc_ctxs[0] = NULL;
	return 0;
}

static void q20_cap_wait_prepare(struct vb2_queue *q)
{
	mutex_unlock(&q20_cap.lock);
}

static void q20_cap_wait_finish(struct vb2_queue *q)
{
	mutex_lock(&q20_cap.lock);
}

static int q20_cap_buf_prepare(struct vb2_buffer *vb)
{
	struct q20_cap_node *n = q20_cap_vb_node(vb);
	u32 size = q20_cap_mode_size(&n->s->modes[n->mode]);
	struct q20_cap_mem *m = q20_cap_vb_mem(vb);

	if (vb2_plane_size(vb, 0) < size || !m)
		return -EINVAL;
	vb2_set_plane_payload(vb, 0, size);
	q20_cap_mem_for_device(m);
	return 0;
}

static int q20_cap_buf_finish(struct vb2_buffer *vb)
{
	struct q20_cap_mem *m = q20_cap_vb_mem(vb);

	if (m)
		q20_cap_mem_for_cpu(m);
	return 0;
}

static void q20_cap_buf_queue(struct vb2_buffer *vb)
{
	struct q20_cap_node *n = q20_cap_vb_node(vb);
	struct q20_cap_vb *b = container_of(vb, struct q20_cap_vb, vb);
	unsigned long flags;

	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	list_add_tail(&b->list, &n->queued);
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
}

/* All buffers the driver holds back to vb2 (lock held, receiver stopped). */
static void q20_cap_return_all(struct q20_cap_node *n, enum vb2_buffer_state st)
{
	struct q20_cap_vb *b, *t;
	unsigned long flags;
	int i;

	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	for (i = 0; i < 2; i++) {
		struct q20_cap_vb *b = q20_cap.slot_vb[i];

		if (!b || b->vb.vb2_queue != &n->q)
			continue;
		if (i == 0 || q20_cap.slot_vb[0] != b)
			vb2_buffer_done(&b->vb, st);
		q20_cap.slot_vb[i] = NULL;
	}
	list_for_each_entry_safe(b, t, &n->queued, list) {
		list_del(&b->list);
		vb2_buffer_done(&b->vb, st);
	}
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
}

static int q20_cap_start_node(struct q20_cap_node *n);
static void q20_cap_stop_node(struct q20_cap_node *n);

static int q20_cap_start_streaming(struct vb2_queue *q, unsigned int count)
{
	struct q20_cap_node *n = vb2_get_drv_priv(q);
	struct q20_cap_vb *b, *t;
	unsigned long flags;
	int rc;

	if (count < Q20_CAP_BUFS_MIN)
		rc = -ENOBUFS;
	else
		rc = q20_cap_start_node(n);
	if (rc) {
		/* vb2 takes the buffers back itself (__vb2_queue_cancel): forget them */
		spin_lock_irqsave(&q20_cap.irq_lock, flags);
		list_for_each_entry_safe(b, t, &n->queued, list)
			list_del(&b->list);
		spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
		return rc;
	}
	n->streaming = true;
	return 0;
}

static int q20_cap_stop_streaming(struct vb2_queue *q)
{
	struct q20_cap_node *n = vb2_get_drv_priv(q);

	q20_cap_stop_node(n);
	q20_cap_return_all(n, VB2_BUF_STATE_ERROR);
	n->streaming = false;
	return 0;
}

static const struct vb2_ops q20_cap_vb2_ops = {
	.queue_setup = q20_cap_queue_setup,
	.wait_prepare = q20_cap_wait_prepare,
	.wait_finish = q20_cap_wait_finish,
	.buf_prepare = q20_cap_buf_prepare,
	.buf_finish = q20_cap_buf_finish,
	.buf_queue = q20_cap_buf_queue,
	.start_streaming = q20_cap_start_streaming,
	.stop_streaming = q20_cap_stop_streaming,
};

static struct q20_cap_node *q20_cap_file_node(struct file *file)
{
	return video_drvdata(file);
}

/* Lock held (the video device's). */
static int q20_cap_own(struct q20_cap_node *n, struct file *file)
{
	if (n->owner && n->owner != file)
		return -EBUSY;
	n->owner = file;
	return 0;
}

static int q20_cap_querycap(struct file *file, void *fh, struct v4l2_capability *cap)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	strlcpy(cap->driver, "q20_cam", sizeof(cap->driver));
	strlcpy(cap->card, n->cam == Q20_CAM_REAR ? "q20-rear" : "q20-front", sizeof(cap->card));
	snprintf(cap->bus_info, sizeof(cap->bus_info), "platform:q20-cam-%s",
		 n->cam == Q20_CAM_REAR ? "rear" : "front");
	cap->version = KERNEL_VERSION(3, 4, 0);
	cap->device_caps = V4L2_CAP_VIDEO_CAPTURE | V4L2_CAP_STREAMING;
	cap->capabilities = cap->device_caps | V4L2_CAP_DEVICE_CAPS;
	return 0;
}

static int q20_cap_enum_fmt(struct file *file, void *fh, struct v4l2_fmtdesc *f)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (f->index != 0 || f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return -EINVAL;
	f->flags = 0;
	f->pixelformat = q20_cap_fourcc_now(n->fourcc);
	strlcpy(f->description, "YUV 4:2:2, 8 bit",
		sizeof(f->description));
	return 0;
}

static void q20_cap_fill_fmt(struct q20_cap_node *n, int mode, struct v4l2_pix_format *p)
{
	const struct q20_cap_mode *m = &n->s->modes[mode];

	p->width = m->width;
	p->height = m->height;
	p->pixelformat = q20_cap_fourcc_now(n->fourcc);
	p->field = V4L2_FIELD_NONE;
	p->bytesperline = q20_cap_mode_stride(m);
	p->sizeimage = q20_cap_mode_size(m);
	p->colorspace = V4L2_COLORSPACE_JPEG;
	p->priv = 0;
}

/* The listed size nearest by area to the request. */
static int q20_cap_pick_mode(struct q20_cap_node *n, u32 w, u32 h)
{
	u64 want = (u64)w * h, best = ~0ULL;
	int i, pick = 0;

	for (i = 0; i < n->s->nmodes; i++) {
		const struct q20_cap_mode *m = &n->s->modes[i];
		u64 area = (u64)m->width * m->height;
		u64 d = area > want ? area - want : want - area;

		if (m->width == w && m->height == h)
			return i;
		if (d < best) {
			best = d;
			pick = i;
		}
	}
	return pick;
}

static int q20_cap_g_fmt(struct file *file, void *fh, struct v4l2_format *f)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return -EINVAL;
	q20_cap_fill_fmt(n, n->mode, &f->fmt.pix);
	return 0;
}

static int q20_cap_try_fmt(struct file *file, void *fh, struct v4l2_format *f)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return -EINVAL;
	q20_cap_fill_fmt(n, q20_cap_pick_mode(n, f->fmt.pix.width, f->fmt.pix.height), &f->fmt.pix);
	return 0;
}

static int q20_cap_s_fmt(struct file *file, void *fh, struct v4l2_format *f)
{
	struct q20_cap_node *n = q20_cap_file_node(file);
	int mode;

	if (f->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return -EINVAL;
	mode = q20_cap_pick_mode(n, f->fmt.pix.width, f->fmt.pix.height);
	if (mode != n->mode && (n->streaming || n->q.num_buffers))
		return -EBUSY;
	if (n->owner && n->owner != file)
		return -EBUSY;
	n->mode = mode;
	q20_cap_fill_fmt(n, mode, &f->fmt.pix);
	return 0;
}

static int q20_cap_enum_framesizes(struct file *file, void *fh, struct v4l2_frmsizeenum *fs)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (fs->pixel_format != q20_cap_fourcc_now(n->fourcc) || fs->index >= n->s->nmodes)
		return -EINVAL;
	fs->type = V4L2_FRMSIZE_TYPE_DISCRETE;
	fs->discrete.width = n->s->modes[fs->index].width;
	fs->discrete.height = n->s->modes[fs->index].height;
	return 0;
}

static void q20_cap_interval(const struct q20_cap_sensor *s, const struct q20_cap_mode *m,
			     struct v4l2_fract *t)
{
	u32 num = m->line_length * m->frame_length, den = s->vt_pix_hz;
	u32 g = gcd(num, den);

	t->numerator = num / g;
	t->denominator = den / g;
}

static int q20_cap_enum_frameintervals(struct file *file, void *fh, struct v4l2_frmivalenum *fi)
{
	struct q20_cap_node *n = q20_cap_file_node(file);
	int i;

	if (fi->pixel_format != q20_cap_fourcc_now(n->fourcc) || fi->index != 0)
		return -EINVAL;
	for (i = 0; i < n->s->nmodes; i++)
		if (n->s->modes[i].width == fi->width && n->s->modes[i].height == fi->height)
			break;
	if (i == n->s->nmodes)
		return -EINVAL;
	fi->type = V4L2_FRMIVAL_TYPE_DISCRETE;
	q20_cap_interval(n->s, &n->s->modes[i], &fi->discrete);
	return 0;
}

static int q20_cap_g_parm(struct file *file, void *fh, struct v4l2_streamparm *a)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (a->type != V4L2_BUF_TYPE_VIDEO_CAPTURE)
		return -EINVAL;
	memset(&a->parm.capture, 0, sizeof(a->parm.capture));
	a->parm.capture.capability = V4L2_CAP_TIMEPERFRAME;
	q20_cap_interval(n->s, &n->s->modes[n->mode], &a->parm.capture.timeperframe);
	a->parm.capture.readbuffers = 0;
	return 0;
}

/* The frame rate is the mode's: any request gets the mode's interval back. */
static int q20_cap_s_parm(struct file *file, void *fh, struct v4l2_streamparm *a)
{
	return q20_cap_g_parm(file, fh, a);
}

static int q20_cap_enum_input(struct file *file, void *fh, struct v4l2_input *in)
{
	if (in->index != 0)
		return -EINVAL;
	strlcpy(in->name, "camera", sizeof(in->name));
	in->type = V4L2_INPUT_TYPE_CAMERA;
	in->std = 0;
	in->status = 0;
	return 0;
}

static int q20_cap_g_input(struct file *file, void *fh, unsigned int *i)
{
	*i = 0;
	return 0;
}

static int q20_cap_s_input(struct file *file, void *fh, unsigned int i)
{
	return i ? -EINVAL : 0;
}

static int q20_cap_reqbufs(struct file *file, void *fh, struct v4l2_requestbuffers *rb)
{
	struct q20_cap_node *n = q20_cap_file_node(file);
	int rc;

	if (rb->memory != V4L2_MEMORY_MMAP)
		return -EINVAL;
	rc = q20_cap_own(n, file);
	if (rc)
		return rc;
	rc = vb2_reqbufs(&n->q, rb);
	if (!rc && rb->count == 0 && !n->streaming)
		n->owner = NULL;
	return rc;
}

static int q20_cap_querybuf(struct file *file, void *fh, struct v4l2_buffer *b)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner != file)
		return -EBUSY;
	return vb2_querybuf(&n->q, b);
}

static int q20_cap_qbuf(struct file *file, void *fh, struct v4l2_buffer *b)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner != file)
		return -EBUSY;
	return vb2_qbuf(&n->q, b);
}

static int q20_cap_dqbuf(struct file *file, void *fh, struct v4l2_buffer *b)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner != file)
		return -EBUSY;
	/*
	 * This tree's vb2 holds its queue mutex across a blocking wait, which
	 * with the node lock can deadlock against STREAMOFF/STREAMON from
	 * another thread: wait here instead, with the node lock dropped.
	 */
	for (;;) {
		long t;
		int rc = vb2_dqbuf(&n->q, b, true);

		if (rc != -EAGAIN || (file->f_flags & O_NONBLOCK))
			return rc;
		mutex_unlock(&q20_cap.lock);
		t = wait_event_interruptible_timeout(n->q.done_wq,
						     !list_empty(&n->q.done_list) || !n->q.streaming, HZ);
		mutex_lock(&q20_cap.lock);
		if (t < 0)
			return -ERESTARTSYS;
		if (n->owner != file)
			return -EBUSY;
	}
}

static int q20_cap_streamon(struct file *file, void *fh, enum v4l2_buf_type t)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner != file)
		return -EBUSY;
	return vb2_streamon(&n->q, t);
}

static int q20_cap_streamoff(struct file *file, void *fh, enum v4l2_buf_type t)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner != file)
		return -EBUSY;
	return vb2_streamoff(&n->q, t);
}

static const struct v4l2_ioctl_ops q20_cap_ioctl_ops = {
	.vidioc_querycap = q20_cap_querycap,
	.vidioc_enum_fmt_vid_cap = q20_cap_enum_fmt,
	.vidioc_g_fmt_vid_cap = q20_cap_g_fmt,
	.vidioc_try_fmt_vid_cap = q20_cap_try_fmt,
	.vidioc_s_fmt_vid_cap = q20_cap_s_fmt,
	.vidioc_enum_framesizes = q20_cap_enum_framesizes,
	.vidioc_enum_frameintervals = q20_cap_enum_frameintervals,
	.vidioc_g_parm = q20_cap_g_parm,
	.vidioc_s_parm = q20_cap_s_parm,
	.vidioc_enum_input = q20_cap_enum_input,
	.vidioc_g_input = q20_cap_g_input,
	.vidioc_s_input = q20_cap_s_input,
	.vidioc_reqbufs = q20_cap_reqbufs,
	.vidioc_querybuf = q20_cap_querybuf,
	.vidioc_qbuf = q20_cap_qbuf,
	.vidioc_dqbuf = q20_cap_dqbuf,
	.vidioc_streamon = q20_cap_streamon,
	.vidioc_streamoff = q20_cap_streamoff,
};

/*
 * The first open of the rear node after boot powers the rear camera for its
 * ID (about 20 ms) and down again, so that formats and Bayer order are
 * those of the fitted sensor (S5K3H7 or OV8835) before any buffer exists.
 */
static int q20_cap_open(struct file *file)
{
	if (!q20_cap.ready || q20_cap.dead)
		return -ENODEV;
	file->private_data = NULL;
	return 0;
}

static void q20_cap_power_off(const char *why);

static int q20_cap_release(struct file *file)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner == file) {
		vb2_queue_release(&n->q);	/* stops streaming, frees the buffers */
		n->streaming = false;
		n->owner = NULL;
		if (q20_cap.held == n->cam && q20_cap.user < 0)
			q20_cap_power_off("owner closed the node");
	}
	return 0;
}

static unsigned int q20_cap_poll(struct file *file, struct poll_table_struct *wait)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner != file)
		return POLLERR;
	return vb2_poll(&n->q, file, wait);
}

static int q20_cap_mmap(struct file *file, struct vm_area_struct *vma)
{
	struct q20_cap_node *n = q20_cap_file_node(file);

	if (n->owner != file)
		return -EBUSY;
	return vb2_mmap(&n->q, vma);
}

static const struct v4l2_file_operations q20_cap_fops = {
	.owner = THIS_MODULE,
	.open = q20_cap_open,
	.release = q20_cap_release,
	.poll = q20_cap_poll,
	.unlocked_ioctl = video_ioctl2,
	.mmap = q20_cap_mmap,
};

static void q20_cap_vdev_release(struct video_device *vdev)
{
}

static int __init q20_cap_node_init(int cam)
{
	struct q20_cap_node *n = &q20_cap.node[cam];
	struct video_device *v = &n->vdev;
	int rc;

	n->cam = cam;
	n->s = q20_cap_sens[cam];
	n->mode = 0;
	n->fourcc = n->s->fourcc;
	INIT_LIST_HEAD(&n->queued);
	n->q.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
	n->q.io_modes = VB2_MMAP;
	n->q.drv_priv = n;
	n->q.buf_struct_size = sizeof(struct q20_cap_vb);
	n->q.ops = &q20_cap_vb2_ops;
	n->q.mem_ops = &q20_cap_vb2_mem;
	rc = vb2_queue_init(&n->q);
	if (rc)
		return rc;
	strlcpy(v->name, cam == Q20_CAM_REAR ? "q20-rear" : "q20-front", sizeof(v->name));
	v->fops = &q20_cap_fops;
	v->ioctl_ops = &q20_cap_ioctl_ops;
	v->release = q20_cap_vdev_release;
	v->v4l2_dev = &q20_cap.v4l2;
	v->lock = &q20_cap.lock;
	video_set_drvdata(v, n);
	rc = video_register_device(v, VFL_TYPE_GRABBER, -1);
	return rc;
}

/* ======================================================================== */
/* Test node: /proc/q20_cam_cap (commands, results), /proc/q20_cam_frame    */
/* ======================================================================== */

/* Where the write master wrote: non-zero bytes, the first and last of them as offset, line and byte in the line */
static int q20_cap_nz_span(char *out, size_t len)
{
	const u8 *b = q20_cap.grab->vaddr;
	u32 i, nz = 0, first = 0, last = 0, st = q20_cap.grab_stride ? q20_cap.grab_stride : 1;

	for (i = 0; i < q20_cap.grab_bytes; i++)
		if (b[i]) {
			if (!nz)
				first = i;
			last = i;
			nz++;
		}
	if (!nz)
		return scnprintf(out, len, "all %u bytes zero", q20_cap.grab_bytes);
	return scnprintf(out, len, "%u of %u bytes not zero, first at %u (line %u byte %u), last at %u (line %u byte %u)",
			 nz, q20_cap.grab_bytes, first, first / st, first % st, last, last / st, last % st);
}

static void q20_cap_grab_stats(const struct q20_cap_mode *m, char *out, size_t len)
{
	const u8 *b = q20_cap.grab->vaddr;
	u32 sum[4] = { 0, 0, 0, 0 }, cnt = 0, x, y, k;
	size_t n;

	for (y = 0; y < m->height; y += 8)
		for (x = 0; x + 3 < (u32)m->width * 2; x += 4, cnt++)
			for (k = 0; k < 4; k++)
				sum[k] += b[y * q20_cap.grab_stride + x + k];
	n = scnprintf(out, len, "byte means %u %u %u %u; ", sum[0] / cnt, sum[1] / cnt, sum[2] / cnt, sum[3] / cnt);
	n += q20_cap_nz_span(out + n, len - n);
	scnprintf(out + n, len - n, "; first bytes %02x%02x%02x%02x%02x%02x%02x%02x",
		  b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7]);
}

/*
 * One frame (or @seconds of streaming into one buffer) from @cam, then
 * power-down.  Lock held.  The 4th frame is kept (BB10 skips 3).
 */
static int q20_cap_grab_run(int cam, bool bars, bool full, int seconds)
{
	const struct q20_cap_sensor *s;
	int mode = 0;
	const struct q20_cap_mode *m;
	char stats[480];
	long left;
	u32 frames;
	ktime_t t0;
	int rc;

	if (q20_cap.user >= 0 || q20_cap.node[0].streaming || q20_cap.node[1].streaming)
		return -EBUSY;
	q20_cap_mem_free(q20_cap.grab);
	q20_cap.grab = NULL;
	rc = q20_cap_power_on(cam);		/* first: the rear variant is known after it */
	s = q20_cap_sens[cam];
	m = &s->modes[mode];
	if (rc)
		goto out;
	q20_cap.grab_qcom = q20_cap_qcom();
	q20_cap.grab_stride = q20_cap_mode_stride(m);
	q20_cap.grab_bytes = q20_cap.grab_stride * m->height;
	q20_cap.grab = q20_cap_mem_alloc(q20_cap.grab_bytes);
	if (!q20_cap.grab) {
		rc = -ENOMEM;
		goto off;
	}
	q20_cap.grab_cam = cam;
	q20_cap.grab_mode = mode;
	q20_cap.grab_bars = bars;
	rc = q20_cap_sensor_prepare(s, mode, bars, NULL);
	if (rc) {
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "%s: sensor set-up failed (%d)",
			 s->name, rc);
		goto off;
	}
	memset(q20_cap.grab->vaddr, 0, q20_cap.grab->size);
	q20_cap_mem_for_device(q20_cap.grab);
	q20_cap.grab_frames = 0;
	q20_cap.grab_done = seconds ? true : false;	/* streaming: never disable the write master */
	q20_cap.delivered = q20_cap.dropped = q20_cap.overflows = 0;
	t0 = ktime_get();
	rc = q20_cap_start_hw(Q20_CAP_GRAB, s, mode, q20_cap.grab->dma, q20_cap.grab->dma);
	if (rc) {
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "%s: receiver start failed (%d)",
			 s->name, rc);
		goto off;
	}
	if (Q20_VAR(WMDUMP)) {
		msleep(5);
		q20_cap_wmdump("5 ms after the sensor start");
	}
	if (Q20_VAR(DUMP)) {
		msleep(300);
		q20_cap_dump("300 ms after the start");
	}
	for (;;) {
		if (seconds) {
			msleep(seconds * 1000);
			left = 1;
		} else {
			left = wait_event_timeout(q20_cap.grab_wq, q20_cap.grab_done || q20_cap.failed,
						  msecs_to_jiffies(Q20_CAP_STALL_MS + (Q20_CAP_SKIP + 2) * q20_cap.frame_us / 1000));
		}
		q20_cap_crumb("grab: wait over: %u VFE interrupts, %u frames%s", q20_cap.irqs - q20_cap.irqs_at_start,
			      q20_cap.grab_frames, q20_cap.failed ? ", failed" : "");
		/* no interrupt at all on the first start: the VFE port may be halted (once per power-up) */
		if (q20_cap.irqs != q20_cap.irqs_at_start || q20_cap.port_tried)
			break;
		q20_cap.grab_frames = 0;
		q20_cap.grab_done = seconds ? true : false;
		if (!q20_cap_port_retry())
			break;
		t0 = ktime_get();
	}
	frames = q20_cap.grab_frames;
	q20_cap_stop_hw();
	q20_cap_mem_for_cpu(q20_cap.grab);
	if (seconds) {
		s64 us = ktime_to_us(ktime_sub(ktime_get(), t0));
		u32 dfps = (u32)div64_s64((s64)frames * 10000000, us ? us : 1);

		q20_cap_grab_stats(m, stats, sizeof(stats));
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result),
			 "%s %s%s: streamed %d s: %u frames (%u.%01u fps), %u overflows; last frame: %.120s",
			 s->name, m->name, bars ? " bars" : "", seconds, frames, dfps / 10, dfps % 10,
			 q20_cap.overflows, stats);
		rc = frames ? 0 : -EIO;
	} else if (!left || !q20_cap.grab_done) {
		q20_cap_nz_span(stats, sizeof(stats));
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result),
			 "%s %s%s: NO FRAME (%u write-master interrupts, %u overflows%s; %s); buffer: %s", s->name, m->name,
			 bars ? " bars" : "", frames, q20_cap.overflows,
			 q20_cap.ovf_masked ? ", their interrupts masked after 16" : "",
			 q20_cap.failed ? q20_cap.fail_why : "timeout", stats);
		rc = -EIO;
	} else {
		q20_cap_grab_stats(m, stats, sizeof(stats));
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "%s %s%s: frame %u (%u overflows%s): %s",
			 s->name, m->name, bars ? " bars" : "", frames, q20_cap.overflows,
			 q20_cap.ovf_masked ? ", interrupts masked after 16" : "", stats);
	}
off:
	q20_cap_power_off("test node done");
out:
	if (rc && q20_cap.grab_result[0] == 0)
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "%s: failed (%d): %s",
			 s->name, rc, q20_cap.last_err);
	q20_cap_note("grab: %s", q20_cap.grab_result);
	return rc;
}

/*
 * Test node "pll2": PLL2 started with BB10's values and stopped again; nothing
 * is switched to it.  Shows whether its lock bit comes.
 */
static int q20_cap_pll2_check(void)
{
	bool sb = q20_cap.held < 0;
	char why[160];
	int rc;

	if (q20_cap.fe_on || q20_cap.user >= 0)
		return -EBUSY;
	q20_cap_crumb_n = 0;
	why[0] = 0;
	if (sb)
		q20_sb_camera(true);		/* the multimedia fabric up, as for a held camera */
	rc = q20_cap_pll2_on(why, sizeof(why));
	if (rc) {
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "pll2: %s (%d); a stream would run on PLL8",
			 why, rc);
	} else {
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result),
			 "pll2: locked (MODE 0x%x STATUS 0x%x); %s", mm_r(MM_PLL2_MODE),
			 mm_r(MM_PLL2_STATUS), q20_cap_found.pll2_found_on ?
			 "it was found running and stays on" : q20_cap_found.pll2_shared ?
			 "it runs for the GPU's clock and stays on" : "stopped again");
		q20_cap_pll2_off();
	}
	if (sb)
		q20_sb_camera(false);
	q20_cap_note("%s", q20_cap.grab_result);
	return rc;
}

/*
 * Test node "fe": the camera held (sensor powered, not streaming), the front
 * end on (clocks, footswitch, VFE version, SMMU, VFE reset) and off again.
 * No CSID, CSIPHY or ISPIF access, no write master.
 */
static int q20_cap_fe_check(int cam)
{
	const struct q20_cap_sensor *s;
	size_t n;
	int rc;

	if (q20_cap.user >= 0 || q20_cap.node[0].streaming || q20_cap.node[1].streaming)
		return -EBUSY;
	rc = q20_cap_power_on(cam);
	s = q20_cap_sens[cam];
	if (rc)
		goto out;
	q20_cap_crumb_n = 0;
	q20_cap_crumb("fe: %s front end on and off; no receiver, no stream", s->name);
	rc = q20_cap_fe_on(s);
	if (!rc) {
		n = strlen(q20_cap_info);
		q20_cap_clocks_report(q20_cap_info + n, sizeof(q20_cap_info) - n);
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "fe %s: on and off on %s, VFE 0x%x, RDI0 config at 0x%03x",
			 s->name, q20_cap_plans[q20_cap_plan_now].pll2 ? "PLL2" : "PLL8",
			 q20_cap_found.vfe_version, q20_cap_rdi_reg);
		q20_cap_fe_off();
	}
	q20_cap_power_off("fe check done");
out:
	if (rc)
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "fe %s: failed (%d): %s", s->name, rc,
			 q20_cap.last_err);
	q20_cap_note("%s", q20_cap.grab_result);
	return rc;
}

/* What arrives at the CSID: headers of the packets caught at random moments of a second (reads, status clears) */
static void q10_cam_census(void)
{
	static struct { u8 kind; u32 v, n; } t[48];
	static const u8 reg[3] = { 0x68, 0x6C, 0x70 };
	static const char * const nm[3] = { "unmapped long", "mapped long", "short" };
	void __iomem *b = q20_cap.csid[0];
	unsigned long end = jiffies + HZ;
	u32 st = 0, tot0 = readl_relaxed(b + 0x8C), loops = 0;
	int i, k, nt = 0;
	size_t n;

	while (time_before(jiffies, end)) {
		writel_relaxed(0xFFFFFFFF, b + 0x05C);
		mb();
		udelay(7 + loops % 13);
		st |= readl_relaxed(b + 0x64);
		for (k = 0; k < 3; k++) {
			u32 v = readl_relaxed(b + reg[k]);

			for (i = 0; i < nt; i++)
				if (t[i].kind == k && t[i].v == v)
					break;
			if (i == nt && nt < ARRAY_SIZE(t)) {
				t[nt].kind = k;
				t[nt].v = v;
				t[nt++].n = 0;
			}
			if (i < nt)
				t[i].n++;
		}
		if (!(++loops & 63))
			cond_resched();
	}
	n = strlen(q20_cap_info);
	n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n,
		       "census: %u looks, status seen 0x%08x, %u packets, ECC %u CRC %u\n", loops, st,
		       readl_relaxed(b + 0x8C) - tot0, readl_relaxed(b + 0x90), readl_relaxed(b + 0x94));
	for (i = 0; i < nt; i++)
		n += scnprintf(q20_cap_info + n, sizeof(q20_cap_info) - n,
			       "  %s 0x%08x (type 0x%02x vc %u length %u): %u\n", nm[t[i].kind], t[i].v,
			       t[i].v & 0x3f, (t[i].v >> 6) & 3, (t[i].v >> 8) & 0xffff, t[i].n);
}

/*
 * Test node "rx": the sensor streams for 1 s into CSIPHY, CSID, ISPIF RDI0
 * and the VFE's RDI0 input; no write master, so nothing is written to
 * memory.  Shows the ISPIF start-of-frame bits and the VFE RDI0 update.
 */
static int q20_cap_rx_run(int cam, bool bars)
{
	const struct q20_cap_sensor *s;
	u32 irqs, s0, s1, isp = 0, rdi = 0, upd = 0, raw0 = 0, raw1 = 0;
	const struct q20_cap_ifc *ifc;
	bool isp_ok;
	int rc;

	if (q20_cap.user >= 0 || q20_cap.node[0].streaming || q20_cap.node[1].streaming)
		return -EBUSY;
	rc = q20_cap_power_on(cam);
	s = q20_cap_sens[cam];
	if (rc)
		goto out;
	rc = q20_cap_sensor_prepare(s, 0, bars, NULL);
	if (rc) {
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "rx %s: sensor set-up failed (%d)",
			 s->name, rc);
		goto off;
	}
	spin_lock_irq(&q20_cap.irq_lock);
	q20_cap.status0_seen = 0;
	q20_cap.status1_seen = 0;
	spin_unlock_irq(&q20_cap.irq_lock);
	q20_cap.rx_only = true;
	rc = q20_cap_start_hw(Q20_CAP_GRAB, s, 0, 0, 0);
	if (rc) {
		q20_cap.rx_only = false;
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "rx %s: receiver start failed (%d): %s",
			 s->name, rc, q20_cap.last_err);
		goto off;
	}
	if (Q20_VAR(WMDUMP)) {
		msleep(5);
	}
	if (Q20_VAR(DUMP)) {
		msleep(100);
		q10_cam_census();
	} else {
		msleep(1000);
	}
	ifc = Q20_IFC;
	isp_ok = q20_cap_ready(Q20_BLK_ISPIF, s->csid, NULL, 0);
	if (isp_ok) {
		isp = readl_relaxed(q20_cap.ispif + ifc->irq_status);
		rdi = readl_relaxed(q20_cap.ispif + ifc->status_reg);
	}
	if (q20_cap_ready(Q20_BLK_VFE, 0, NULL, 0)) {
		upd = vfe_r(VFE_REG_UPDATE);
		raw0 = vfe_r(VFE_IRQ_STATUS_0);
		raw1 = vfe_r(VFE_IRQ_STATUS_1);
	}
	spin_lock_irq(&q20_cap.irq_lock);
	irqs = q20_cap.irqs - q20_cap.irqs_at_start;
	s0 = q20_cap.status0_seen;
	s1 = q20_cap.status1_seen;
	spin_unlock_irq(&q20_cap.irq_lock);
	q20_cap_stop_hw();
	q20_cap.rx_only = false;
	snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result),
		 "rx %s%s %s 1 s: ISPIF status 0x%08x (%s start of frame %s, overflow %s), %s status 0x%x; %u VFE interrupts (STATUS_0 seen 0x%08x, STATUS_1 seen 0x%08x: VFE %s %s; at the end REG_UPDATE 0x%x STATUS 0x%08x 0x%08x)%s",
		 s->name, bars ? " bars" : "", ifc->name, isp, ifc->name, isp & ifc->sof ? "seen" : "NOT seen",
		 isp & ifc->ovf ? "yes" : "no", ifc->name, rdi, irqs, s0, s1, ifc->name,
		 (s0 & ifc->upd_s0) || (s1 & ifc->upd_s1) || (raw0 & ifc->upd_s0) || (raw1 & ifc->upd_s1) ?
		 "frame start seen" : "frame start NOT seen", upd, raw0, raw1,
		 isp_ok ? "" : " (ISPIF not ready: not read)");
	rc = (isp & ifc->sof) ? 0 : -EIO;
off:
	q20_cap_power_off("test node done");
out:
	if (rc && q20_cap.grab_result[0] == 0)
		snprintf(q20_cap.grab_result, sizeof(q20_cap.grab_result), "rx %s: failed (%d): %s", s->name, rc,
			 q20_cap.last_err);
	q20_cap_note("%s", q20_cap.grab_result);
	return rc;
}

static int q20_cap_cmd(char *cmd)
{
	char *w[5] = { NULL, NULL, NULL, NULL, NULL };
	int nw = 0, cam = -1, i, secs = 0, rc;
	bool bars = false, full = false, pll8 = false;

	while (nw < 5 && (w[nw] = strsep(&cmd, " ")) != NULL)
		if (*w[nw])
			nw++;
	if (nw == 0)
		return -EINVAL;
	for (i = 1; i < nw && strcmp(w[0], "csid") && strcmp(w[0], "order") && strcmp(w[0], "rdi") &&
		    strcmp(w[0], "var") && strcmp(w[0], "path"); i++) {
		if (!strcmp(w[i], "rear"))
			cam = Q20_CAM_REAR;
		else if (!strcmp(w[i], "front"))
			cam = Q20_CAM_FRONT;
		else if (!strcmp(w[i], "bars"))
			bars = true;
		else if (!strcmp(w[i], "full"))
			full = true;
		else if (!strcmp(w[i], "pll8"))
			pll8 = true;
		else if (kstrtoint(w[i], 10, &secs) || secs < 1 || secs > 30)
			return -EINVAL;
	}
	if (!strcmp(w[0], "clocks")) {
		q20_cap_clocks_report(q20_cap_info, sizeof(q20_cap_info));
		return 0;
	}
	if (!strcmp(w[0], "smmu")) {
		if (q20_cap.user >= 0)
			return -EBUSY;
		return q20_cap_smmu_report(q20_cap_info, sizeof(q20_cap_info));
	}
	if (!strcmp(w[0], "csid") && nw == 2) {
		/* the CID 0 decode for the next start: payload bytes (8-bit), 10-bit, BB10's PIX value */
		q20_cap_cid_forced = true;
		if (!strcmp(w[1], "auto"))
			q20_cap_cid_forced = false;
		else if (!strcmp(w[1], "df8"))
			q20_cap_cid_cfg = 0x13;
		else if (!strcmp(w[1], "df10"))
			q20_cap_cid_cfg = 0x23;
		else if (!strcmp(w[1], "bb10"))
			q20_cap_cid_cfg = 0x21;
		else
			return -EINVAL;
		return 0;
	}
	if (!strcmp(w[0], "rdi") && nw == 2) {
		/* where the VFE's RDI0 config goes: VFE33's own register, VFE32's PIXEL_IF_CFG, or by version */
		if (!strcmp(w[1], "734")) {
			q20_cap_rdi_reg = VFE33_RDI0_CFG;
			q20_cap_rdi_reg_forced = true;
		} else if (!strcmp(w[1], "6fc")) {
			q20_cap_rdi_reg = VFE_PIXEL_IF_CFG;
			q20_cap_rdi_reg_forced = true;
		} else if (!strcmp(w[1], "auto")) {
			q20_cap_rdi_reg_forced = false;
		} else {
			return -EINVAL;
		}
		return 0;
	}
	if (!strcmp(w[0], "var") && nw == 3) {
		/* a variant of the VFE set-up for the next start */
		int v;

		if (kstrtoint(w[2], 10, &v) || v < 0 || v > 1)
			return -EINVAL;
		for (i = 0; i < Q20_VAR_N; i++)
			if (!strcmp(w[1], q20_cap_var_name[i])) {
				if (v)
					set_bit(i, &q20_cap_var);
				else
					clear_bit(i, &q20_cap_var);
				return 0;
			}
		return -EINVAL;
	}
	if (!strcmp(w[0], "path") && nw == 2) {
		/* the ISPIF interface and VFE input of the next start */
		for (i = 0; i < Q20_PATH_N; i++)
			if (!strcasecmp(w[1], q20_cap_ifcs[i].name) || (i == Q20_PATH_PIX0 && !strcmp(w[1], "pix"))) {
				if (q20_cap.running || q20_cap.node[0].q.num_buffers || q20_cap.node[1].q.num_buffers)
					return -EBUSY;	/* the frame layout of allocated buffers would change */
				q20_cap_path = i;
				return 0;
			}
		return -EINVAL;
	}
	if (!strcmp(w[0], "wmdump") && nw == 1) {
		if (!q20_cap.running) {
			strlcpy(q20_cap.grab_result, "wmdump: no stream runs (grab and rx do it by themselves with var wmdump 1)",
				sizeof(q20_cap.grab_result));
			return -ENODEV;
		}
		q20_cap_wmdump("on request");
		return 0;
	}
	if (!strcmp(w[0], "ispif") && nw == 1) {
		/* read only: ISPIF 0x000-0x2FF of a running stream (V4L2) */
		if (!q20_cap.running) {
			strlcpy(q20_cap.grab_result, "ispif: no stream runs (grab and rx dump it by themselves with var dump 1)",
				sizeof(q20_cap.grab_result));
			return -ENODEV;
		}
		q20_cap_dump_ispif();
		return 0;
	}
	if (!strcmp(w[0], "dump") && nw == 1) {
		/* read only: the register windows of a running stream (V4L2) */
		if (!q20_cap.running) {
			strlcpy(q20_cap.grab_result, "dump: no stream runs (grab and rx dump by themselves with var dump 1)",
				sizeof(q20_cap.grab_result));
			return -ENODEV;
		}
		q20_cap_dump("on request");
		return 0;
	}
	if (!strcmp(w[0], "free")) {
		q20_cap_mem_free(q20_cap.grab);
		q20_cap.grab = NULL;
		return 0;
	}
	if (!strcmp(w[0], "pll2") && nw == 1)
		return q20_cap_pll2_check();
	if (cam < 0)
		return -EINVAL;
	/* "pll8": this command runs on PLL8 alone, whatever q20_cam= asked for */
	q20_cap.plan_force = pll8 ? 0 : -1;
	rc = -EINVAL;
	if (!strcmp(w[0], "fe"))
		rc = q20_cap_fe_check(cam);
	else if (!strcmp(w[0], "rx"))
		rc = q20_cap_rx_run(cam, bars);
	else if (!strcmp(w[0], "grab"))
		rc = q20_cap_grab_run(cam, bars, full, 0);
	else if (!strcmp(w[0], "stream") && secs)
		rc = q20_cap_grab_run(cam, bars, full, secs);
	q20_cap.plan_force = -1;
	return rc;
}

static int q20_cap_proc_show(struct seq_file *m, void *v)
{
	int i;

	mutex_lock(&q20_cap.lock);
	seq_printf(m, "state: %s; held %s; receiver %s; user %s\n",
		   q20_cap.ready ? "ready" : "not ready",
		   q20_cap.held >= 0 ? q20_cap_sens[q20_cap.held]->name : "none",
		   q20_cap.running ? "running" : "stopped",
		   q20_cap.user < 0 ? "none" : q20_cap.user == Q20_CAP_GRAB ? "test node" :
		   q20_cap_sens[q20_cap.user]->name);
	seq_printf(m, "flags: dead %d asleep %d; clock plan %s; CSID CID0 cfg 0x%02x%s\n", q20_cap.dead,
		   q20_cap.asleep, q20_cap_plans[q20_cap.running ? q20_cap_plan_now : q20_cap_plan_idx].name,
		   q20_cap_cid_now(), q20_cap_cid_forced ? " (echo csid)" : " (by path)");
	seq_printf(m, "variants (echo var <name> 0|1):");
	for (i = 0; i < Q20_VAR_N; i++)
		seq_printf(m, " %s=%d", q20_cap_var_name[i], test_bit(i, &q20_cap_var) ? 1 : 0);
	seq_printf(m, "; RDI0 word of bb10rdi 0 at 0x%03x%s; path %s (echo path rdi0|rdi1|pix)\n", q20_cap_rdi_reg,
		   q20_cap_rdi_reg_forced ? " (echo rdi)" : " (by VFE version)", q20_cap_ifcs[q20_cap_path].name);
	for (i = 0; i < Q20_CAM_NCAMS; i++)
		seq_printf(m, "node %s: owner %s, streaming %d, mode %s, buffers %u\n",
			   q20_cap_sens[i]->name, q20_cap.node[i].owner ? "yes" : "no",
			   q20_cap.node[i].streaming, q20_cap_sens[i]->modes[q20_cap.node[i].mode].name,
			   q20_cap.node[i].q.num_buffers);
	seq_printf(m, "frames: seq %u delivered %u dropped %u overflows %u bus errors %u irqs %u\n",
		   q20_cap.seq, q20_cap.delivered, q20_cap.dropped, q20_cap.overflows,
		   q20_cap.errors_bus, q20_cap.irqs);
	seq_printf(m, "status seen: VFE IRQ_STATUS_0 0x%08x IRQ_STATUS_1 0x%08x (OR of all)\n",
		   q20_cap.status0_seen, q20_cap.status1_seen);
	seq_printf(m, "counters: starts %lu stops %lu stalls %lu storms %lu\n",
		   q20_cap.starts, q20_cap.stops, q20_cap.stalls, q20_cap.storms);
	seq_printf(m, "memory: %lu bytes in CMA blocks (limit %d)\n",
		   (unsigned long)atomic_read(&q20_cap.mem_pages) << PAGE_SHIFT, Q20_CAP_MEM_MAX);
	seq_printf(m, "last error: %s\n", q20_cap.last_err[0] ? q20_cap.last_err : "-");
	if (q20_cap.grab) {
		const struct q20_cap_mode *md = &q20_cap_sens[q20_cap.grab_cam]->modes[q20_cap.grab_mode];

		seq_printf(m, "frame: %s %ux%u stride %u size %u %s fourcc %.4s%s (/proc/q20_cam_frame)\n",
			   q20_cap_sens[q20_cap.grab_cam]->name, md->width, md->height,
			   q20_cap.grab_stride, q20_cap.grab_bytes,
			   q20_cap.grab_qcom ? "YUV 4:2:2" : "packing mipi10",
			   (const char *)&q20_cap.node[q20_cap.grab_cam].fourcc,	/* the Bayer order (MIPI code) */
			   q20_cap.grab_bars ? " colour bars" : "");
	} else {
		seq_puts(m, "frame: none\n");
	}
	seq_printf(m, "result: %s\n", q20_cap.grab_result[0] ? q20_cap.grab_result : "-");
	seq_printf(m, "report:\n%s", q20_cap_info[0] ? q20_cap_info : "  -\n");
	seq_printf(m, "log:\n%s", q20_cap.log);
	mutex_unlock(&q20_cap.lock);
	return 0;
}

static int q20_cap_proc_open(struct inode *inode, struct file *file)
{
	return single_open(file, q20_cap_proc_show, NULL);
}

static ssize_t q20_cap_proc_write(struct file *file, const char __user *ubuf, size_t count, loff_t *ppos)
{
	char buf[48];
	size_t n = min(count, sizeof(buf) - 1);
	int rc;

	if (copy_from_user(buf, ubuf, n))
		return -EFAULT;
	buf[n] = 0;
	mutex_lock(&q20_cap.lock);
	if (!q20_cap.ready || q20_cap.dead || q20_cap.asleep) {
		rc = -EBUSY;
	} else {
		q20_cap.grab_result[0] = 0;
		q20_cap_info[0] = 0;
		rc = q20_cap_cmd(strim(buf));
	}
	mutex_unlock(&q20_cap.lock);
	/* a command that ran writes its result to the file; the write itself succeeds */
	return rc == -EINVAL || rc == -EBUSY ? rc : count;
}

static const struct file_operations q20_cap_proc_fops = {
	.owner = THIS_MODULE,
	.open = q20_cap_proc_open,
	.read = seq_read,
	.write = q20_cap_proc_write,
	.llseek = seq_lseek,
	.release = single_release,
};

/*
 * Full-size stills while the preview runs (BB10's ispM9moCaptureZsl): after
 * 02,6a = 3 the chip sends one frame with data type 0x30 on virtual channel 1:
 * 0x9000 bytes of information (big endian: its size, the JPEG's size, ...),
 * the JPEG file of the full-size picture, padding up to the size of 0b,0f.
 * The receiver is switched to that channel for it, the chip itself never
 * leaves monitor mode; then the preview goes on in its buffers.
 */
#define Q10_STILL_LINES	(0x380000 / 2048)
static const struct q20_cap_mode q10_cam_still_modes[] = {
	{ "still", 1024, Q10_STILL_LINES, 1000, 1000, 0, 0 },		/* rear */
	{ "still", 1024, 0x200000 / 2048, 1000, 1000, 0, 0 },		/* front */
};
static struct q20_cap_mem *q10_still;
static u32 q10_still_size, q10_still_frame = 3;
module_param_named(zsl, q10_still_frame, uint, 0600);
static u32 q10_still_dt = 0x30, q10_still_vc = 1;
module_param_named(still_dt, q10_still_dt, uint, 0600);
module_param_named(still_vc, q10_still_vc, uint, 0600);
static u32 q10_still_census;
module_param_named(still_census, q10_still_census, uint, 0600);
static void q10_cam_census(void);

static dma_addr_t q10_cam_slot(int i)
{
	if (q20_cap.user >= 0 && q20_cap.user < Q20_CAM_NCAMS && q20_cap.slot_vb[i])
		return *(dma_addr_t *)vb2_plane_cookie(&q20_cap.slot_vb[i]->vb, 0);
	return q20_cap.slot_addr[i];
}

static int q10_cam_still_take(void)
{
	const struct q20_cap_sensor *s;
	const struct q20_cap_mode *m = q20_cap.mode;
	int user = q20_cap.user, rc, rc2, step = 0;
	bool done = q20_cap.grab_done;
	u32 en = 0, dt = q10_cam_dt, irqs, st0, st1;
	unsigned long flags;
	dma_addr_t a[2];
	u32 pkt[3] = { 0, 0, 0 };
	int i;
	ktime_t t0 = ktime_get();

	if (!q20_cap.running || q20_cap.failed || q20_cap.held < 0 || user < 0)
		return -ENODEV;
	s = q20_cap_sens[q20_cap.held];
	q10_still_size = 0;
	if (!q10_still)
		q10_still = q20_cap_mem_alloc(2048 * Q10_STILL_LINES);
	if (!q10_still)
		return -ENOMEM;
	memset(q10_still->vaddr, 0, q10_still->size);
	q20_cap_mem_for_device(q10_still);
	cancel_delayed_work(&q20_cap.watchdog);
	q20_cap_rx_stop();
	a[0] = q10_cam_slot(0);
	a[1] = q10_cam_slot(1);
	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	q20_cap.user = Q20_CAP_GRAB;
	q20_cap.grab_done = true;
	q20_cap.grab_frames = 0;
	irqs = q20_cap.irqs;
	q20_cap.status0_seen = q20_cap.status1_seen = 0;
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
	q10_cam_dt = q10_still_dt;
	q10_cam_vc = q10_still_vc & 3;
	rc = q20_cap_rx_start(s, &q10_cam_still_modes[s->cam == Q20_CAM_FRONT], q10_still->dma, q10_still->dma);
	q10_cam_dt = dt;
	if (rc)
		q10_cam_vc = 0;
	if (!rc) {
		rc = q10_m9mo_rd(0x00, 0x10, 1, &en);
		if (!rc)
			rc = q10_m9mo_wr(0x00, 0x10, 1, en | 0x88);
		q10_m9mo_wait(0x88, 0);
		if (!rc)
			pkt[0] = readl_relaxed(q20_cap.csid[q20_cap_found.csi] + 0x8C), rc = q10_m9mo_wr(0x02, 0x6a, 1, q10_still_frame);
		if (!rc && q10_still_census) {
			char *p = q20_cap_info, *l;

			q20_cap_info[0] = 0;
			q10_cam_census();
			while ((l = strsep(&p, "\n")) != NULL)
				if (*l)
					q20_cap_note("cen: %s", l);
			q20_cap_info[0] = 0;
		}
		for (i = 0; i < 800 && !rc && !q20_cap.grab_frames; i++)
			msleep(5);
		if (!rc && q20_cap.grab_frames)
			step = 4;
		q10_m9mo_wr(0x00, 0x10, 1, en);
		pkt[1] = readl_relaxed(q20_cap.csid[q20_cap_found.csi] + 0x8C);
		q10_m9mo_wait(0x88, 1);		/* read and forget its interrupts */
		pkt[2] = readl_relaxed(q20_cap.csid[q20_cap_found.csi] + 0x8C);
		q20_cap_note("still: packets %u, then %u", pkt[1] - pkt[0], pkt[2] - pkt[1]);
		q20_cap_rx_stop();
		q10_cam_vc = 0;
	}
	q20_cap_mem_for_cpu(q10_still);
	irqs = q20_cap.irqs - irqs;
	st0 = q20_cap.status0_seen;
	st1 = q20_cap.status1_seen;
	rc2 = q20_cap_rx_start(s, m, a[0], a[1]);
	spin_lock_irqsave(&q20_cap.irq_lock, flags);
	q20_cap.user = user;
	q20_cap.grab_done = done;
	q20_cap.failed = rc2 != 0;
	if (rc2)
		strlcpy(q20_cap.fail_why, "receiver not started after a still", sizeof(q20_cap.fail_why));
	q20_cap.ovf_run = 0;
	q20_cap.ovf_since = true;	/* the first frame may be cut */
	q20_cap.last_frame = ktime_get();
	spin_unlock_irqrestore(&q20_cap.irq_lock, flags);
	q20_cap_watchdog_arm(250);
	q20_cap_note("still: step %d (%d), %u VFE interrupts (0x%08x 0x%08x), %lld ms, preview %d", step, rc, irqs, st0, st1,
		     ktime_to_ms(ktime_sub(ktime_get(), t0)), rc2);
	if (step == 4)
		q10_still_size = 2048 * Q10_STILL_LINES;
	return step == 4 ? 0 : rc < 0 ? rc : -EIO;
}

static ssize_t q10_cam_still_write(struct file *file, const char __user *ubuf, size_t count, loff_t *ppos)
{
	int rc = -EBUSY;

	mutex_lock(&q20_cap.lock);
	if (q20_cap.ready && !q20_cap.dead && !q20_cap.asleep)
		rc = q10_cam_still_take();
	mutex_unlock(&q20_cap.lock);
	return rc ? rc : count;
}

static ssize_t q10_cam_still_read(struct file *file, char __user *ubuf, size_t count, loff_t *ppos)
{
	ssize_t rc = 0;

	mutex_lock(&q20_cap.lock);
	if (q10_still)
		rc = simple_read_from_buffer(ubuf, count, ppos, q10_still->vaddr, q10_still->size);
	mutex_unlock(&q20_cap.lock);
	return rc;
}

static const struct file_operations q10_cam_still_fops = {
	.owner = THIS_MODULE,
	.read = q10_cam_still_read,
	.write = q10_cam_still_write,
	.llseek = default_llseek,
};

static ssize_t q20_cap_frame_read(struct file *file, char __user *ubuf, size_t count, loff_t *ppos)
{
	ssize_t rc = 0;

	mutex_lock(&q20_cap.lock);
	if (q20_cap.grab && q20_cap.user != Q20_CAP_GRAB) {
		const struct q20_cap_mode *md = &q20_cap_sens[q20_cap.grab_cam]->modes[q20_cap.grab_mode];

		rc = simple_read_from_buffer(ubuf, count, ppos, q20_cap.grab->vaddr,
					     q20_cap.grab_bytes ? q20_cap.grab_bytes : q20_cap_size(md));
	}
	mutex_unlock(&q20_cap.lock);
	return rc;
}

static const struct file_operations q20_cap_frame_fops = {
	.owner = THIS_MODULE,
	.read = q20_cap_frame_read,
	.llseek = default_llseek,
};

/* ======================================================================== */
/* Suspend, reboot, panic                                                   */
/* ======================================================================== */

static int q20_cap_pm_event(struct notifier_block *nb, unsigned long ev, void *p)
{
	switch (ev) {
	case PM_SUSPEND_PREPARE:
	case PM_HIBERNATION_PREPARE:
		mutex_lock(&q20_cap.lock);
		q20_cap.asleep = true;
		if (q20_cap.running && q20_cap.user < Q20_CAM_NCAMS)
			q20_cap_fail("suspend");
		q20_cap_power_off("suspend");
		mutex_unlock(&q20_cap.lock);
		break;
	case PM_POST_SUSPEND:
	case PM_POST_HIBERNATION:
		mutex_lock(&q20_cap.lock);
		q20_cap.asleep = false;
		mutex_unlock(&q20_cap.lock);
		break;
	}
	return NOTIFY_DONE;
}

static struct notifier_block q20_cap_pm_nb = {
	.notifier_call = q20_cap_pm_event,
	.priority = 1,			/* before board-q20-camera.c's */
};

static int q20_cap_reboot_event(struct notifier_block *nb, unsigned long ev, void *p)
{
	mutex_lock(&q20_cap.lock);
	q20_cap.dead = true;
	if (q20_cap.running && q20_cap.user < Q20_CAM_NCAMS)
		q20_cap_fail("reboot");
	q20_cap_power_off("reboot");
	mutex_unlock(&q20_cap.lock);
	return NOTIFY_DONE;
}

static struct notifier_block q20_cap_reboot_nb = {
	.notifier_call = q20_cap_reboot_event,
	.priority = INT_MAX,
};

/* Before board-q20-camera.c's (which takes the sensor pins and MCLK down). */
static int q20_cap_panic_event(struct notifier_block *nb, unsigned long ev, void *p)
{
	if (q20_cap.fe_on) {
		q20_cap_emergency();
		pr_emerg("q10: cam: panic while capturing: VFE masked and halted, receiver and clocks off\n");
	}
	return NOTIFY_DONE;
}

static struct notifier_block q20_cap_panic_nb = {
	.notifier_call = q20_cap_panic_event,
	.priority = INT_MAX,
};

/* ======================================================================== */
/* Start                                                                    */
/* ======================================================================== */

static u64 q20_cap_dma_mask = DMA_BIT_MASK(32);

/* late_initcall, after board-q20-camera.c (Makefile order).  Nothing is powered. */
static int __init q10_cam_init(void)
{
	struct proc_dir_entry *pde;
	int rc, i;


	q10_release_contig = (void *)kallsyms_lookup_name("dma_release_from_contiguous");
	if (!q10_release_contig)
		return -ENOENT;
	spin_lock_init(&q20_cap.irq_lock);
	INIT_DELAYED_WORK(&q20_cap.idle_off, q20_cap_idle_fn);
	INIT_DELAYED_WORK(&q20_cap.watchdog, q20_cap_watchdog_fn);
	init_waitqueue_head(&q20_cap.grab_wq);
	rc = q20_cap_map();
	if (rc) {
		pr_err("q10: cam: register blocks not mapped (%d): off\n", rc);
		return rc;
	}
	q20_cap.pdev = platform_device_register_simple("q20-cam", -1, NULL, 0);
	if (IS_ERR(q20_cap.pdev)) {
		pr_err("q10: cam: no platform device: off\n");
		q20_cap.pdev = NULL;
		return 0;
	}
	q20_cap.pdev->dev.dma_mask = &q20_cap_dma_mask;
	q20_cap.pdev->dev.coherent_dma_mask = DMA_BIT_MASK(32);
	/*
	 * No driver is bound to this platform device: with an empty name
	 * v4l2_device_register() would print dev->driver->name (NULL).
	 */
	strlcpy(q20_cap.v4l2.name, "q20-cam", sizeof(q20_cap.v4l2.name));
	rc = v4l2_device_register(&q20_cap.pdev->dev, &q20_cap.v4l2);
	if (rc) {
		pr_err("q10: cam: v4l2_device_register %d: off\n", rc);
		return rc;
	}
	for (i = 0; i < Q20_CAM_NCAMS; i++) {
		rc = q20_cap_node_init(i);
		if (rc) {
			pr_err("q10: cam: %s node not registered (%d)\n", q20_cap_sens[i]->name, rc);
			return 0;
		}
		pr_info("q10: cam: %s on /dev/video%d (%s)\n", q20_cap_sens[i]->name,
			q20_cap.node[i].vdev.num, q20_cap.node[i].vdev.name);
	}
	register_pm_notifier(&q20_cap_pm_nb);
	register_reboot_notifier(&q20_cap_reboot_nb);
	atomic_notifier_chain_register(&panic_notifier_list, &q20_cap_panic_nb);
	if (!proc_create("q20_cam_cap", S_IRUSR | S_IWUSR, NULL, &q20_cap_proc_fops) ||
	    !proc_create("q20_cam_frame", S_IRUSR, NULL, &q20_cap_frame_fops) ||
	    !(pde = proc_create("q20_cam_still", 0660, NULL, &q10_cam_still_fops)))
		pr_err("q10: cam: /proc nodes missing\n");
	else
		pde->gid = 1006;		/* Android's camera group: the camera HAL takes the stills */
	q20_cap_plan_idx = q20_cap_pll2 ? 1 : 0;
	q20_cap_plan_now = q20_cap_plan_idx;
	q20_cap_pll2_boot[0] = mm_r(MM_PLL2_MODE);
	q20_cap_pll2_boot[1] = mm_r(MM_PLL2_L);
	q20_cap_pll2_boot[2] = mm_r(MM_PLL2_M);
	q20_cap_pll2_boot[3] = mm_r(MM_PLL2_N);
	q20_cap_pll2_boot[4] = mm_r(MM_PLL2_CONFIG);
	pr_info("q10: cam: clock plan %s; PLL2 found MODE 0x%x L %u M %u N %u CONFIG 0x%x TEST_CTL 0x%x STATUS 0x%x\n",
		q20_cap_plans[q20_cap_plan_idx].name, q20_cap_pll2_boot[0], q20_cap_pll2_boot[1],
		q20_cap_pll2_boot[2], q20_cap_pll2_boot[3], q20_cap_pll2_boot[4], mm_r(MM_PLL2_TEST_CTL),
		mm_r(MM_PLL2_STATUS));
	q10_still = q20_cap_mem_alloc(2048 * Q10_STILL_LINES);
	if (!q10_still)
		pr_err("q10: cam: no block for the stills yet\n");
	q20_cap.ready = true;
	pr_info("q10: cam: ready, nothing powered (V4L2 nodes, /proc/q20_cam_cap)\n");
	return 0;
}

static void __exit q10_cam_exit(void)
{
	int i;

	remove_proc_entry("q20_cam_cap", NULL);
	remove_proc_entry("q20_cam_frame", NULL);
	remove_proc_entry("q20_cam_still", NULL);
	for (i = 0; i < Q20_CAM_NCAMS; i++)
		video_unregister_device(&q20_cap.node[i].vdev);
	mutex_lock(&q20_cap.lock);
	q20_cap.dead = true;
	q20_cap_power_off("module removed");
	q20_cap_mem_free(q20_cap.grab);
	q20_cap.grab = NULL;
	q20_cap_mem_free(q10_still);
	q10_still = NULL;
	mutex_unlock(&q20_cap.lock);
	cancel_work_sync(&q10_cam_af_work);
	cancel_delayed_work_sync(&q20_cap.watchdog);
	cancel_delayed_work_sync(&q20_cap.idle_off);
	cancel_delayed_work_sync(&q20_cap_pool_work);
	q20_cap_pool_flush();
	atomic_notifier_chain_unregister(&panic_notifier_list, &q20_cap_panic_nb);
	unregister_reboot_notifier(&q20_cap_reboot_nb);
	unregister_pm_notifier(&q20_cap_pm_nb);
	v4l2_device_unregister(&q20_cap.v4l2);
	platform_device_unregister(q20_cap.pdev);
	iounmap(q20_cap.vfe);
	iounmap(q20_cap.ispif);
	iounmap(q20_cap.smmu);
	for (i = 0; i < 2; i++) {
		iounmap(q20_cap.csid[i]);
		iounmap(q20_cap.phy[i]);
	}
}
module_init(q10_cam_init);
module_exit(q10_cam_exit);
MODULE_LICENSE("GPL v2");
