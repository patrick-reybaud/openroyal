/*
 * This file is part of the Black Magic Debug project.
 *
 * Copyright (C) 2026 Workspace_Multiplex contributors
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions are met:
 *
 * 1. Redistributions of source code must retain the above copyright notice, this
 *    list of conditions and the following disclaimer.
 *
 * 2. Redistributions in binary form must reproduce the above copyright notice,
 *    this list of conditions and the following disclaimer in the documentation
 *    and/or other materials provided with the distribution.
 *
 * 3. Neither the name of the copyright holder nor the names of its
 *    contributors may be used to endorse or promote products derived from
 *    this software without specific prior written permission.
 *
 * THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS"
 * AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE
 * IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
 * DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE
 * FOR ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL
 * DAMAGES (INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR
 * SERVICES; LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER
 * CAUSED AND ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY,
 * OR TORT (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 * OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

/*
 * Support for Texas Instruments MSP430 1xx/2xx/4xx parts (JTAG ID 0x89) over 4-wire JTAG.
 *
 * Protocol reference: TI SLAU320 "MSP430 Programming With the JTAG Interface", 1xx/2xx/4xx family, both the
 * original 16-bit CPU (e.g. MSP430F149) and the 20-bit MSP430X CPU (e.g. MSP430F2618), not the 5xx "Xv2" parts.
 * The two differ in two places only (SLAU320 section 2.2.4.1.1 and the Replicator430X reference code): the JTAG
 * address register is 20 bits wide and must always be loaded with a 20-bit shift, and the program counter is
 * loaded with MOVA #imm20,PC instead of MOV #imm16,PC.
 *
 * The MSP430 TAP is not IEEE 1149.1 friendly enough for the generic scan code:
 *  - there is no IDCODE register, the JTAG ID (0x89) is what the IR captures;
 *  - while the TAP sits in Run-Test/Idle, the TDI pin is the CPU clock ("TCLK"), so TDI must
 *    never glitch there and must be put back to its previous level after every shift;
 *  - Flash programming is timed by TCLK, which has to be strobed at 257..476kHz.
 * For these reasons this driver bit-bangs the JTAG pins itself, with TCK idling high as TI does.
 *
 * Scope: identification, memory read, RAM/peripheral write, main Flash segment erase and write.
 * Deliberately not implemented: mass erase and information memory erase (it holds calibration
 * data on many boards), fuse blowing, register access, run control with breakpoints.
 *
 * Wiring: TCK, TMS, TDI, TDO, GND, and optionally nRST to RST/NMI. On ST-Link v3, TDI is also
 * available on the UART TX pin (see msp430_tdi()). Devices with dedicated JTAG
 * pins only (no TEST pin entry sequence), e.g. MSP430F13x/14x/15x/16x/43x/44x.
 */

#include "general.h"
#include "platform.h"
#include "gdb_packet.h"
#include "target.h"
#include "target_internal.h"
#include "msp430.h"

#include <libopencm3/cm3/cortex.h>
#include <libopencm3/cm3/dwt.h>
#include <libopencm3/cm3/scs.h>
#include <libopencm3/stm32/rcc.h>

/* Instruction register values, written the way they are shifted here: MSb first (LSb-first value in comment) */
#define MSP430_IR_CNTRL_SIG_16BIT   0xc8U /* 0x13 */
#define MSP430_IR_CNTRL_SIG_CAPTURE 0x28U /* 0x14 */
#define MSP430_IR_CNTRL_SIG_RELEASE 0xa8U /* 0x15 */
#define MSP430_IR_DATA_16BIT        0x82U /* 0x41 */
#define MSP430_IR_DATA_QUICK        0xc2U /* 0x43 */
#define MSP430_IR_ADDR_16BIT        0xc1U /* 0x83 */
#define MSP430_IR_ADDR_CAPTURE      0x21U /* 0x84 */
#define MSP430_IR_DATA_TO_ADDR      0xa1U /* 0x85 */
#define MSP430_IR_BYPASS            0xffU

#define MSP430_JTAG_ID 0x89U

/* JTAG control signal register values */
#define MSP430_CNTRL_READ_WORD   0x2409U
#define MSP430_CNTRL_READ_BYTE   0x2419U
#define MSP430_CNTRL_WRITE_WORD  0x2408U
#define MSP430_CNTRL_WRITE_BYTE  0x2418U
#define MSP430_CNTRL_JTAG_CTRL   0x2401U /* JTAG owns RW and BYTE, CPU not halted */
#define MSP430_CNTRL_CPU_CTRL    0x3401U /* CPU owns RW and BYTE */
#define MSP430_CNTRL_POR         0x2c01U
#define MSP430_CNTRL_TCE         0x0200U /* CPU clock is synchronised to TCLK */
#define MSP430_CNTRL_INSTR_FETCH 0x0080U

/* Peripheral registers used for Flash operations */
#define MSP430_WDTCTL      0x0120U
#define MSP430_FCTL1       0x0128U
#define MSP430_FCTL2       0x012aU
#define MSP430_FCTL3       0x012cU
#define MSP430_WDT_HOLD    0x5a80U
#define MSP430_FCTL1_IDLE  0xa500U
#define MSP430_FCTL1_WRITE 0xa540U
#define MSP430_FCTL1_ERASE 0xa502U /* Segment erase only */
#define MSP430_FCTL2_MCLK  0xa540U /* Flash timing generator clocked from MCLK (= TCLK under JTAG), /1 */
#define MSP430_FCTL3_OPEN  0xa500U
#define MSP430_FCTL3_LOCK  0xa510U

#define MSP430_DEVICE_ID_ADDR 0x0ff0U

/* Device IDs (bytes at 0x0ff0, 0x0ff1) of the families this driver knows the memory map of */
#define MSP430_ID_F14X  0xf149U /* F13x, F14x: 16-bit CPU */
#define MSP430_ID_F26X  0xf26fU /* F241x, F261x: MSP430X CPU */
#define MSP430_ID_FG46X 0xf46fU /* FG461x: MSP430X CPU */

/* Timing */
#define MSP430_TCK_HALF_PERIOD_US 1U      /* ~500kHz TCK, far below the 5MHz the slowest parts allow */
#define MSP430_FLASH_TCLK_HZ      350000U /* Flash timing generator must see 257..476kHz */
#define MSP430_WRITE_STROBES      35U     /* F1xx/F4xx need at least 33 */
#define MSP430_ERASE_STROBES      4820U   /* Segment erase */

#define MSP430_ENTRY_TRIES 7U
#define MSP430_SYNC_TRIES  50U

#define MSP430_REGS_SIZE (16U * 2U)

typedef struct msp430_priv {
	uint16_t device_id;
	bool cpux;
	bool running;
	bool error;
} msp430_priv_s;

static uint32_t msp430_cycles_per_us;
/*
 * Width of the JTAG address register shifts: 20 bits until the part is known to have the 16-bit CPU.
 * A 20-bit shift is harmless on a 16-bit address register (the four leading bits fall out the far end),
 * while a 16-bit shift on an MSP430X part leaves address bits 19:16 undefined.
 */
static bool msp430_address_16bit;
/* MSP430X CPU: the program counter is loaded with MOVA */
static bool msp430_cpux;
/* Level TDI must have whenever the TAP is in Run-Test/Idle: it is the CPU clock there */
static bool msp430_tclk_level = true;
static char msp430_driver_name[24];

/* ---------------------------------------------------------------- Timing helpers */

static void msp430_timing_init(void)
{
	SCS_DEMCR |= SCS_DEMCR_TRCENA;
	DWT_LAR = 0xc5acce55U; /* Cortex-M7 keeps the DWT locked by default, harmless elsewhere */
	DWT_CTRL |= DWT_CTRL_CYCCNTENA;
	msp430_cycles_per_us = rcc_ahb_frequency / 1000000U;
}

static inline void msp430_delay_us(const uint32_t microseconds)
{
	const uint32_t start = DWT_CYCCNT;
	const uint32_t cycles = microseconds * msp430_cycles_per_us;
	while ((DWT_CYCCNT - start) < cycles)
		continue;
}

/* ---------------------------------------------------------------- Pin level access */

/*
 * Some ST-Link v3 MINI carrier boards only bring out the SWD and virtual COM port signals, so TDI
 * (pad 28 of the module's edge connector) is not reachable. While this driver owns the pins, TDI is
 * therefore mirrored on the probe's UART TX pin (T_VCP_RX in ST's naming), which such boards do route.
 * The UART pin function is restored when the pins are released.
 */
#ifdef PLATFORMS_STLINKV3_PLATFORM_H
#define MSP430_TDI_MIRROR_PORT USBUSART_PORT
#define MSP430_TDI_MIRROR_PIN  USBUSART_TX_PIN
#endif

static inline void msp430_tdi(const bool level)
{
	gpio_set_val(TDI_PORT, TDI_PIN, level);
#ifdef MSP430_TDI_MIRROR_PORT
	gpio_set_val(MSP430_TDI_MIRROR_PORT, MSP430_TDI_MIRROR_PIN, level);
#endif
}

static void msp430_pins_claim(void)
{
#ifdef MSP430_TDI_MIRROR_PORT
	gpio_set(MSP430_TDI_MIRROR_PORT, MSP430_TDI_MIRROR_PIN);
	gpio_mode_setup(MSP430_TDI_MIRROR_PORT, GPIO_MODE_OUTPUT, GPIO_PUPD_NONE, MSP430_TDI_MIRROR_PIN);
	gpio_set_output_options(MSP430_TDI_MIRROR_PORT, GPIO_OTYPE_PP, GPIO_OSPEED_25MHZ, MSP430_TDI_MIRROR_PIN);
#endif
}

static void msp430_pins_release(void)
{
#ifdef MSP430_TDI_MIRROR_PORT
	UART_PIN_SETUP();
#endif
}

static bool msp430_tck_pulse(void)
{
	gpio_clear(TCK_PORT, TCK_PIN);
	msp430_delay_us(MSP430_TCK_HALF_PERIOD_US);
	gpio_set(TCK_PORT, TCK_PIN);
	msp430_delay_us(MSP430_TCK_HALF_PERIOD_US);
	/* TDO only changes on falling TCK edges, so it is stable here */
	return gpio_get(TDO_PORT, TDO_PIN) != 0;
}

/* Only valid while the TAP is in Run-Test/Idle */
static void msp430_tclk(const bool level)
{
	msp430_tdi(level);
	msp430_tclk_level = level;
	msp430_delay_us(1U);
}

static void msp430_tclk_pulse(void)
{
	msp430_tclk(false);
	msp430_tclk(true);
}

/* Shift `bits` bits MSb first starting in Shift-xR, then walk back to Run-Test/Idle restoring TCLK */
static uint32_t msp430_shift(const uint32_t data_out, const size_t bits)
{
	uint32_t data_in = 0;
	for (size_t bit = bits; bit-- > 0U;) {
		msp430_tdi((data_out >> bit) & 1U);
		if (bit == 0U)
			gpio_set(TMS_PORT, TMS_PIN); /* Last bit: leave for Exit1-xR */
		data_in = (data_in << 1U) | (msp430_tck_pulse() ? 1U : 0U);
	}
	/* Exit1-xR: TDI goes back to the TCLK level before Run-Test/Idle is reached */
	msp430_tdi(msp430_tclk_level);
	msp430_tck_pulse(); /* Update-xR */
	gpio_clear(TMS_PORT, TMS_PIN);
	msp430_tck_pulse(); /* Run-Test/Idle */
	return data_in;
}

/* Returns what the IR captured, which is the JTAG ID on these parts */
static uint8_t msp430_ir_shift(const uint8_t instruction)
{
	msp430_tdi(msp430_tclk_level);
	gpio_set(TMS_PORT, TMS_PIN);
	msp430_tck_pulse(); /* Select-DR-Scan */
	msp430_tck_pulse(); /* Select-IR-Scan */
	gpio_clear(TMS_PORT, TMS_PIN);
	msp430_tck_pulse(); /* Capture-IR */
	msp430_tck_pulse(); /* Shift-IR */
	return (uint8_t)msp430_shift(instruction, 8U);
}

static uint16_t msp430_dr_shift16(const uint16_t data)
{
	msp430_tdi(msp430_tclk_level);
	gpio_set(TMS_PORT, TMS_PIN);
	msp430_tck_pulse(); /* Select-DR-Scan */
	gpio_clear(TMS_PORT, TMS_PIN);
	msp430_tck_pulse(); /* Capture-DR */
	msp430_tck_pulse(); /* Shift-DR */
	return (uint16_t)msp430_shift(data, 16U);
}

/*
 * Load the JTAG address register. The address goes in MSb first, bits 19..0 in their natural order
 * (SLAU320 figure 2-5); only what comes back on TDO is reordered, and it is not used here.
 */
static void msp430_dr_shift_addr(const uint32_t addr)
{
	msp430_tdi(msp430_tclk_level);
	gpio_set(TMS_PORT, TMS_PIN);
	msp430_tck_pulse(); /* Select-DR-Scan */
	gpio_clear(TMS_PORT, TMS_PIN);
	msp430_tck_pulse(); /* Capture-DR */
	msp430_tck_pulse(); /* Shift-DR */
	if (msp430_address_16bit)
		msp430_shift(addr & 0xffffU, 16U);
	else
		msp430_shift(addr & 0xfffffU, 20U);
}

/* Reset the TAP, park it in Run-Test/Idle and run the fuse check so the JTAG logic gets enabled */
static void msp430_tap_reset(void)
{
	/* TDI high first: the fuse check current flows through it */
	msp430_tdi(true);
	msp430_tclk_level = true;
	gpio_set(TMS_PORT, TMS_PIN);
	gpio_set(TCK_PORT, TCK_PIN);
	msp430_delay_us(10U);
	for (size_t cycle = 0; cycle < 6U; ++cycle)
		msp430_tck_pulse(); /* Test-Logic-Reset */
	gpio_clear(TCK_PORT, TCK_PIN);
	msp430_delay_us(MSP430_TCK_HALF_PERIOD_US);
	gpio_clear(TMS_PORT, TMS_PIN);
	gpio_set(TCK_PORT, TCK_PIN); /* Run-Test/Idle */
	msp430_delay_us(MSP430_TCK_HALF_PERIOD_US);
	gpio_set(TMS_PORT, TMS_PIN);
	/* Fuse check: two low pulses on TMS while TCK stays high */
	for (size_t pulse = 0; pulse < 2U; ++pulse) {
		msp430_delay_us(5U);
		gpio_clear(TMS_PORT, TMS_PIN);
		msp430_delay_us(5U);
		gpio_set(TMS_PORT, TMS_PIN);
	}
	msp430_delay_us(5U);
}

/* Emit TCLK strobes at the Flash timing frequency. TCLK must be low on entry and is low on exit. */
static void msp430_tclk_strobes(const uint32_t count)
{
	const uint32_t half_period = rcc_ahb_frequency / (2U * MSP430_FLASH_TCLK_HZ);
	uint32_t deadline = DWT_CYCCNT + half_period;
	for (uint32_t edge = 0; edge < count * 2U; ++edge) {
		msp430_tdi((edge & 1U) == 0U);
		while ((int32_t)(DWT_CYCCNT - deadline) < 0)
			continue;
		/* If an interrupt made us late, restart the schedule instead of bursting to catch up */
		const uint32_t now = DWT_CYCCNT;
		if (now - deadline > half_period)
			deadline = now;
		deadline += half_period;
	}
	msp430_tdi(false);
	msp430_tclk_level = false;
}

/* ---------------------------------------------------------------- SLAU320 procedures */

static bool msp430_set_instruction_fetch(void)
{
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_CAPTURE);
	for (size_t attempt = 0; attempt < MSP430_SYNC_TRIES; ++attempt) {
		if (msp430_dr_shift16(0x0000U) & MSP430_CNTRL_INSTR_FETCH)
			return true;
		msp430_tclk_pulse();
	}
	return false;
}

static void msp430_halt_cpu(void)
{
	msp430_set_instruction_fetch();
	msp430_ir_shift(MSP430_IR_DATA_16BIT);
	msp430_dr_shift16(0x3fffU); /* JMP $ */
	msp430_tclk(false);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_READ_WORD); /* Sets HALT_JTAG */
	msp430_tclk(true);
}

static void msp430_release_cpu(void)
{
	msp430_tclk(false);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_JTAG_CTRL); /* Clears HALT_JTAG */
	msp430_ir_shift(MSP430_IR_ADDR_CAPTURE);
	msp430_tclk(true);
}

static void msp430_set_pc(const uint32_t addr)
{
	msp430_set_instruction_fetch();
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_CPU_CTRL);
	msp430_ir_shift(MSP430_IR_DATA_16BIT);
	if (msp430_cpux)
		msp430_dr_shift16((uint16_t)(0x0080U | ((addr >> 8U) & 0x0f00U))); /* MOVA #addr20, PC */
	else
		msp430_dr_shift16(0x4030U); /* MOV #addr, PC */
	msp430_tclk_pulse();
	msp430_dr_shift16((uint16_t)addr);
	msp430_tclk_pulse();
	msp430_ir_shift(MSP430_IR_ADDR_CAPTURE);
	msp430_tclk(false); /* PC now holds addr */
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_JTAG_CTRL);
}

static uint16_t msp430_read_mem(const uint32_t addr, const bool word)
{
	msp430_halt_cpu();
	msp430_tclk(false);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(word ? MSP430_CNTRL_READ_WORD : MSP430_CNTRL_READ_BYTE);
	msp430_ir_shift(MSP430_IR_ADDR_16BIT);
	msp430_dr_shift_addr(addr);
	msp430_ir_shift(MSP430_IR_DATA_TO_ADDR);
	msp430_tclk(true);
	msp430_tclk(false);
	const uint16_t value = msp430_dr_shift16(0x0000U);
	msp430_release_cpu();
	return value;
}

/* Block read of `words` 16-bit words from an even address, not suitable for peripheral registers */
static void msp430_read_mem_quick(const uint32_t addr, uint8_t *const dest, const size_t words)
{
	msp430_set_pc(addr - 4U);
	msp430_halt_cpu();
	msp430_tclk(false);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_READ_WORD);
	msp430_ir_shift(MSP430_IR_DATA_QUICK);
	for (size_t index = 0; index < words; ++index) {
		msp430_tclk(true);
		msp430_tclk(false);
		const uint16_t value = msp430_dr_shift16(0x0000U);
		dest[index * 2U] = (uint8_t)value;
		dest[index * 2U + 1U] = (uint8_t)(value >> 8U);
	}
	msp430_release_cpu();
}

/* One bus write cycle, CPU already halted and TCLK low on entry, TCLK high on exit */
static void msp430_bus_write(const uint32_t addr, const uint16_t value)
{
	msp430_ir_shift(MSP430_IR_ADDR_16BIT);
	msp430_dr_shift_addr(addr);
	msp430_ir_shift(MSP430_IR_DATA_TO_ADDR);
	msp430_dr_shift16(value);
	msp430_tclk(true);
}

static void msp430_write_mem(const uint32_t addr, const uint16_t value, const bool word)
{
	msp430_halt_cpu();
	msp430_tclk(false);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(word ? MSP430_CNTRL_WRITE_WORD : MSP430_CNTRL_WRITE_BYTE);
	msp430_bus_write(addr, value);
	msp430_release_cpu();
}

/* Put the Flash controller in `mode` (write or segment erase), unlocked, clocked from TCLK */
static void msp430_flash_open(const uint16_t mode)
{
	msp430_halt_cpu();
	msp430_tclk(false);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_WRITE_WORD);
	msp430_bus_write(MSP430_FCTL1, mode);
	msp430_tclk(false);
	msp430_bus_write(MSP430_FCTL2, MSP430_FCTL2_MCLK);
	msp430_tclk(false);
	msp430_bus_write(MSP430_FCTL3, MSP430_FCTL3_OPEN);
	msp430_tclk(false);
}

/* Entered with TCLK low and the control register selected for a read */
static void msp430_flash_close(void)
{
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_WRITE_WORD);
	msp430_bus_write(MSP430_FCTL1, MSP430_FCTL1_IDLE);
	msp430_tclk(false);
	msp430_bus_write(MSP430_FCTL3, MSP430_FCTL3_LOCK);
	msp430_release_cpu();
}

static void msp430_flash_write_words(const uint32_t addr, const uint8_t *const data, const size_t words)
{
	msp430_flash_open(MSP430_FCTL1_WRITE);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	for (size_t index = 0; index < words; ++index) {
		const uint16_t value = (uint16_t)(data[index * 2U] | (data[index * 2U + 1U] << 8U));
		/* Erased words need no programming, skipping them keeps the cumulative programming time down */
		if (value == 0xffffU)
			continue;
		msp430_dr_shift16(MSP430_CNTRL_WRITE_WORD);
		msp430_bus_write(addr + (uint32_t)(index * 2U), value);
		msp430_tclk(false);
		msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
		msp430_dr_shift16(MSP430_CNTRL_READ_WORD);
		/* The programming time is counted in TCLK cycles: keep the burst undisturbed */
		cm_disable_interrupts();
		msp430_tclk_strobes(MSP430_WRITE_STROBES);
		cm_enable_interrupts();
	}
	msp430_flash_close();
}

static void msp430_flash_erase_segment(const uint32_t addr)
{
	msp430_flash_open(MSP430_FCTL1_ERASE);
	msp430_bus_write(addr, 0x55aaU); /* Dummy write starts the erase */
	msp430_tclk(false);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_READ_WORD);
	msp430_tclk_strobes(MSP430_ERASE_STROBES);
	msp430_flash_close();
}

/* Power-on reset through JTAG, leaves the CPU under JTAG control with the watchdog stopped */
static bool msp430_execute_por(void)
{
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_POR);
	msp430_dr_shift16(MSP430_CNTRL_JTAG_CTRL);
	msp430_tclk_pulse();
	msp430_tclk_pulse();
	msp430_tclk(false);
	const uint8_t jtag_id = msp430_ir_shift(MSP430_IR_ADDR_CAPTURE);
	msp430_tclk(true);
	msp430_write_mem(MSP430_WDTCTL, MSP430_WDT_HOLD, true);
	return jtag_id == MSP430_JTAG_ID;
}

/* Reset the part and hand the pins back to it */
static void msp430_release_device(void)
{
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_POR);
	msp430_dr_shift16(MSP430_CNTRL_JTAG_CTRL);
	msp430_ir_shift(MSP430_IR_CNTRL_SIG_RELEASE);
}

static bool msp430_fuse_blown(void)
{
	/* The first try can give a wrong answer */
	for (size_t attempt = 0; attempt < 3U; ++attempt) {
		msp430_ir_shift(MSP430_IR_CNTRL_SIG_CAPTURE);
		if (msp430_dr_shift16(0xaaaaU) == 0x5555U)
			return true;
	}
	return false;
}

typedef enum msp430_entry {
	MSP430_ENTRY_OK,
	MSP430_ENTRY_NO_DEVICE,
	MSP430_ENTRY_FUSE_BLOWN,
	MSP430_ENTRY_NO_SYNC,
} msp430_entry_e;

/* Take control of the CPU. On success the CPU is synchronised to TCLK and fetching instructions. */
static msp430_entry_e msp430_get_device(uint8_t *const jtag_id_out)
{
	msp430_timing_init();
	msp430_pins_claim();
	platform_target_clk_output_enable(true);
	TMS_SET_MODE();
	platform_nrst_set_val(false);

	uint8_t jtag_id = 0;
	for (size_t attempt = 0; attempt < MSP430_ENTRY_TRIES; ++attempt) {
		msp430_tap_reset();
		jtag_id = msp430_ir_shift(MSP430_IR_BYPASS);
		if (jtag_id == MSP430_JTAG_ID)
			break;
		platform_delay(10U);
	}
	if (jtag_id_out)
		*jtag_id_out = jtag_id;
	if (jtag_id != MSP430_JTAG_ID)
		return MSP430_ENTRY_NO_DEVICE;
	if (msp430_fuse_blown())
		return MSP430_ENTRY_FUSE_BLOWN;

	msp430_ir_shift(MSP430_IR_CNTRL_SIG_16BIT);
	msp430_dr_shift16(MSP430_CNTRL_JTAG_CTRL);
	if (msp430_ir_shift(MSP430_IR_CNTRL_SIG_CAPTURE) != MSP430_JTAG_ID)
		return MSP430_ENTRY_NO_SYNC;
	for (size_t attempt = 0; attempt < MSP430_SYNC_TRIES; ++attempt) {
		if (msp430_dr_shift16(0x0000U) & MSP430_CNTRL_TCE)
			return msp430_set_instruction_fetch() ? MSP430_ENTRY_OK : MSP430_ENTRY_NO_SYNC;
	}
	return MSP430_ENTRY_NO_SYNC;
}

/* Leave the JTAG pins in the state the rest of the firmware expects */
static void msp430_pins_idle(void)
{
	gpio_clear(TCK_PORT, TCK_PIN);
	platform_target_clk_output_enable(false);
	msp430_pins_release();
}

/* ---------------------------------------------------------------- Target glue */

/* The low-level routines are shared by the whole driver: tell them which CPU this target has */
static void msp430_select(const msp430_priv_s *const priv)
{
	msp430_cpux = priv->cpux;
	msp430_address_16bit = !priv->cpux;
}

static bool msp430_attach(target_s *const target)
{
	msp430_priv_s *const priv = target->target_storage;
	msp430_select(priv);
	if (msp430_get_device(NULL) != MSP430_ENTRY_OK || !msp430_execute_por()) {
		msp430_pins_idle();
		return false;
	}
	priv->running = false;
	priv->error = false;
	return true;
}

static void msp430_detach(target_s *const target)
{
	msp430_priv_s *const priv = target->target_storage;
	if (!priv->running)
		msp430_release_device();
	priv->running = true;
	msp430_pins_idle();
}

static bool msp430_check_error(target_s *const target)
{
	msp430_priv_s *const priv = target->target_storage;
	const bool error = priv->error;
	priv->error = false;
	return error;
}

static void msp430_mem_read(target_s *const target, void *const dest, const target_addr64_t src, const size_t len)
{
	msp430_priv_s *const priv = target->target_storage;
	uint8_t *data = dest;
	uint32_t addr = (uint32_t)src;
	size_t remaining = len;
	if (priv->running || addr + len > (priv->cpux ? 0x20000U : 0x10000U)) {
		priv->error = true;
		memset(dest, 0xff, len);
		return;
	}
	while (remaining) {
		if (addr < 0x0100U) {
			/* 8-bit peripherals */
			*data++ = (uint8_t)msp430_read_mem(addr++, false);
			--remaining;
		} else if (addr < 0x0200U || (addr & 1U) || remaining == 1U) {
			/* 16-bit peripherals and unaligned ends: read the whole word, keep one byte */
			const uint16_t value = msp430_read_mem(addr & ~1U, true);
			*data++ = (addr & 1U) ? (uint8_t)(value >> 8U) : (uint8_t)value;
			++addr;
			--remaining;
		} else {
			const size_t words = remaining / 2U;
			msp430_read_mem_quick(addr, data, words);
			data += words * 2U;
			addr += words * 2U;
			remaining -= words * 2U;
		}
	}
}

/* RAM and peripheral writes only, Flash goes through the Flash routines */
static void msp430_mem_write(target_s *const target, const target_addr64_t dest, const void *const src, const size_t len)
{
	msp430_priv_s *const priv = target->target_storage;
	const uint8_t *data = src;
	uint32_t addr = (uint32_t)dest;
	size_t remaining = len;
	if (priv->running || addr + len > 0x1000U) {
		priv->error = true;
		return;
	}
	while (remaining) {
		if (addr >= 0x0100U && !(addr & 1U) && remaining >= 2U) {
			msp430_write_mem(addr, (uint16_t)(data[0] | (data[1] << 8U)), true);
			data += 2U;
			addr += 2U;
			remaining -= 2U;
		} else {
			msp430_write_mem(addr++, *data++, false);
			--remaining;
		}
	}
}

static void msp430_regs_read(target_s *const target, void *const data)
{
	/* Register access is not implemented, report zeros so a GDB session does not error out */
	(void)target;
	memset(data, 0, MSP430_REGS_SIZE);
}

static void msp430_regs_write(target_s *const target, const void *const data)
{
	(void)target;
	(void)data;
}

static void msp430_reset(target_s *const target)
{
	msp430_priv_s *const priv = target->target_storage;
	if (priv->running)
		return;
	if (!msp430_execute_por())
		priv->error = true;
}

static void msp430_halt_request(target_s *const target)
{
	msp430_priv_s *const priv = target->target_storage;
	if (!priv->running)
		return;
	msp430_select(priv);
	if (msp430_get_device(NULL) == MSP430_ENTRY_OK && msp430_execute_por())
		priv->running = false;
	else
		priv->error = true;
}

static target_halt_reason_e msp430_halt_poll(target_s *const target, target_addr64_t *const watch)
{
	(void)watch;
	const msp430_priv_s *const priv = target->target_storage;
	return priv->running ? TARGET_HALT_RUNNING : TARGET_HALT_REQUEST;
}

/* "Resume" restarts the firmware from reset: there is no run control with breakpoints here */
static void msp430_halt_resume(target_s *const target, const bool step)
{
	(void)step;
	msp430_priv_s *const priv = target->target_storage;
	if (priv->running)
		return;
	msp430_release_device();
	priv->running = true;
}

static bool msp430_flash_erase(target_flash_s *const flash, const target_addr_t addr, const size_t len)
{
	const msp430_priv_s *const priv = flash->t->target_storage;
	if (priv->running)
		return false;
	for (size_t offset = 0; offset < len; offset += flash->blocksize)
		msp430_flash_erase_segment(addr + (uint32_t)offset);
	return true;
}

static bool msp430_flash_write(
	target_flash_s *const flash, const target_addr_t dest, const void *const src, const size_t len)
{
	const msp430_priv_s *const priv = flash->t->target_storage;
	if (priv->running || (dest & 1U) || (len & 1U))
		return false;
	msp430_flash_write_words(dest, src, len / 2U);
	return true;
}

static void msp430_add_flash(target_s *const target, const uint32_t start, const size_t length, const size_t blocksize)
{
	target_flash_s *const flash = calloc(1, sizeof(*flash));
	if (!flash) { /* calloc failed: heap exhaustion */
		DEBUG_ERROR("calloc: failed in %s\n", __func__);
		return;
	}
	flash->start = start;
	flash->length = length;
	flash->blocksize = blocksize;
	flash->writesize = blocksize;
	flash->erase = msp430_flash_erase;
	flash->write = msp430_flash_write;
	flash->erased = 0xffU;
	target_add_flash(target, flash);
}

/* Print the 4 hex digits of a device ID into the driver name without pulling in printf formatting */
static void msp430_format_name(const uint16_t device_id)
{
	static const char hex_digits[] = "0123456789ABCDEF";
	const char *const prefix = device_id == MSP430_ID_F14X  ? "MSP430F14x" :
							   device_id == MSP430_ID_F26X  ? "MSP430F26x" :
							   device_id == MSP430_ID_FG46X ? "MSP430FG46x" :
															  "MSP430";
	size_t offset = 0;
	for (; prefix[offset]; ++offset)
		msp430_driver_name[offset] = prefix[offset];
	msp430_driver_name[offset++] = ' ';
	msp430_driver_name[offset++] = '(';
	for (size_t nibble = 4U; nibble-- > 0U;)
		msp430_driver_name[offset++] = hex_digits[(device_id >> (nibble * 4U)) & 0xfU];
	msp430_driver_name[offset++] = ')';
	msp430_driver_name[offset] = '\0';
}

bool msp430_scan(void)
{
	target_list_free();

	/* Nothing is known about the part yet: 20-bit address shifts, 16-bit program counter load */
	msp430_address_16bit = false;
	msp430_cpux = false;

	uint8_t jtag_id = 0;
	const msp430_entry_e entry = msp430_get_device(&jtag_id);
	if (entry != MSP430_ENTRY_OK) {
		if (entry == MSP430_ENTRY_NO_DEVICE)
			gdb_outf("No MSP430 found: JTAG ID read as 0x%02x, expected 0x%02x\n", jtag_id, MSP430_JTAG_ID);
		else if (entry == MSP430_ENTRY_FUSE_BLOWN)
			gdb_out("MSP430 found but its JTAG security fuse is blown: no JTAG access possible\n");
		else
			gdb_out("MSP430 found but the CPU would not synchronise to JTAG\n");
		msp430_pins_idle();
		return false;
	}

	/* Reset the part and stop its watchdog so nothing disturbs the identification */
	if (!msp430_execute_por()) {
		gdb_out("MSP430 found but it did not come back from the JTAG reset\n");
		msp430_pins_idle();
		return false;
	}
	/* The two ID bytes come out swapped on the data bus */
	const uint16_t raw_id = msp430_read_mem(MSP430_DEVICE_ID_ADDR, true);
	const uint16_t device_id = (uint16_t)((raw_id << 8U) | (raw_id >> 8U));
	/* Let the part run again until something attaches to it */
	msp430_release_device();
	msp430_pins_idle();

	target_s *const target = target_new();
	if (!target)
		return false;
	msp430_priv_s *const priv = calloc(1, sizeof(*priv));
	if (!priv) { /* calloc failed: heap exhaustion */
		DEBUG_ERROR("calloc: failed in %s\n", __func__);
		return false;
	}
	priv->device_id = device_id;
	priv->cpux = device_id == MSP430_ID_F26X || device_id == MSP430_ID_FG46X;
	priv->running = true;
	target->target_storage = priv;

	msp430_format_name(device_id);
	target->driver = msp430_driver_name;
	target->core = "MSP430";
	target->part_id = device_id;

	target->attach = msp430_attach;
	target->detach = msp430_detach;
	target->check_error = msp430_check_error;
	target->mem_read = msp430_mem_read;
	target->mem_write = msp430_mem_write;
	target->regs_size = MSP430_REGS_SIZE;
	target->regs_read = msp430_regs_read;
	target->regs_write = msp430_regs_write;
	target->reset = msp430_reset;
	target->halt_request = msp430_halt_request;
	target->halt_poll = msp430_halt_poll;
	target->halt_resume = msp430_halt_resume;

	/*
	 * The information memory (0x1000-0x10ff) is left out on purpose: it can be read like any other address
	 * but this driver never erases or writes it (on 2xx parts its segment A holds the factory calibration).
	 */
	if (device_id == MSP430_ID_F26X) {
		/*
		 * F241x/F261x share one device ID. The map registered here is the MSP430F2618's (SLAS541 table 9-8):
		 * 8KiB of RAM at 0x1100, main Flash from 0x3100 to 0x1ffff. The first Flash segment is the upper
		 * half of the 512-byte block at 0x3000, whose lower half is RAM. Parts with less Flash (F2616, F2617)
		 * simply have fewer segments implemented; the F2619 map (Flash from 0x2100) is not handled.
		 */
		target_add_ram32(target, 0x1100U, 0x2000U);
		msp430_add_flash(target, 0x3100U, 0x0100U, 0x0100U);
		msp430_add_flash(target, 0x3200U, 0x1ce00U, 0x0200U);
	} else {
		/* Memory map of the 60KiB parts (F149, F169, F449...). Smaller parts simply have less Flash implemented. */
		target_add_ram32(target, 0x0200U, 0x0800U);
		msp430_add_flash(target, 0x1100U, 0x0100U, 0x0100U);
		msp430_add_flash(target, 0x1200U, 0xee00U, 0x0200U);
	}
	return true;
}

uint32_t msp430_tclk_test(const uint32_t milliseconds)
{
	msp430_timing_init();
	msp430_pins_claim();
	const uint32_t strobes = (MSP430_FLASH_TCLK_HZ / 1000U) * milliseconds;
	msp430_tclk_strobes(strobes);
	msp430_tdi(true);
	msp430_tclk_level = true;
	msp430_pins_release();
	return MSP430_FLASH_TCLK_HZ;
}
