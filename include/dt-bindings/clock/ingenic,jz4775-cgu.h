/* SPDX-License-Identifier: GPL-2.0 */
/*
 * This header provides clock numbers for the ingenic,jz4775-cgu DT binding.
 *
 * They model the Ingenic T20 (a JZ4775-family camera SoC). Clocks that exist
 * on the generic JZ4775 but not on the T20 (I2C2, GMAC, MSC2, UHC/OHCI, the
 * extra UARTs, PCM, BCH and NEMC, plus the CLKGR1-only blocks) are omitted.
 *
 * They are roughly ordered as:
 *   - external clocks
 *   - PLLs
 *   - muxes/dividers in the order they appear in the programmers manual
 *   - gates in order of their bit in the CLKGR register
 */

#ifndef __DT_BINDINGS_CLOCK_JZ4775_CGU_H__
#define __DT_BINDINGS_CLOCK_JZ4775_CGU_H__

#define JZ4775_CLK_EXCLK		0
#define JZ4775_CLK_RTCLK		1
#define JZ4775_CLK_APLL			2
#define JZ4775_CLK_MPLL			3
#define JZ4775_CLK_OTGPHY		4
#define JZ4775_CLK_SCLKA		5
#define JZ4775_CLK_CPUMUX		6
#define JZ4775_CLK_CPU			7
#define JZ4775_CLK_L2CACHE		8
#define JZ4775_CLK_AHB0			9
#define JZ4775_CLK_AHB2PMUX		10
#define JZ4775_CLK_AHB2			11
#define JZ4775_CLK_PCLK			12
#define JZ4775_CLK_DDR			13
#define JZ4775_CLK_OTG			14
#define JZ4775_CLK_EXCLK_DIV2		15
#define JZ4775_CLK_I2S			16
#define JZ4775_CLK_LCD			17
#define JZ4775_CLK_MSCMUX		18
#define JZ4775_CLK_MSC0			19
#define JZ4775_CLK_MSC1			20
#define JZ4775_CLK_SSI			21
#define JZ4775_CLK_CIM0			22
#define JZ4775_CLK_CIM1			23
#define JZ4775_CLK_EXCLK_DIV512		24
#define JZ4775_CLK_RTC			25
#define JZ4775_CLK_I2C0			26
#define JZ4775_CLK_I2C1			27
#define JZ4775_CLK_SADC			28
#define JZ4775_CLK_UART0		29
#define JZ4775_CLK_UART1		30
#define JZ4775_CLK_PDMA			31
/* T20: reg 0x80 (mainline "CIM1CDR") is the ISP clock divider */
#define JZ4775_CLK_CGU_ISP		32
#define JZ4775_CLK_ISP			33
/* T20 SFC: CLKGR bit 20 gate, sourced from PCLK (no dedicated CDR register) */
#define JZ4775_CLK_SFC			34
#define JZ4775_CLK_TCU			35

#endif /* __DT_BINDINGS_CLOCK_JZ4775_CGU_H__ */
