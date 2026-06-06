// SPDX-License-Identifier: GPL-2.0
/*
 * JZ4775 SoC CGU driver
 * Copyright (c) 2020 周琰杰 (Zhou Yanjie) <zhouyanjie@wanyeetech.com>
 */

#include <linux/clk-provider.h>
#include <linux/delay.h>
#include <linux/io.h>
#include <linux/of.h>

#include <dt-bindings/clock/ingenic,jz4775-cgu.h>

#include "cgu.h"
#include "pm.h"

/* CGU register offsets */
#define CGU_REG_CPCCR			0x00
#define CGU_REG_APLL			0x10
#define CGU_REG_MPLL			0x14
#define CGU_REG_CLKGR			0x20
#define CGU_REG_OPCR			0x24
#define CGU_REG_DDRCDR			0x2c
#define CGU_REG_VPUCDR			0x30
#define CGU_REG_USBPCR			0x3c
#define CGU_REG_USBPCR1			0x48
#define CGU_REG_USBCDR			0x50
#define CGU_REG_I2SCDR			0x60
#define CGU_REG_LPCDR			0x64
#define CGU_REG_MSC0CDR			0x68
#define CGU_REG_UHCCDR			0x6c
#define CGU_REG_SSICDR			0x74
#define CGU_REG_CIM0CDR			0x7c
#define CGU_REG_CIM1CDR			0x80
#define CGU_REG_ISPCDR			0x80	/* T20: 0x80 is the ISP clock divider */
#define CGU_REG_PCMCDR			0x84
#define CGU_REG_MSC1CDR			0xa4
#define CGU_REG_MSC2CDR			0xa8
#define CGU_REG_BCHCDR			0xac
#define CGU_REG_CMP_INTR		0xb0
#define CGU_REG_CMP_INTRE		0xb4
#define CGU_REG_SRBC			0xc4
#define CGU_REG_DRCG			0xd0
#define CGU_REG_CPCSR			0xd4
#define CGU_REG_MACPHYC			0xe0

/* bits within the OPCR register */
#define OPCR_SPENDN0			BIT(7)

/* bits within the USBPCR register */
#define USBPCR_SIDDQ			BIT(21)
#define USBPCR_OTG_DISABLE		BIT(20)

/* bits within the USBPCR1 register */
#define USBPCR1_REFCLKDIV_SHIFT	24
#define USBPCR1_REFCLKDIV_MASK	(0x3 << USBPCR1_REFCLKDIV_SHIFT)
#define USBPCR1_REFCLKDIV_19_2	(0x3 << USBPCR1_REFCLKDIV_SHIFT)
#define USBPCR1_REFCLKDIV_48	(0x2 << USBPCR1_REFCLKDIV_SHIFT)
#define USBPCR1_REFCLKDIV_24	(0x1 << USBPCR1_REFCLKDIV_SHIFT)
#define USBPCR1_REFCLKDIV_12	(0x0 << USBPCR1_REFCLKDIV_SHIFT)

static struct ingenic_cgu *cgu;

static unsigned long jz4775_otg_phy_recalc_rate(struct clk_hw *hw,
						unsigned long parent_rate)
{
	u32 usbpcr1;
	unsigned refclk_div;

	usbpcr1 = readl(cgu->base + CGU_REG_USBPCR1);
	refclk_div = usbpcr1 & USBPCR1_REFCLKDIV_MASK;

	switch (refclk_div) {
	case USBPCR1_REFCLKDIV_12:
		return 12000000;

	case USBPCR1_REFCLKDIV_24:
		return 24000000;

	case USBPCR1_REFCLKDIV_48:
		return 48000000;

	case USBPCR1_REFCLKDIV_19_2:
		return 19200000;
	}

	return parent_rate;
}

static int jz4775_otg_phy_determine_rate(struct clk_hw *hw,
					 struct clk_rate_request *req)
{
	if (req->rate < 15600000)
		req->rate = 12000000;
	else if (req->rate < 21600000)
		req->rate = 19200000;
	else if (req->rate < 36000000)
		req->rate = 24000000;
	else
		req->rate = 48000000;

	return 0;
}

static int jz4775_otg_phy_set_rate(struct clk_hw *hw, unsigned long req_rate,
				   unsigned long parent_rate)
{
	unsigned long flags;
	u32 usbpcr1, div_bits;

	switch (req_rate) {
	case 12000000:
		div_bits = USBPCR1_REFCLKDIV_12;
		break;

	case 19200000:
		div_bits = USBPCR1_REFCLKDIV_19_2;
		break;

	case 24000000:
		div_bits = USBPCR1_REFCLKDIV_24;
		break;

	case 48000000:
		div_bits = USBPCR1_REFCLKDIV_48;
		break;

	default:
		return -EINVAL;
	}

	spin_lock_irqsave(&cgu->lock, flags);

	usbpcr1 = readl(cgu->base + CGU_REG_USBPCR1);
	usbpcr1 &= ~USBPCR1_REFCLKDIV_MASK;
	usbpcr1 |= div_bits;
	writel(usbpcr1, cgu->base + CGU_REG_USBPCR1);

	spin_unlock_irqrestore(&cgu->lock, flags);

	return 0;
}

static int jz4775_otg_phy_enable(struct clk_hw *hw)
{
	void __iomem *reg_opcr		= cgu->base + CGU_REG_OPCR;
	void __iomem *reg_usbpcr	= cgu->base + CGU_REG_USBPCR;

	writel(readl(reg_opcr) | OPCR_SPENDN0, reg_opcr);
	writel(readl(reg_usbpcr) & ~USBPCR_OTG_DISABLE & ~USBPCR_SIDDQ, reg_usbpcr);

	return 0;
}

static void jz4775_otg_phy_disable(struct clk_hw *hw)
{
	void __iomem *reg_opcr		= cgu->base + CGU_REG_OPCR;
	void __iomem *reg_usbpcr	= cgu->base + CGU_REG_USBPCR;

	writel(readl(reg_opcr) & ~OPCR_SPENDN0, reg_opcr);
	writel(readl(reg_usbpcr) | USBPCR_OTG_DISABLE | USBPCR_SIDDQ, reg_usbpcr);
}

static int jz4775_otg_phy_is_enabled(struct clk_hw *hw)
{
	void __iomem *reg_opcr		= cgu->base + CGU_REG_OPCR;
	void __iomem *reg_usbpcr	= cgu->base + CGU_REG_USBPCR;

	return (readl(reg_opcr) & OPCR_SPENDN0) &&
		!(readl(reg_usbpcr) & USBPCR_SIDDQ) &&
		!(readl(reg_usbpcr) & USBPCR_OTG_DISABLE);
}

static const struct clk_ops jz4775_otg_phy_ops = {
	.recalc_rate = jz4775_otg_phy_recalc_rate,
	.determine_rate = jz4775_otg_phy_determine_rate,
	.set_rate = jz4775_otg_phy_set_rate,

	.enable = jz4775_otg_phy_enable,
	.disable = jz4775_otg_phy_disable,
	.is_enabled = jz4775_otg_phy_is_enabled,
};

static const s8 pll_od_encoding[8] = {
	0x0, 0x1, -1, 0x2, -1, -1, -1, 0x3,
};

static const struct ingenic_cgu_clk_info jz4775_cgu_clocks[] = {

	/* External clocks */

	[JZ4775_CLK_EXCLK] = { "ext", CGU_CLK_EXT },
	[JZ4775_CLK_RTCLK] = { "rtc", CGU_CLK_EXT },

	/* PLLs */

	/*
	 * T20 PLL layout (T31/T23-style M/N/OD1/OD0), NOT the real jz4775 form.
	 * Verified against vendor soc-t20 clk_pll.c: CPxPCR M[31:20] N[19:14]
	 * OD1[13:11] OD0[10:8], raw values (no -1 offset), enable=bit0,
	 * stable(PLL_ON)=bit3, no bypass bit. SPL already brings the PLLs up;
	 * Linux only re-reads + (no-op) re-enables. od0=od1=1 here, so od=1
	 * (od_encoding=NULL). APLL CPAPCR=0x03B0890D -> 24*59/2 = 708 MHz,
	 * MPLL CPMPCR=0x07D0C98D -> 24*125/3 = 1000 MHz.
	 */
	[JZ4775_CLK_APLL] = {
		"apll", CGU_CLK_PLL,
		.flags = CLK_IS_CRITICAL,
		.parents = { JZ4775_CLK_EXCLK, -1, -1, -1 },
		.pll = {
			.reg = CGU_REG_APLL,
			.rate_multiplier = 1,
			.m_shift = 20,
			.m_bits = 12,
			.m_offset = 0,
			.n_shift = 14,
			.n_bits = 6,
			.n_offset = 0,
			.od_shift = 0,
			.od_bits = 0,
			.od_max = 0,
			.od_encoding = NULL,
			.bypass_reg = CGU_REG_APLL,
			.bypass_bit = -1,
			.enable_bit = 0,
			.stable_bit = 3,
		},
	},

	[JZ4775_CLK_MPLL] = {
		"mpll", CGU_CLK_PLL,
		.flags = CLK_IS_CRITICAL,
		.parents = { JZ4775_CLK_EXCLK, -1, -1, -1 },
		.pll = {
			.reg = CGU_REG_MPLL,
			.rate_multiplier = 1,
			.m_shift = 20,
			.m_bits = 12,
			.m_offset = 0,
			.n_shift = 14,
			.n_bits = 6,
			.n_offset = 0,
			.od_shift = 0,
			.od_bits = 0,
			.od_max = 0,
			.od_encoding = NULL,
			.bypass_reg = CGU_REG_MPLL,
			.bypass_bit = -1,
			.enable_bit = 0,
			.stable_bit = 3,
		},
	},

	/* Custom (SoC-specific) */

	[JZ4775_CLK_OTGPHY] = {
		"otg_phy", CGU_CLK_CUSTOM,
		.parents = { JZ4775_CLK_EXCLK, -1, -1, -1 },
		.custom = { &jz4775_otg_phy_ops },
	},

	/* Muxes & dividers */

	[JZ4775_CLK_SCLKA] = {
		/* T20 CPCCR[31:30]: 1=EXCLK, 2=APLL (swapped vs jz4775 EOMA68) */
		"sclk_a", CGU_CLK_MUX,
		.parents = { -1, JZ4775_CLK_EXCLK, JZ4775_CLK_APLL, JZ4775_CLK_RTCLK },
		.mux = { CGU_REG_CPCCR, 30, 2 },
	},

	[JZ4775_CLK_CPUMUX] = {
		"cpu_mux", CGU_CLK_MUX,
		.parents = { -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 28, 2 },
	},

	[JZ4775_CLK_CPU] = {
		"cpu", CGU_CLK_DIV,
		.parents = { JZ4775_CLK_CPUMUX },
		.div = { CGU_REG_CPCCR, 0, 1, 4, 22, -1, -1 },
	},

	[JZ4775_CLK_L2CACHE] = {
		"l2cache", CGU_CLK_DIV,
		.parents = { JZ4775_CLK_CPUMUX },
		.div = { CGU_REG_CPCCR, 4, 1, 4, 22, -1, -1 },
	},

	[JZ4775_CLK_AHB0] = {
		"ahb0", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL, -1 },
		.mux = { CGU_REG_CPCCR, 26, 2 },
		.div = { CGU_REG_CPCCR, 8, 1, 4, 21, -1, -1 },
	},

	[JZ4775_CLK_AHB2PMUX] = {
		"ahb2_apb_mux", CGU_CLK_MUX,
		.parents = { -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL, JZ4775_CLK_RTCLK },
		.mux = { CGU_REG_CPCCR, 24, 2 },
	},

	[JZ4775_CLK_AHB2] = {
		"ahb2", CGU_CLK_DIV,
		.parents = { JZ4775_CLK_AHB2PMUX },
		.div = { CGU_REG_CPCCR, 12, 1, 4, 20, -1, -1 },
	},

	[JZ4775_CLK_PCLK] = {
		"pclk", CGU_CLK_DIV,
		.parents = { JZ4775_CLK_AHB2PMUX },
		.div = { CGU_REG_CPCCR, 16, 1, 4, 20, -1, -1 },
	},

	[JZ4775_CLK_DDR] = {
		"ddr", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL, -1 },
		.mux = { CGU_REG_DDRCDR, 30, 2 },
		.div = { CGU_REG_DDRCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR, 31 },
	},

	[JZ4775_CLK_OTG] = {
		"otg", CGU_CLK_DIV | CGU_CLK_GATE | CGU_CLK_MUX,
		.parents = { JZ4775_CLK_EXCLK, -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL },
		.mux = { CGU_REG_USBCDR, 30, 2 },
		.div = { CGU_REG_USBCDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR, 3 },
	},

	[JZ4775_CLK_EXCLK_DIV2] = {
		"exclk_div2", CGU_CLK_FIXDIV,
		.parents = { JZ4775_CLK_EXCLK },
		.fixdiv = { 2 },
	},

	[JZ4775_CLK_I2S] = {
		"i2s", CGU_CLK_MUX | CGU_CLK_DIV,
		.parents = { JZ4775_CLK_EXCLK_DIV2, -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL },
		.mux = { CGU_REG_I2SCDR, 30, 2 },
		.div = { CGU_REG_I2SCDR, 0, 1, 8, 29, 28, 27 },
	},

	[JZ4775_CLK_LCD] = {
		"lcd", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL },
		.mux = { CGU_REG_LPCDR, 31, 1 },
		.div = { CGU_REG_LPCDR, 0, 1, 8, 28, 27, 26 },
		.gate = { CGU_REG_CLKGR, 24 },
	},

	[JZ4775_CLK_MSCMUX] = {
		"msc_mux", CGU_CLK_MUX,
		.parents = { -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL, -1 },
		.mux = { CGU_REG_MSC0CDR, 30, 2 },
	},

	[JZ4775_CLK_MSC0] = {
		"msc0", CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_MSCMUX },
		.div = { CGU_REG_MSC0CDR, 0, 2, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR, 4 },
	},

	[JZ4775_CLK_MSC1] = {
		"msc1", CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_MSCMUX },
		.div = { CGU_REG_MSC1CDR, 0, 2, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR, 5 },
	},

	[JZ4775_CLK_SSI] = {
		"ssi", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_EXCLK, -1, JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL },
		.mux = { CGU_REG_SSICDR, 30, 2 },
		.div = { CGU_REG_SSICDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CLKGR, 6 },
	},

	[JZ4775_CLK_CIM0] = {
		/* T20 CIMCDR: mux[31:30], CE=29 BUSY=28 STOP=27(gate), div[7:0] */
		"cim0", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL },
		.mux = { CGU_REG_CIM0CDR, 30, 2 },
		.div = { CGU_REG_CIM0CDR, 0, 1, 8, 29, 28, 27 },
		.gate = { CGU_REG_CIM0CDR, 27 },
	},

	/* T20: the second CIM maps to the CSI clock gate (CLKGR bit 25). */
	[JZ4775_CLK_CIM1] = {
		"cim1", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL },
		.mux = { CGU_REG_CIM1CDR, 31, 1 },
		.div = { CGU_REG_CIM1CDR, 0, 1, 8, 30, 29, 28 },
		.gate = { CGU_REG_CLKGR, 25 },
	},

	/*
	 * T20 ISP clocks. reg 0x80 (ISPCDR) is the ISP functional-clock divider:
	 * mux[31:30] SELECTOR_3={SCLKA,MPLL,VPLL,VPLL}, CE=29 BUSY=28 STOP=27(gate),
	 * div[3:0]. The ISP register/bus clock is the separate CLKGR bit23 gate.
	 * The VIC (0x13300000) + ISP core (0x13380000) only respond once both are on.
	 */
	[JZ4775_CLK_CGU_ISP] = {
		"cgu_isp", CGU_CLK_MUX | CGU_CLK_DIV | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_SCLKA, JZ4775_CLK_MPLL },
		.mux = { CGU_REG_ISPCDR, 30, 2 },
		.div = { CGU_REG_ISPCDR, 0, 1, 4, 29, 28, 27 },
		.gate = { CGU_REG_ISPCDR, 27 },
	},

	[JZ4775_CLK_ISP] = {
		"isp", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_CGU_ISP },
		.gate = { CGU_REG_CLKGR, 23 },
	},

	[JZ4775_CLK_EXCLK_DIV512] = {
		"exclk_div512", CGU_CLK_FIXDIV,
		.parents = { JZ4775_CLK_EXCLK },
		.fixdiv = { 512 },
	},

	[JZ4775_CLK_RTC] = {
		"rtc_ercs", CGU_CLK_MUX | CGU_CLK_GATE,
		.parents = { JZ4775_CLK_EXCLK_DIV512, JZ4775_CLK_RTCLK },
		.mux = { CGU_REG_OPCR, 2, 1},
		.gate = { CGU_REG_CLKGR, 29 },
	},

	/* Gate-only clocks */

	/* T20 SFC: no CDR divider register; just a CLKGR gate off PCLK. */
	[JZ4775_CLK_SFC] = {
		"sfc", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_PCLK },
		.gate = { CGU_REG_CLKGR, 20 },
	},

	[JZ4775_CLK_I2C0] = {
		"i2c0", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_PCLK },
		.gate = { CGU_REG_CLKGR, 7 },
	},

	[JZ4775_CLK_I2C1] = {
		"i2c1", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_PCLK },
		.gate = { CGU_REG_CLKGR, 8 },
	},

	[JZ4775_CLK_SADC] = {
		"sadc", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_EXCLK },
		.gate = { CGU_REG_CLKGR, 13 },
	},

	[JZ4775_CLK_UART0] = {
		"uart0", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_EXCLK },
		.gate = { CGU_REG_CLKGR, 14 },
	},

	[JZ4775_CLK_UART1] = {
		"uart1", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_EXCLK },
		.gate = { CGU_REG_CLKGR, 15 },
	},

	[JZ4775_CLK_PDMA] = {
		"pdma", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_EXCLK },
		.gate = { CGU_REG_CLKGR, 21 },
	},

	[JZ4775_CLK_TCU] = {
		"tcu", CGU_CLK_GATE,
		.parents = { JZ4775_CLK_EXCLK },
		.gate = { CGU_REG_CLKGR, 30 },
	},
};

static void __init jz4775_cgu_init(struct device_node *np)
{
	int retval;

	cgu = ingenic_cgu_new(jz4775_cgu_clocks,
			      ARRAY_SIZE(jz4775_cgu_clocks), np);
	if (!cgu) {
		pr_err("%s: failed to initialise CGU\n", __func__);
		return;
	}

	retval = ingenic_cgu_register_clocks(cgu);
	if (retval) {
		pr_err("%s: failed to register CGU Clocks\n", __func__);
		return;
	}

	ingenic_cgu_register_syscore(cgu);
}

/*
 * CGU has some children devices, this is useful for probing children devices
 * in the case where the device node is compatible with "simple-mfd".
 */
CLK_OF_DECLARE_DRIVER(jz4775_cgu, "ingenic,jz4775-cgu", jz4775_cgu_init);
