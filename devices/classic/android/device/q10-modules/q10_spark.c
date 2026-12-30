// SPDX-License-Identifier: GPL-2.0-only
// Copyright The bb2droid Authors
// Copyright 2026 boartat (Q10 port)
/*
 * BlackBerry Q10: the headset jack.
 *
 * The chip between the codec's headphone outputs (HPHL, HPHR), its AMIC2
 * input and the jack is a TI part of the family BB10 calls "Spark" (I2C
 * 0x40 on GSBI9, ID register 0x0B = 0x40).  It finds out what is plugged in,
 * amplifies the headphones and supplies the headset microphone.
 *
 * Read from BB10 (libspark-qct.so.1, deva-ctrl-msm.so, pin table):
 *   interrupt TLMM 43 (low, pull-up), power TLMM 74 (left high by BB10),
 *   L9 (on: the sensors use it too), 13.5 MHz key scan clock GP2 = PXO / 2 on
 *   TLMM 52.  Q10 has no reset pin (TLMM 38 of the table is Bluetooth's here).
 *
 * Android hears of it through the switch "h2w" (1 headset, 2 headphones) and
 * an input device that sends KEY_MEDIA for the button on the cable.
 *
 * /proc/q10_spark: state and registers; root may write
 *   "vol <0..57>", "detect", "fake <0|1|2>" (tell Android only), "real".
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/delay.h>
#include <linux/err.h>
#include <linux/gpio.h>
#include <linux/i2c.h>
#include <linux/input.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/mutex.h>
#include <linux/proc_fs.h>
#include <linux/seq_file.h>
#include <linux/switch.h>
#include <linux/uaccess.h>
#include <linux/workqueue.h>
#include <mach/msm_iomap.h>

#define ADDR		0x40
#define PIN_INT		43
#define PIN_CLK		52
#define PIN_POWER	74
#define TLMM_CFG(n)	(MSM_TLMM_BASE + 0x1000 + 0x10 * (n))
#define TLMM_IO(n)	(MSM_TLMM_BASE + 0x1004 + 0x10 * (n))
#define CC(o)		(MSM_CLK_CTL_BASE + (o))
#define GP2_MD		CC(0x2D40)
#define GP2_NS		CC(0x2D64)
#define GP2_HALT	CC(0x2FD8)
#define GP2_HALT_BIT	BIT(5)
#define NS_13M5		0x8		/* PXO, divided by 2 */
#define NS_ROOT		BIT(11)
#define NS_BRANCH	BIT(9)
#define VOL_MAX		57		/* BB10's; 0 dB, 1 dB a step */

#define ST0_JKIN	0x80		/* detected as inserted (needs IRQ 4.7) */
#define ST0_DDONE	0x40
#define ST0_JACKSW	0x04
#define ST1_KEY		0x02

static struct i2c_adapter *adap;
static struct workqueue_struct *wq;
static struct input_dev *inp;
static struct proc_dir_entry *pde;
static DEFINE_MUTEX(lock);
static struct switch_dev h2w = { .name = "h2w" };
static void work_fn(struct work_struct *w);
static DECLARE_DELAYED_WORK(work, work_fn);
static atomic_t irqs = ATOMIC_INIT(0);
static int irqs_seen;
static int plugged;		/* 0, 1 headset, 2 headphones */
static int last_type = -1, waits, retries, lows, key, fake = -1;
static bool clk_on, asleep, going_down;
static unsigned long i2c_errors;
static u8 st[3];

static int vol = 45;		/* a careful start: -12 dB */
module_param(vol, int, 0444);

static char logbuf[4096];
static int loglen;

static __printf(1, 2) void note(const char *fmt, ...)
{
	char line[128];
	va_list ap;

	va_start(ap, fmt);
	vsnprintf(line, sizeof(line), fmt, ap);
	va_end(ap);
	pr_info("q10: spark: %s\n", line);
	if (loglen > (int)sizeof(logbuf) - 160) {
		memmove(logbuf, logbuf + loglen / 2, loglen - loglen / 2);
		loglen -= loglen / 2;
	}
	loglen += scnprintf(logbuf + loglen, sizeof(logbuf) - loglen, "%8u ms  %s\n",
			    jiffies_to_msecs(jiffies), line);
}

/* ---- registers ---- */

static int rd(u8 reg, u8 *v)
{
	struct i2c_msg m[2] = {
		{ .addr = ADDR, .len = 1, .buf = &reg },
		{ .addr = ADDR, .flags = I2C_M_RD, .len = 1, .buf = v },
	};
	int n;

	for (n = 0; n < 3; n++) {
		if (i2c_transfer(adap, m, 2) == 2)
			return 0;
		msleep(2);
	}
	i2c_errors++;
	return -EIO;
}

static int wr(u8 reg, u8 v)
{
	u8 b[2] = { reg, v };
	struct i2c_msg m = { .addr = ADDR, .len = 2, .buf = b };
	int n;

	for (n = 0; n < 3; n++) {
		if (i2c_transfer(adap, &m, 1) == 1)
			return 0;
		msleep(2);
	}
	i2c_errors++;
	return -EIO;
}

static int rmw(u8 reg, u8 mask, u8 val)
{
	u8 v;
	int rc = rd(reg, &v);

	if (rc || (v & mask) == val)
		return rc;
	return wr(reg, (v & ~mask) | val);
}

/* The key scan clock: only while a headset with a microphone is in. */
static void clock(bool on)
{
	int n;

	if (on == clk_on)
		return;
	if (on) {
		writel_relaxed(0, GP2_MD);
		writel_relaxed(NS_13M5, GP2_NS);
		mb();
		writel_relaxed(NS_13M5 | NS_ROOT, GP2_NS);
		mb();
		writel_relaxed(NS_13M5 | NS_ROOT | NS_BRANCH, GP2_NS);
		mb();
		for (n = 0; n < 200 && (readl_relaxed(GP2_HALT) & GP2_HALT_BIT); n++)
			udelay(1);
		if (n == 200)
			note("the 13.5 MHz clock does not start");
	} else {
		writel_relaxed(NS_13M5 | NS_ROOT, GP2_NS);
		mb();
		udelay(2);
		writel_relaxed(NS_13M5, GP2_NS);
		mb();
	}
	clk_on = on;
}

/* RimSparkForceReDetect, TI */
static void redetect(void)
{
	rmw(0x1d, 0x80, 0x00);
	rmw(0x1d, 0x80, 0x80);
}

/* RimSparkSleepMode, TI: only the jack switch wakes the chip */
static void sleep_mode(bool on)
{
	if (on == asleep)
		return;
	if (on) {
		rmw(0x1e, 0xc3, 0x00);
		msleep(200);
		rmw(0x1d, 0x40, 0x40);
		rmw(0x1e, 0x03, 0x01);
		rmw(0x04, 0x02, 0x02);
	} else {
		rmw(0x1d, 0x40, 0x00);
		rmw(0x04, 0x02, 0x00);
	}
	asleep = on;
}

/* ---- what is plugged in ---- */

static void tell(int state)
{
	switch_set_state(&h2w, state);
}

static void key_report(int on)
{
	if (on == key)
		return;
	key = on;
	input_report_key(inp, KEY_MEDIA, on);
	input_sync(inp);
}

/* the values of register 0x19 (rimSparkCheckStatusReg) */
static int type_state(int t)
{
	switch (t) {
	case 1: case 2:				/* stereo headset, the other pin order */
	case 10: case 11: case 12:		/* mono headset */
	case 13: case 14: case 15:
		return 1;
	case 16: case 17: case 18:		/* headphones, stereo and mono */
	case 25: case 26: case 27: case 28: case 29:	/* cables to an amplifier */
		return 2;
	}
	return 0;
}

static void plug(int type)
{
	int s = type_state(type);

	if (!s) {
		if (retries++ < 3) {
			note("type %d not known: detect again", type);
			redetect();
			queue_delayed_work(wq, &work, msecs_to_jiffies(200));
			return;
		}
		note("type %d not known: taken as headphones", type);
		s = 2;
	}
	last_type = type;
	plugged = s;
	if (s == 1) {			/* rimSparkEnableButtonDetection */
		clock(true);
		wr(0x16, 0x2d);
		rmw(0x1c, 0x80, 0x80);
		if (type < 10 || type > 15)
			rmw(0x05, 0x01, 0x01);
		rmw(0x04, 0x01, 0x01);
		rmw(0x05, 0x04, 0x04);
	} else {
		if (type == 17) {
			wr(0x19, 0x10);
			rmw(0x19, 0x80, 0x80);
		}
		rmw(0x04, 0x03, 0x00);
		rmw(0x05, 0x04, 0x00);
	}
	rmw(0x07, 0x3f, vol);
	rmw(0x08, 0x3f, vol);
	rmw(0x08, 0x40, 0x00);
	rmw(0x07, 0x40, 0x00);
	note("%s in (type %d)", s == 1 ? "headset" : "headphones", type);
	if (fake < 0)
		tell(s);
}

/* rimSparkHdRemovedHandler, then back to sleep */
static void unplug(void)
{
	note("out");
	key_report(0);
	if (fake < 0)
		tell(0);
	plugged = 0;
	rmw(0x07, 0x40, 0x40);
	rmw(0x08, 0x40, 0x40);
	rmw(0x04, 0x83, 0x00);
	rmw(0x05, 0x05, 0x00);
	rmw(0x1c, 0x80, 0x00);
	rmw(0x1e, 0x03, 0x01);
	wr(0x16, 0x5a);
	clock(false);
}

static void work_fn(struct work_struct *w)
{
	int n = atomic_read(&irqs), again = 0;
	bool fresh = n != irqs_seen;

	mutex_lock(&lock);
	if (going_down)
		goto out;
	irqs_seen = n;
	if (rd(0, &st[0]) || rd(1, &st[1]) || rd(2, &st[2])) {
		again = 1000;
		goto out;
	}
	if (fresh) {
		waits = 0;
		retries = 0;
		sleep_mode(false);
	}
	if (st[0] & ST0_JACKSW)
		rmw(0x04, 0x80, 0x80);
	if (!plugged) {
		if ((st[0] & (ST0_JKIN | ST0_DDONE)) == (ST0_JKIN | ST0_DDONE)) {
			u8 t = 0;

			if (!rd(0x19, &t))
				plug(t & 0x7f);
			if (plugged)
				again = 1000;
			else
				again = 200;
		} else if (st[0] & (ST0_JKIN | ST0_JACKSW)) {
			rmw(0x04, 0x40, 0x40);
			if (waits++ < 40) {
				again = 50;
			} else if (waits < 43) {
				note("no result (0x%02x 0x%02x 0x%02x): detect again", st[0], st[1], st[2]);
				redetect();
				again = 500;
			}
		} else if (!asleep) {
			if (waits++ < 6)
				again = 100;
			else
				sleep_mode(true);
		}
	} else if (!(st[0] & ST0_JKIN)) {
		unplug();
		waits = 0;
		again = 100;
	} else {
		if (plugged == 1)
			key_report(!!(st[1] & ST1_KEY));
		again = key ? 50 : 1000;	/* a missed edge does not last */
	}
	/* the line still low: a cause not read yet */
	if (!(__raw_readl(TLMM_IO(PIN_INT)) & 1)) {
		if (lows++ < 50)
			again = 20;
		else if (!again)
			again = 1000;
	} else {
		lows = 0;
	}
out:
	if (again && !going_down)
		queue_delayed_work(wq, &work, msecs_to_jiffies(again));
	mutex_unlock(&lock);
}

static irqreturn_t irq_fn(int irq, void *d)
{
	atomic_inc(&irqs);
	cancel_delayed_work(&work);
	queue_delayed_work(wq, &work, 0);
	return IRQ_HANDLED;
}

/* ---- /proc/q10_spark ---- */

static int show(struct seq_file *m, void *v)
{
	u8 b[0x26];
	int i;

	mutex_lock(&lock);
	seq_printf(m, "jack: %s (type %d)%s  key %d  asleep %d  clock %d  volume %d of %d\n",
		   plugged == 1 ? "headset" : plugged ? "headphones" : "empty", last_type,
		   fake >= 0 ? "  FAKE for Android" : "", key, asleep, clk_on, vol, VOL_MAX);
	seq_printf(m, "status 0x%02x 0x%02x 0x%02x  interrupts %d  line %u  i2c errors %lu\nregisters:",
		   st[0], st[1], st[2], atomic_read(&irqs), __raw_readl(TLMM_IO(PIN_INT)) & 1, i2c_errors);
	for (i = 0; i < sizeof(b); i++) {
		b[i] = 0xee;
		if (i > 2)		/* 0..2 are for the work only */
			rd(i, &b[i]);
		else
			b[i] = st[i];
		seq_printf(m, "%s%02x", i % 16 ? " " : "\n  ", b[i]);
	}
	seq_printf(m, "\n%.*s", loglen, logbuf);
	mutex_unlock(&lock);
	return 0;
}

static int p_open(struct inode *i, struct file *f)
{
	return single_open(f, show, NULL);
}

static ssize_t p_write(struct file *f, const char __user *u, size_t n, loff_t *o)
{
	char b[32] = "";
	int v;

	if (n >= sizeof(b) || copy_from_user(b, u, n))
		return -EINVAL;
	mutex_lock(&lock);
	if (sscanf(b, "vol %d", &v) == 1 && v >= 0 && v <= VOL_MAX) {
		vol = v;
		rmw(0x07, 0x3f, vol);
		rmw(0x08, 0x3f, vol);
	} else if (sscanf(b, "fake %d", &v) == 1 && v >= 0 && v <= 2) {
		fake = v;
		tell(v);
	} else if (!strncmp(b, "real", 4)) {
		fake = -1;
		tell(plugged);
	} else if (!strncmp(b, "detect", 6)) {
		sleep_mode(false);
		redetect();
		waits = retries = 0;
		queue_delayed_work(wq, &work, msecs_to_jiffies(50));
	} else {
		n = -EINVAL;
	}
	mutex_unlock(&lock);
	return n;
}

static const struct file_operations p_fops = {
	.owner = THIS_MODULE, .open = p_open, .read = seq_read,
	.write = p_write, .llseek = seq_lseek, .release = single_release,
};

/* RimSparkInit and rimQctSparkWorkingThread for this chip; BB10 left most of it so. */
static const u8 start[][3] = {
	{ 0x15, 0xff, 0x23 }, { 0x1e, 0x03, 0x01 }, { 0x09, 0x07, 0x05 }, { 0x07, 0x80, 0x80 },
	{ 0x16, 0xff, 0x5a }, { 0x1e, 0x18, 0x18 }, { 0x1a, 0xbf, 0x95 }, { 0x08, 0x80, 0x80 },
	{ 0x18, 0x7f, 0x6a }, { 0x09, 0x40, 0x40 }, { 0x1c, 0x80, 0x00 },
	{ 0x12, 0xff, 0x1a }, { 0x13, 0xff, 0x5e },
	{ 0x07, 0x40, 0x40 }, { 0x08, 0x40, 0x40 },	/* mute until something is in */
	{ 0x04, 0x04, 0x04 },
};

static int __init spark_init(void)
{
	u8 id = 0;
	u32 c;
	int rc, i;

	vol = clamp(vol, 0, VOL_MAX);
	c = __raw_readl(TLMM_CFG(PIN_POWER));
	if ((c & 0x23c) != 0x200 || !(__raw_readl(TLMM_IO(PIN_POWER)) & BIT(1))) {
		pr_err("q10: spark: TLMM %d cfg 0x%x: the chip's power is not on as BB10 leaves it\n", PIN_POWER, c);
		return -ENODEV;
	}
	if ((__raw_readl(TLMM_CFG(PIN_INT)) & 0x23f) != 3 || (__raw_readl(TLMM_CFG(PIN_CLK)) & 0x3c) != 8) {
		pr_err("q10: spark: TLMM %d or %d is not as BB10 leaves it\n", PIN_INT, PIN_CLK);
		return -ENODEV;
	}
	adap = i2c_get_adapter(9);
	if (!adap)
		return -EPROBE_DEFER;
	rc = rd(0x0b, &id);
	if (rc || (id & 0x80) || (id & 0xf0) == 0x70 || (id & 0xf0) == 0x50) {
		pr_err("q10: spark: ID 0x%02x (%d): not the chip this driver knows, nothing written\n", id, rc);
		rc = -ENODEV;
		goto e_adap;
	}
	rc = -ENOMEM;
	wq = create_singlethread_workqueue("q10_spark");
	if (!wq)
		goto e_adap;
	inp = input_allocate_device();
	if (!inp)
		goto e_wq;
	inp->name = "q10-headset";
	inp->phys = "q10_spark/input0";
	input_set_capability(inp, EV_KEY, KEY_MEDIA);
	rc = input_register_device(inp);
	if (rc) {
		input_free_device(inp);
		goto e_wq;
	}
	rc = switch_dev_register(&h2w);
	if (rc)
		goto e_inp;
	rc = gpio_request(PIN_INT, "SPARK_INT_N");
	if (rc)
		goto e_sw;
	for (i = 0; i < ARRAY_SIZE(start); i++)
		rmw(start[i][0], start[i][1], start[i][2]);
	asleep = true;			/* unknown: do both steps */
	sleep_mode(false);
	rc = request_irq(gpio_to_irq(PIN_INT), irq_fn, IRQF_TRIGGER_FALLING, "q10-spark", &h2w);
	if (rc)
		goto e_gpio;
	pde = proc_create("q10_spark", 0600, NULL, &p_fops);
	note("ID 0x%02x, volume %d of %d, looking for a plug", id, vol, VOL_MAX);
	redetect();
	queue_delayed_work(wq, &work, msecs_to_jiffies(300));
	return 0;
e_gpio:
	gpio_free(PIN_INT);
e_sw:
	switch_dev_unregister(&h2w);
e_inp:
	input_unregister_device(inp);
e_wq:
	destroy_workqueue(wq);
e_adap:
	i2c_put_adapter(adap);
	return rc;
}

static void __exit spark_exit(void)
{
	if (pde)
		remove_proc_entry("q10_spark", NULL);
	free_irq(gpio_to_irq(PIN_INT), &h2w);
	mutex_lock(&lock);
	going_down = true;
	mutex_unlock(&lock);
	cancel_delayed_work_sync(&work);
	if (plugged)
		unplug();
	sleep_mode(true);
	destroy_workqueue(wq);
	gpio_free(PIN_INT);
	switch_dev_unregister(&h2w);
	input_unregister_device(inp);
	i2c_put_adapter(adap);
}
module_init(spark_init);
module_exit(spark_exit);
MODULE_DESCRIPTION("BlackBerry Q10 headset jack");
MODULE_LICENSE("GPL v2");
