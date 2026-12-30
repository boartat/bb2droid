// SPDX-License-Identifier: GPL-2.0-only
/* Copyright The bb2droid Authors */
/* Copyright 2026 boartat (Q10 port) */
/*
 * BlackBerry Q10: Samsung M9MO camera processor: power and commands.
 *
 * Both cameras hang behind this chip.  Order, pins and words are BB10's
 * (measured on the phone and read from its camera service):
 *
 *   on:  TLMM 2 (1.2 V) high, 1 ms, TLMM 3 (1.8 V) high, L16 2.825 V,
 *        TLMM 78 (power) high, CAMCLK0 16 MHz, TLMM 54 (reset) high,
 *        then an edge on TLMM 76 says the chip has started.
 *   off: reset low, clock off, TLMM 78 low, 50 ms, L16 off, 10 ms,
 *        TLMM 3 low, 10 ms, TLMM 2 low, 50 ms.
 *
 * The chip's stored program is never written: in category 0x0F (flash)
 * only 57 = 1 (map the flash for reading) and 12 = 1 (start the camera
 * program) are sent, in 0x0D only the two registers BB10 sets, 0x0E never,
 * and memory writes are only BB10's three pin tables.
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/err.h>
#include <linux/gpio.h>
#include <linux/interrupt.h>
#include <linux/i2c.h>
#include <linux/ktime.h>
#include <linux/mutex.h>
#include <linux/notifier.h>
#include <linux/proc_fs.h>
#include <linux/reboot.h>
#include <linux/sched.h>
#include <linux/seq_file.h>
#include <linux/slab.h>
#include <linux/suspend.h>
#include <linux/uaccess.h>
#include <linux/wait.h>
#include <linux/workqueue.h>
#include <linux/msm_ssbi.h>
#include <mach/msm_iomap.h>
#include <mach/q20_rails.h>
#include <mach/q20_standby.h>

#include "q10_m9mo.h"

#define TLMM_CFG(n)	(MSM_TLMM_BASE + 0x1000 + 0x10 * (n))
#define TLMM_IO(n)	(MSM_TLMM_BASE + 0x1004 + 0x10 * (n))
#define IO_OUT		BIT(1)
#define MM(off)		(MSM_MMSS_CLK_CTL_BASE + (off))
#define MCLK_CC		0x140
#define MCLK_MD		0x144
#define MCLK_NS		0x148
#define CC_BRANCH	BIT(0)
#define CC_ROOT		BIT(2)
#define CC_MND		BIT(5)
#define CC_ON		(CC_BRANCH | CC_ROOT | CC_MND)

#define RPM(off)	(MSM_RPM_BASE + (off))
#define RPM_REQ(id)	RPM(0x600 + 4 * (id))
#define RPM_ACK(id)	RPM(0xA00 + 4 * (id))
#define RPM_CTRL(n)	RPM(0x400 + 4 * (n))
#define RPM_REQ_CTX_0	3
#define RPM_REQ_SEL_0	11
#define RPM_ACK_CTX_0	15
#define RPM_ACK_SEL_0	23
#define RPM_IPC		(MSM_APCS_GCC_BASE + 0x008)
#define L16_SEL		53
#define L16_ID0		163
#define L16_ID1		164
#define L16_PMIC	0x0CC

#define M9MO_ADDR	0x1f
#define PIN_INT		76
#define IDLE_OFF_S	60	/* powered by hand and nobody asks anything: off */

enum { P_1V2, P_1V8, P_PWR, P_RST, NPINS };
static const struct { u8 pin; u16 cfg; const char *name; } pins[NPINS] = {
	[P_1V2] = {  2, 0x200, "1.2 V" },
	[P_1V8] = {  3, 0x200, "1.8 V" },
	[P_PWR] = { 78, 0x201, "power" },
	[P_RST] = { 54, 0x200, "reset" },
};
static const u32 l16_on[2]  = { 0x00AB1B28, 0x0000012C };
static const u32 l16_off[2] = { 0x00800000, 0x00100000 };

static DEFINE_MUTEX(lock);
static struct i2c_adapter *adap;
static bool powered, l16_asked, mclk_on, rpm_dead, going_down, irq_ok, standby_held, kept;
static ktime_t t_on;
static atomic_t edges = ATOMIC_INIT(0);
static ktime_t t_edge;
static int edges_seen;
static u32 int_status;
static DECLARE_WAIT_QUEUE_HEAD(irq_wq);
static struct delayed_work idle_work;

static char logbuf[16384];
static int loglen;

static __printf(1, 2) void note(const char *fmt, ...)
{
	char line[256];
	va_list ap;
	s64 us = powered ? ktime_to_us(ktime_sub(ktime_get(), t_on)) : -1;

	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	pr_info("q10: m9mo: %s\n", line);
	if (loglen > (int)sizeof(logbuf) - 320) {	/* drop the older half */
		memmove(logbuf, logbuf + loglen / 2, loglen - loglen / 2);
		loglen -= loglen / 2;
	}
	loglen += scnprintf(logbuf + loglen, sizeof(logbuf) - loglen, "%9lld us  %s\n", us, line);
}

/* ---- pins, clock, rail ---- */

static void pin_set(int i, int on)
{
	__raw_writel(on ? IO_OUT : 0, TLMM_IO(pins[i].pin));
	mb();
}

static int pmic_rd(u16 addr, u8 *v)
{
	struct device *d = q20_rails_ssbi_get();
	u8 model = 0;
	int rc;

	if (!d)
		return -ENODEV;
	rc = msm_ssbi_read(d, Q20_PM_MODEL, &model, 1);
	if (!rc && model != Q20_PM_MODEL_PM8922)
		rc = -EIO;
	if (!rc)
		rc = msm_ssbi_read(d, addr, v, 1);
	put_device(d);
	return rc;
}

/* Everything as BB10 leaves it with the cameras closed? */
static int found_closed(void)
{
	u8 v = 0;
	int i, rc;

	for (i = 0; i < NPINS; i++) {
		u32 c = __raw_readl(TLMM_CFG(pins[i].pin)), o = __raw_readl(TLMM_IO(pins[i].pin));

		if ((c & 0x3ff) != pins[i].cfg || (o & 3)) {
			note("refused: TLMM %u (%s) cfg 0x%x io 0x%x", pins[i].pin, pins[i].name, c, o);
			return -EPERM;
		}
	}
	if ((__raw_readl(TLMM_CFG(5)) & 0x3ff) != 0x2c4) {
		note("refused: TLMM 5 (clock) cfg 0x%x", __raw_readl(TLMM_CFG(5)));
		return -EPERM;
	}
	if (readl_relaxed(MM(MCLK_CC)) != 0x80 || readl_relaxed(MM(MCLK_MD)) != 0x1f9 ||
	    readl_relaxed(MM(MCLK_NS)) != 0xfa00c002) {
		note("refused: CAMCLK0 0x%x 0x%x 0x%x", readl_relaxed(MM(MCLK_CC)),
		     readl_relaxed(MM(MCLK_MD)), readl_relaxed(MM(MCLK_NS)));
		return -EPERM;
	}
	if (__raw_readl(RPM(0)) != 3 || __raw_readl(RPM_ACK(L16_ID0)) != l16_off[0] ||
	    __raw_readl(RPM_ACK(L16_ID1)) != l16_off[1]) {
		note("refused: RPM %u, L16 0x%08x 0x%08x", __raw_readl(RPM(0)),
		     __raw_readl(RPM_ACK(L16_ID0)), __raw_readl(RPM_ACK(L16_ID1)));
		return -EPERM;
	}
	rc = pmic_rd(L16_PMIC, &v);
	if (rc || (v & BIT(7))) {
		note("refused: L16 at the PMIC: rc %d value 0x%02x", rc, v);
		return -EPERM;
	}
	return 0;
}

/* L16 with BB10's words only; polled, as board-q20-camera.c. */
static int l16_send(bool on)
{
	const u32 *w = on ? l16_on : l16_off;
	u32 sel[3] = { 0, BIT(L16_SEL - 32), 0 }, ctx = 0, a0, a1;
	bool sel_ok = true;
	int i, n;

	if (rpm_dead)
		return -EIO;
	if (__raw_readl(RPM_CTRL(RPM_ACK_CTX_0))) {
		note("L16 not sent: another RPM answer is waiting");
		return -EBUSY;
	}
	__raw_writel(w[0], RPM_REQ(L16_ID0));
	__raw_writel(w[1], RPM_REQ(L16_ID1));
	for (i = 0; i < 3; i++)
		__raw_writel(sel[i], RPM_CTRL(RPM_REQ_SEL_0 + i));
	__raw_writel(1, RPM_CTRL(RPM_REQ_CTX_0));
	mb();
	__raw_writel(4, RPM_IPC);
	mb();
	for (n = 0; n < 10000 && !ctx; n++) {
		ctx = __raw_readl(RPM_CTRL(RPM_ACK_CTX_0));
		if (!ctx)
			udelay(50);
	}
	for (i = 0; i < 3; i++)
		if (__raw_readl(RPM_CTRL(RPM_ACK_SEL_0 + i)) != sel[i])
			sel_ok = false;
	if (!ctx || (ctx & 0x7fffffff) != 1 || !sel_ok) {
		rpm_dead = true;
		note("L16 %s: no clean RPM answer (0x%08x): no further request until a restart",
		     on ? "on" : "off", ctx);
		return -EPROTO;
	}
	a0 = __raw_readl(RPM_ACK(L16_ID0));
	a1 = __raw_readl(RPM_ACK(L16_ID1));
	for (i = 0; i < 3; i++)
		__raw_writel(0, RPM_CTRL(RPM_ACK_SEL_0 + i));
	__raw_writel(0, RPM_CTRL(RPM_ACK_CTX_0));
	mb();
	if ((ctx & BIT(31)) || a0 != w[0] || a1 != w[1]) {
		note("L16 %s: rejected or changed (0x%08x 0x%08x)", on ? "on" : "off", a0, a1);
		return -ENOSPC;
	}
	return 0;
}

static int l16_wait(bool on)
{
	u8 v = 0;
	int ms, rc;

	for (ms = 0; ms < 20; ms++) {
		rc = pmic_rd(L16_PMIC, &v);
		if (rc)
			return rc;
		if (!!(v & BIT(7)) == on)
			return 0;
		usleep_range(1000, 1100);
	}
	return -ETIMEDOUT;
}

static void mclk(bool on)
{
	void __iomem *cc = MM(MCLK_CC);
	u32 v = readl_relaxed(cc);

	if (on) {
		writel_relaxed(v | CC_MND, cc);
		writel_relaxed(v | CC_MND | CC_ROOT, cc);
		writel_relaxed(v | CC_ON, cc);
	} else {
		writel_relaxed(v & ~CC_BRANCH, cc);
		writel_relaxed(v & ~(CC_BRANCH | CC_ROOT), cc);
		writel_relaxed(v & ~CC_ON, cc);
	}
	mb();
	mclk_on = on;
}

/* ---- interrupt line ---- */

static irqreturn_t m9mo_irq(int irq, void *p)
{
	t_edge = ktime_get();
	if (atomic_inc_return(&edges) > 20000)	/* a line that never rests */
		disable_irq_nosync(irq);
	wake_up(&irq_wq);
	return IRQ_HANDLED;
}

/* ---- I2C ---- */

static int xfer(u8 *w, int wl, u8 *r, int rl)
{
	struct i2c_msg m[2] = {
		{ .addr = M9MO_ADDR, .len = wl, .buf = w },
		{ .addr = M9MO_ADDR, .flags = I2C_M_RD, .len = rl, .buf = r },
	};
	int n = r ? 2 : 1, rc;

	if (!powered)
		return -ENODEV;
	rc = i2c_transfer(adap, m, n);
	return rc == n ? 0 : rc < 0 ? rc : -EIO;
}

int q10_m9mo_rd(u8 cat, u8 byte, int n, u32 *v)
{
	u8 w[5] = { 5, 1, cat, byte, n }, r[5] = { 0 };
	int i, rc;

	if (n < 1 || n > 4 || cat > 15)
		return -EINVAL;
	rc = xfer(w, 5, r, n + 1);
	if (rc)
		return rc;
	if (r[0] != n + 1)
		return (r[0] & 0xf0) == 0xf0 ? -EBUSY : -EPROTO;
	for (i = 0, *v = 0; i < n; i++)
		*v = *v << 8 | r[1 + i];
	return 0;
}
EXPORT_SYMBOL_GPL(q10_m9mo_rd);

static bool wr_allowed(u8 cat, u8 byte, int n, u32 v)
{
	switch (cat) {
	case 0x0f:	/* flash: only "map for reading" and "start the camera program" */
		return n == 1 && v == 1 && (byte == 0x57 || byte == 0x12);
	case 0x0e:
		return false;
	case 0x0d:	/* test: only BB10's two settings */
		return n == 1 && v <= 1 && (byte == 0xac || byte == 0xc6);
	default:
		return cat <= 0x0c;
	}
}

int q10_m9mo_wr(u8 cat, u8 byte, int n, u32 v)
{
	u8 w[8] = { n + 4, 2, cat, byte };
	int i;

	if (n < 1 || n > 4 || !wr_allowed(cat, byte, n, v)) {
		note("write %02x,%02x = 0x%x (%d) refused", cat, byte, v, n);
		return -EPERM;
	}
	for (i = 0; i < n; i++)
		w[4 + i] = v >> (8 * (n - 1 - i));
	return xfer(w, n + 4, NULL, 0);
}
EXPORT_SYMBOL_GPL(q10_m9mo_wr);

static int mem_rd(u32 a, u8 *out, int len)
{
	u8 w[8] = { 0, 3, a >> 24, a >> 16, a >> 8, a, 0, len }, r[67];
	int rc;

	if (len < 1 || len > 64)
		return -EINVAL;
	rc = xfer(w, 8, r, len + 3);
	if (rc)
		return rc;
	if ((r[1] << 8 | r[2]) != len)
		return -EPROTO;
	memcpy(out, r + 3, len);
	return 0;
}

/* BB10's three pin tables of the chip (words 4, 9, 13..15 and 9..11 are not 0). */
static int pin_tables(void)
{
	static const u32 at[3] = { 0x90001200, 0x90001000, 0x90001100 };
	static const u8 tab[3][16] = {
		{ [4] = 0xff, [9] = 0x0f, [13] = 0x07, [14] = 0xff, [15] = 0xff },
		{ 0 },
		{ [9] = 0x0c, [10] = 0x20, [11] = 0x10 },
	};
	u8 w[72];
	int t, i, rc;

	for (t = 0; t < 3; t++) {
		memset(w, 0, sizeof(w));
		w[1] = 8;
		for (i = 0; i < 4; i++)
			w[2 + i] = at[t] >> (24 - 8 * i);
		w[7] = 64;
		for (i = 0; i < 16; i++)
			w[8 + 4 * i + 3] = tab[t][i];
		rc = xfer(w, sizeof(w), NULL, 0);
		if (rc) {
			note("pin table %d: %d", t + 1, rc);
			return rc;
		}
	}
	return 0;
}

/* Wait for an edge; before the camera program runs that is all there is. */
static int wait_edge(int ms)
{
	long l = wait_event_timeout(irq_wq, atomic_read(&edges) != edges_seen, msecs_to_jiffies(ms));

	if (atomic_read(&edges) == edges_seen)
		return -ETIMEDOUT;
	edges_seen = atomic_read(&edges);
	return l >= 0 ? 0 : -EIO;
}

/* Wait until the chip reports one of @mask (0x1c | 0x1d << 8); the others are kept. */
int q10_m9mo_wait(u32 mask, int ms)
{
	ktime_t t0 = ktime_get();
	u32 a, b;
	int rc, left, i;

	for (;;) {
		if (int_status & mask) {
			rc = int_status & mask;
			int_status &= ~mask;
			return rc;
		}
		left = ms - (int)ktime_to_ms(ktime_sub(ktime_get(), t0));
		if (left <= 0 || wait_edge(left))
			return -ETIMEDOUT;
		for (i = 0; i < 10; i++) {	/* BB10: ten tries, 50 ms apart, while it is busy */
			rc = q10_m9mo_rd(0x00, 0x1c, 1, &a);
			if (rc != -EBUSY)
				break;
			msleep(50);
		}
		if (!rc)
			rc = q10_m9mo_rd(0x00, 0x1d, 1, &b);
		if (rc) {
			note("interrupt factor not read (%d)", rc);
			return rc;
		}
		int_status |= a | b << 8;
		note("interrupt 0x%x", a | b << 8);
	}
}
EXPORT_SYMBOL_GPL(q10_m9mo_wait);

/* ---- power ---- */

static void power_off(void)
{
	if (!powered)
		return;
	pin_set(P_RST, 0);
	if (mclk_on)
		mclk(false);
	pin_set(P_PWR, 0);
	msleep(50);
	if (l16_asked) {
		int rc = l16_send(false);

		if (rc)
			note("L16 NOT released (%d)", rc);
		else if (l16_wait(false))
			note("L16 still on at the PMIC");
		else
			l16_asked = false;
	}
	msleep(10);
	pin_set(P_1V8, 0);
	usleep_range(10000, 11000);
	pin_set(P_1V2, 0);
	msleep(50);
	note("off");
	powered = false;
	kept = false;
#ifdef CONFIG_Q20_STANDBY
	if (standby_held)
		q20_sb_camera(false);
#endif
	standby_held = false;
}

static int power_on(void)
{
	int rc;

	if (powered)
		return 0;
	if (going_down || rpm_dead || l16_asked || !irq_ok)
		return -EIO;
	rc = found_closed();
	if (rc)
		return rc;
#ifdef CONFIG_Q20_STANDBY
	q20_sb_camera(true);
#endif
	standby_held = true;
	int_status = 0;
	edges_seen = atomic_read(&edges);
	t_on = ktime_get();
	powered = true;
	pin_set(P_1V2, 1);
	usleep_range(1000, 1200);
	pin_set(P_1V8, 1);
	l16_asked = true;
	rc = l16_send(true);
	if (!rc)
		rc = l16_wait(true);
	if (rc) {
		note("L16 not on (%d)", rc);
		goto off;
	}
	pin_set(P_PWR, 1);
	mclk(true);
	udelay(10);
	note("rails and clock on: pins 0x%x 0x%x 0x%x, CAMCLK0 0x%x, bus SDA %u SCL %u",
	     __raw_readl(TLMM_IO(2)), __raw_readl(TLMM_IO(3)), __raw_readl(TLMM_IO(78)),
	     readl_relaxed(MM(MCLK_CC)), __raw_readl(TLMM_IO(20)) & 1, __raw_readl(TLMM_IO(21)) & 1);
	pin_set(P_RST, 1);
	rc = wait_edge(500);
	note("started: %s (line %u, edges %d)", rc ? "NO signal in 500 ms" : "signal seen",
	     __raw_readl(TLMM_IO(PIN_INT)) & 1, atomic_read(&edges));
	if (rc)
		goto off;
	rc = pin_tables();
	if (rc)
		goto off;
	return 0;
off:
	power_off();
	return rc;
}

/* The version BB10 checks before it starts the camera program: 0x6000..0xBFFE or refused. */
static int fw_check(u16 *ver)
{
	u8 v[2];
	int rc = q10_m9mo_wr(0x0f, 0x57, 1, 1);

	if (!rc)
		rc = mem_rd(0x18000018, v, 2);
	if (rc) {
		note("stored version not read (%d)", rc);
		return rc;
	}
	*ver = v[0] << 8 | v[1];
	note("stored program version %04x", *ver);
	return 0;
}

static int cam_start(void)
{
	static const struct { u8 c, b, n; const char *what; } ids[] = {
		{ 0, 0x00, 1, "customer" }, { 0, 0x01, 1, "project" }, { 0, 0x02, 2, "version" },
		{ 0, 0x04, 2, "hardware" }, { 0, 0x06, 2, "parameter" }, { 0, 0x08, 2, "awb" },
		{ 0, 0x0b, 1, "mode" }, { 0x0c, 0x32, 4, "metadata size" },
	};
	u32 v;
	int i, rc;

	rc = q10_m9mo_wr(0x0f, 0x12, 1, 1);
	if (!rc)
		rc = q10_m9mo_wait(1, 3000);
	if (rc < 0) {
		note("camera program did not start (%d)", rc);
		return rc;
	}
	note("camera program runs");
	rc = q10_m9mo_wr(0x0d, 0xac, 1, 1);
	if (rc)
		return rc;
	for (i = 0; i < ARRAY_SIZE(ids); i++) {
		rc = q10_m9mo_rd(ids[i].c, ids[i].b, ids[i].n, &v);
		if (rc)
			note("%s: not read (%d)", ids[i].what, rc);
		else
			note("%s: 0x%x", ids[i].what, v);
	}
	return 0;
}

int q10_m9mo_power(bool on)
{
	u16 ver;
	int rc = 0;

	mutex_lock(&lock);
	if (on) {
		if (powered) {
			rc = -EBUSY;
		} else {
			rc = power_on();
			if (!rc)
				rc = fw_check(&ver);
			if (!rc)
				rc = cam_start();
			if (rc)
				power_off();
			else
				kept = true;
		}
	} else {
		power_off();
	}
	mutex_unlock(&lock);
	return rc;
}
EXPORT_SYMBOL_GPL(q10_m9mo_power);

static void idle_fn(struct work_struct *w)
{
	mutex_lock(&lock);
	if (powered && !kept) {
		note("nobody asked for %d s", IDLE_OFF_S);
		power_off();
	}
	mutex_unlock(&lock);
}

/* ---- /proc/q10_m9mo ---- */

static int show(struct seq_file *m, void *v)
{
	mutex_lock(&lock);
	seq_printf(m, "powered %d, rpm_dead %d, edges %d, status 0x%x\n%s", powered, rpm_dead,
		   atomic_read(&edges), int_status, logbuf);
	mutex_unlock(&lock);
	return 0;
}

static int popen(struct inode *i, struct file *f)
{
	return single_open(f, show, NULL);
}

static ssize_t pwrite(struct file *f, const char __user *u, size_t count, loff_t *pos)
{
	char b[64];
	size_t n = min(count, sizeof(b) - 1);
	u32 c, r, k, v;
	u16 ver;
	int rc = 0;

	if (copy_from_user(b, u, n))
		return -EFAULT;
	b[n] = 0;
	strim(b);
	mutex_lock(&lock);
	if (!strcmp(b, "clear")) {
		loglen = 0;
		logbuf[0] = 0;
	} else if (!strcmp(b, "probe")) {		/* on, version, off */
		rc = power_on();
		if (!rc) {
			rc = fw_check(&ver);
			power_off();
		}
	} else if (!strcmp(b, "on")) {
		rc = power_on();
		if (!rc)
			rc = fw_check(&ver);
	} else if (!strcmp(b, "start")) {
		rc = cam_start();
	} else if (!strcmp(b, "off")) {
		power_off();
	} else if (sscanf(b, "rd %x %x %u", &c, &r, &k) == 3) {
		rc = q10_m9mo_rd(c, r, k, &v);
		note("rd %02x,%02x: %d 0x%x", c, r, rc, rc ? 0 : v);
	} else if (sscanf(b, "wr %x %x %u %x", &c, &r, &k, &v) == 4) {
		rc = q10_m9mo_wr(c, r, k, v);
		note("wr %02x,%02x = 0x%x: %d", c, r, v, rc);
	} else if (sscanf(b, "wait %x %u", &c, &k) == 2) {
		rc = q10_m9mo_wait(c, min(k, 5000u));
		note("wait 0x%x: %d", c, rc);
		rc = min(rc, 0);
	} else {
		rc = -EINVAL;
	}
	if (powered && !kept)
		schedule_delayed_work(&idle_work, IDLE_OFF_S * HZ);
	mutex_unlock(&lock);
	return rc ? rc : count;
}

static const struct file_operations fops = {
	.owner = THIS_MODULE, .open = popen, .read = seq_read, .write = pwrite,
	.llseek = seq_lseek, .release = single_release,
};

/* ---- start and end ---- */

static int on_reboot(struct notifier_block *nb, unsigned long ev, void *p)
{
	mutex_lock(&lock);
	going_down = true;
	power_off();
	mutex_unlock(&lock);
	return NOTIFY_DONE;
}
static struct notifier_block reboot_nb = { .notifier_call = on_reboot, .priority = INT_MAX };

static int on_panic(struct notifier_block *nb, unsigned long ev, void *p)
{
	if (powered) {		/* the rail is left to the restart */
		pin_set(P_RST, 0);
		if (mclk_on)
			mclk(false);
		pin_set(P_PWR, 0);
		pin_set(P_1V8, 0);
		pin_set(P_1V2, 0);
	}
	return NOTIFY_DONE;
}
static struct notifier_block panic_nb = { .notifier_call = on_panic };

static int __init m9mo_init(void)
{
	int rc;

	adap = i2c_get_adapter(4);
	if (!adap) {
		pr_err("q10: m9mo: no camera bus (load q10_cambus first)\n");
		return -ENODEV;
	}
	INIT_DELAYED_WORK(&idle_work, idle_fn);
	pr_info("q10: m9mo: TLMM 76 cfg 0x%x io 0x%x\n", __raw_readl(TLMM_CFG(PIN_INT)),
		__raw_readl(TLMM_IO(PIN_INT)));
	rc = gpio_request(PIN_INT, "ISP_INT_N");
	if (rc)
		goto put;
	gpio_direction_input(PIN_INT);
	rc = request_irq(gpio_to_irq(PIN_INT), m9mo_irq, IRQF_TRIGGER_RISING, "q10-m9mo", &irq_wq);
	if (rc)
		goto gpio;
	irq_ok = true;
	if (!proc_create("q10_m9mo", S_IRUSR | S_IWUSR, NULL, &fops)) {
		rc = -ENOMEM;
		goto irq;
	}
	register_reboot_notifier(&reboot_nb);
	atomic_notifier_chain_register(&panic_notifier_list, &panic_nb);
	pr_info("q10: m9mo: ready, nothing powered\n");
	return 0;
irq:
	free_irq(gpio_to_irq(PIN_INT), &irq_wq);
gpio:
	gpio_free(PIN_INT);
put:
	i2c_put_adapter(adap);
	return rc;
}

static void __exit m9mo_exit(void)
{
	remove_proc_entry("q10_m9mo", NULL);
	mutex_lock(&lock);
	power_off();
	mutex_unlock(&lock);
	cancel_delayed_work_sync(&idle_work);
	atomic_notifier_chain_unregister(&panic_notifier_list, &panic_nb);
	unregister_reboot_notifier(&reboot_nb);
	free_irq(gpio_to_irq(PIN_INT), &irq_wq);
	gpio_free(PIN_INT);
	i2c_put_adapter(adap);
}
module_init(m9mo_init);
module_exit(m9mo_exit);
MODULE_LICENSE("GPL v2");
