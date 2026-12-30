// SPDX-License-Identifier: GPL-2.0-only
/* Copyright The bb2droid Authors */
/* Copyright 2026 boartat (Q10 port) */
/*
 * BlackBerry Q10: the camera's I2C bus (GSBI4, TLMM 20/21) as adapter 4.
 * The code of board-q20-camera.c with BB10's 400 kHz.  Stays loaded (no exit).
 */
#include <linux/module.h>
#include <linux/kernel.h>
#include <linux/platform_device.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/err.h>
#include <linux/i2c.h>
#include <linux/clkdev.h>
#include <linux/ratelimit.h>
#include <mach/board.h>
#include <mach/irqs.h>
#include <mach/msm_iomap.h>
#include <mach/clk-provider.h>
#include "clock-local.h"

/* GSBI4, the sensors' I2C bus (clock-8960.c, devices-8960.c). */
#define Q20_CAM_GSBI		4
#define Q20_CAM_GSBI4_PHYS	0x16300000
#define Q20_CAM_QUP_PHYS	0x16380000
#define Q20_CAM_SDA		20
#define Q20_CAM_SCL		21
#define Q20_CAM_I2C_HZ		400000		/* BB10: the front's first accesses; 400 kHz later */
#define Q20_CAM_CC(off)		(MSM_CLK_CTL_BASE + (off))
#define Q20_CAM_HCLK_CTL	Q20_CAM_CC(0x29C0 + 0x20 * (Q20_CAM_GSBI - 1))	/* 0x2A20 */
#define Q20_CAM_QUP_MD		Q20_CAM_CC(0x29C8 + 0x20 * (Q20_CAM_GSBI - 1))	/* 0x2A28 */
#define Q20_CAM_QUP_NS		Q20_CAM_CC(0x29CC + 0x20 * (Q20_CAM_GSBI - 1))	/* 0x2A2C */
#define Q20_CAM_GSBI_RESET	Q20_CAM_CC(0x29DC + 0x20 * (Q20_CAM_GSBI - 1))	/* 0x2A3C */
#define Q20_CAM_HALT		Q20_CAM_CC(0x2FD0)	/* CLK_HALT_CFPB_STATEB */
#define Q20_CAM_QUP_HALT_BIT	24	/* clock-8960.c gsbi4_qup_clk */
#define Q20_CAM_P_HALT_BIT	27	/* clock-8960.c gsbi4_p_clk */
#define Q20_CAM_PLL8_STATUS	Q20_CAM_CC(0x3158)
#define Q20_CAM_PLL_ENA_SC0	Q20_CAM_CC(0x34C0)
#define Q20_CAM_PLL8_VOTE	BIT(8)
#define Q20_CAM_PLL8_ACTIVE	BIT(16)
#define Q20_CAM_HCLK_EN		BIT(4)
#define Q20_CAM_QUP_RATE	24000000
#define Q20_CAM_QUP_MD_BB10	0x000100fb	/* F_GSBI_QUP(24000000, pll8, 4, 1, 4) */
#define Q20_CAM_QUP_NS_BB10	0x00fc005b
#define Q20_CAM_QUP_NS_MASK	0x00ff007f

/* TLMM (gpio-msm-v2.c layout) */
#define Q20_CAM_TLMM_CFG(n)	(MSM_TLMM_BASE + 0x1000 + 0x10 * (n))
#define Q20_CAM_TLMM_IO(n)	(MSM_TLMM_BASE + 0x1004 + 0x10 * (n))
#define Q20_CAM_CFG_FUNC(c)	(((c) >> 2) & 0xf)
#define Q20_CAM_CFG_OE		BIT(9)
#define Q20_CAM_CFG_JUDGED	0x23C		/* function and output enable */
#define Q20_CAM_IO_IN		BIT(0)
#define Q20_CAM_IO_OUT		BIT(1)
/* GPIO_CFG: pull b1:0 (1 down), function b5:2, drive b8:6 (mA / 2 - 1), OE b9 */
#define Q20_CAM_CFG(func, ma, oe, pull)	\
	(((oe) ? Q20_CAM_CFG_OE : 0) | ((((ma) / 2) - 1) << 6) | ((func) << 2) | (pull))
#define Q20_CAM_CFG_KEEP	0xFFFF		/* GPIO_CFG of this pin is never written */

static char q20_cam_bus_state[112] = "not set up";
static char q20_cam_bus_found[224];

/* ======================================================================== */
/* GSBI4                                                                    */
/* ======================================================================== */

/* Reads only: PLL8 must already run.  No vote is written. */
static int q20_cam_pll8_enable(struct clk *c)
{
	int n;

	for (n = 0; n < 100; n++) {
		if (readl_relaxed(Q20_CAM_PLL8_STATUS) & Q20_CAM_PLL8_ACTIVE)
			return 0;
		udelay(1);
	}
	pr_err_ratelimited("q10: cambus: PLL8 is not active (status 0x%x, apps vote %d): the bus clock is not started\n",
			   readl_relaxed(Q20_CAM_PLL8_STATUS),
			   !!(readl_relaxed(Q20_CAM_PLL_ENA_SC0) & Q20_CAM_PLL8_VOTE));
	return -ETIMEDOUT;
}

static struct clk_ops q20_cam_pll8_ops = {
	.enable = q20_cam_pll8_enable,
};

static struct clk q20_cam_pll8_clk = {
	.dbg_name = "q20_cam_pll8_clk",
	.ops = &q20_cam_pll8_ops,
	.rate = 384000000,
	CLK_INIT(q20_cam_pll8_clk),
};

/* F_GSBI_QUP(24000000, pll8, 4, 1, 4): MD 0x000100fb, NS rate fields 0x00fc005b. */
static struct clk_freq_tbl q20_cam_clk_tbl_qup[] = {
	{
		.freq_hz = Q20_CAM_QUP_RATE,
		.src_clk = &q20_cam_pll8_clk,
		.md_val = MD8(16, 1, 0, 4),
		.ns_val = NS(23, 16, 4, 1, 5, 4, 3, 4, 2, 0, 3),
	},
	F_END
};

static struct rcg_clk q20_cam_gsbi4_qup_clk = {
	.b = {
		.ctl_reg = Q20_CAM_QUP_NS,
		.en_mask = BIT(9),
		.reset_reg = Q20_CAM_GSBI_RESET,
		.reset_mask = BIT(0),
		.halt_reg = Q20_CAM_HALT,
		.halt_bit = Q20_CAM_QUP_HALT_BIT,
	},
	.ns_reg = Q20_CAM_QUP_NS,
	.md_reg = Q20_CAM_QUP_MD,
	.root_en_mask = BIT(11),
	.ns_mask = (BM(23, 16) | BM(6, 0)),
	.mnd_en_mask = BIT(8),
	.set_rate = set_rate_mnd,
	.freq_tbl = q20_cam_clk_tbl_qup,
	.current_freq = &rcg_dummy_freq,
	.c = {
		.dbg_name = "q20_cam_gsbi4_qup_clk",
		.ops = &clk_ops_rcg,
		CLK_INIT(q20_cam_gsbi4_qup_clk.c),
	},
};

static struct branch_clk q20_cam_gsbi4_p_clk = {
	.b = {
		.ctl_reg = Q20_CAM_HCLK_CTL,
		.en_mask = Q20_CAM_HCLK_EN,
		.halt_reg = Q20_CAM_HALT,
		.halt_bit = Q20_CAM_P_HALT_BIT,
	},
	.c = {
		.dbg_name = "q20_cam_gsbi4_p_clk",
		.ops = &clk_ops_branch,
		CLK_INIT(q20_cam_gsbi4_p_clk.c),
	},
};

static struct clk_lookup q20_cam_lookups[] = {
	CLK_LOOKUP("core_clk", q20_cam_gsbi4_qup_clk.c, "qup_i2c.4"),
	CLK_LOOKUP("iface_clk", q20_cam_gsbi4_p_clk.c, "qup_i2c.4"),
};

/* The pins stay as BB10 set them up; this hook also turns off bus recovery. */
static void q20_cam_config_gpio(int iface, int config_type)
{
}

/* Shared mode: i2c-qup does not take or write GSBI4_CTRL. */
static struct msm_i2c_platform_data q20_cam_i2c_pdata = {
	.clk_freq = Q20_CAM_I2C_HZ,
	.src_clk_rate = Q20_CAM_QUP_RATE,
	.use_gsbi_shared_mode = 1,
	.msm_i2c_config_gpio = q20_cam_config_gpio,
};

static struct resource q20_cam_i2c_resources[] = {
	{
		.name	= "qup_phys_addr",
		.start	= Q20_CAM_QUP_PHYS,
		.end	= Q20_CAM_QUP_PHYS + 0x1000 - 1,
		.flags	= IORESOURCE_MEM,
	},
	{
		.name	= "qup_err_intr",
		.start	= GSBI4_QUP_IRQ,
		.end	= GSBI4_QUP_IRQ,
		.flags	= IORESOURCE_IRQ,
	},
};

static struct platform_device q20_cam_qup_device = {
	.name = "qup_i2c",
	.id = Q20_CAM_GSBI,
	.num_resources = ARRAY_SIZE(q20_cam_i2c_resources),
	.resource = q20_cam_i2c_resources,
	.dev = { .platform_data = &q20_cam_i2c_pdata },
};

/* Check GSBI4 as BB10 left it and register its QUP as adapter 4. */
static noinline struct i2c_adapter * __init q20_cam_bus_up(void)
{
	u32 hclk = readl_relaxed(Q20_CAM_HCLK_CTL);
	u32 md = readl_relaxed(Q20_CAM_QUP_MD);
	u32 ns = readl_relaxed(Q20_CAM_QUP_NS);
	u32 c_sda = __raw_readl(Q20_CAM_TLMM_CFG(Q20_CAM_SDA));
	u32 c_scl = __raw_readl(Q20_CAM_TLMM_CFG(Q20_CAM_SCL));
	int l_sda = __raw_readl(Q20_CAM_TLMM_IO(Q20_CAM_SDA)) & 1;
	int l_scl = __raw_readl(Q20_CAM_TLMM_IO(Q20_CAM_SCL)) & 1;
	int pll8 = !!(readl_relaxed(Q20_CAM_PLL8_STATUS) & Q20_CAM_PLL8_ACTIVE);
	void __iomem *gsbi;
	struct i2c_adapter *adap;
	u32 ctrl, prot;
	int n, rc;

	snprintf(q20_cam_bus_found, sizeof(q20_cam_bus_found),
		 "HCLK_CTL 0x%x QUP MD 0x%08x NS 0x%08x RESET 0x%x halt 0x%08x PLL8 vote %d active %d SDA TLMM 20 cfg 0x%x level %d SCL TLMM 21 cfg 0x%x level %d",
		 hclk, md, ns, readl_relaxed(Q20_CAM_GSBI_RESET), readl_relaxed(Q20_CAM_HALT),
		 !!(readl_relaxed(Q20_CAM_PLL_ENA_SC0) & Q20_CAM_PLL8_VOTE), pll8,
		 c_sda, l_sda, c_scl, l_scl);
	pr_info("q10: cambus: gsbi4 as found: %s\n", q20_cam_bus_found);
	if (Q20_CAM_CFG_FUNC(c_sda) != 1 || Q20_CAM_CFG_FUNC(c_scl) != 1) {
		strlcpy(q20_cam_bus_state, "refused: TLMM 20/21 not on function 1",
			sizeof(q20_cam_bus_state));
		return NULL;
	}
	if (md != Q20_CAM_QUP_MD_BB10 || (ns & Q20_CAM_QUP_NS_MASK) != Q20_CAM_QUP_NS_BB10) {
		strlcpy(q20_cam_bus_state, "refused: QUP MD/NS not BB10's 24 MHz",
			sizeof(q20_cam_bus_state));
		return NULL;
	}
	if (!pll8) {
		strlcpy(q20_cam_bus_state, "refused: PLL8 not active (no vote is written here)",
			sizeof(q20_cam_bus_state));
		return NULL;
	}
	if (!l_sda || !l_scl)
		pr_warn("q10: cambus: an idle I2C bus reads 1 on both lines (SDA %d SCL %d)\n", l_sda, l_scl);

	writel_relaxed(hclk | Q20_CAM_HCLK_EN, Q20_CAM_HCLK_CTL);
	mb();
	for (n = 0; n < 500; n++) {
		if (!(readl_relaxed(Q20_CAM_HALT) & BIT(Q20_CAM_P_HALT_BIT)))
			break;
		udelay(1);
	}
	if (n == 500) {
		writel_relaxed(hclk, Q20_CAM_HCLK_CTL);
		mb();
		strlcpy(q20_cam_bus_state, "refused: AHB branch does not start",
			sizeof(q20_cam_bus_state));
		return NULL;
	}
	ctrl = 0xffffffff;
	gsbi = ioremap(Q20_CAM_GSBI4_PHYS, 4);
	if (gsbi) {
		ctrl = readl_relaxed(gsbi);
		iounmap(gsbi);
	}
	writel_relaxed(hclk, Q20_CAM_HCLK_CTL);
	mb();
	prot = (ctrl >> 4) & 7;
	pr_info("q10: cambus: GSBI4_CTRL as found 0x%x (protocol %u; 2 is I2C, 6 I2C and UART)\n",
		ctrl, prot);
	if (ctrl == 0xffffffff || (prot != 2 && prot != 6)) {
		snprintf(q20_cam_bus_state, sizeof(q20_cam_bus_state),
			 "refused: GSBI4_CTRL 0x%x does not carry I2C", ctrl);
		return NULL;
	}
	for (n = 0; n < ARRAY_SIZE(q20_cam_lookups); n++)
		clkdev_add(&q20_cam_lookups[n]);
	rc = platform_device_register(&q20_cam_qup_device);
	if (rc) {
		snprintf(q20_cam_bus_state, sizeof(q20_cam_bus_state), "refused: qup_i2c.4 = %d", rc);
		return NULL;
	}
	adap = i2c_get_adapter(Q20_CAM_GSBI);
	if (!adap) {
		strlcpy(q20_cam_bus_state, "refused: i2c-qup added no adapter 4",
			sizeof(q20_cam_bus_state));
		return NULL;
	}
	snprintf(q20_cam_bus_state, sizeof(q20_cam_bus_state),
		 "i2c-4 on GSBI4, %d Hz, GSBI4_CTRL 0x%x (protocol %u, not written)",
		 Q20_CAM_I2C_HZ, ctrl, prot);
	return adap;
}

static int __init q10_cambus_init(void)
{
	struct i2c_adapter *a = q20_cam_bus_up();

	pr_info("q10: cambus: %s\n", q20_cam_bus_state);
	return a ? 0 : -ENODEV;
}
module_init(q10_cambus_init);
MODULE_LICENSE("GPL v2");
