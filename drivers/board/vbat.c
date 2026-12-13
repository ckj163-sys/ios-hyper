/*
 * popsicle's battery level from its voltage (boot-arg vbat=1), ported 2026-11-23 from the 16.5 kernel's hakios.buttons.c
 * (vbat=1 there), on board/spmi.h.
 *
 * The battery's fuel gauge is not this system's: Android reads it on the SoCCP (PMIC_RTR_SOCCP_APPS), and the audio DSP's
 * battery manager (adsp.c / sm8850_dsp.c battmgr) never opens its channel here. What is left to this system is the PMK8850's
 * voltage ADC ("vadc@9000", qcom,spmi-adc5-gen4: slave 0, peripheral 0x90, its interrupts this system's), and on it the
 * charger PMIC's battery sense channel (pmih010x_vbat_sns_qbg: slave 7 on the second bus = 0x27, channel 0x8f). A conversion
 * is asked for as Linux's qcom-spmi-adc5-gen3.c does (registers in qcom-adc5-gen3-common.h): WRITES, but only to that ADC's
 * request registers, and only through a channel the arbiter says is this system's. From the voltage, a charge estimated on
 * a lithium-ion curve (4.45 V full), averaged slowly, handed to iOS's power source every 10 s (hakios_battery_report(),
 * battery.c). Charging is not measured: the phone is on the USB cable for these runs, so "on a charger, charging" below
 * 100 % and "full" at 100 (as 16.5 showed it); the voltage reads somewhat high while it charges.
 * Lines on the loader log: "vbat: ...".
 */
#include <kern/clock.h>
#include <kern/thread.h>
#include <libkern/libkern.h>
#include <mach/mach_types.h>
#include <machine/machine_routines.h>
#include <pexpert/pexpert.h>
#include <sys/board/input.h>
#include <sys/systm.h>

#include "kernel.h"
#include "board.h"
#include "log.h"

HAKIOS_DEFINE_SAY(ml_get_interrupts_enabled())

#include "mmio.h"
#include "spmi.h"

#define ADC_ID                  0x090           /* slave 0, peripheral 0x90: registers 0x9000 of the PMK8850 */
#define ADC_HS                  0x45            /* handshake: 1 = ready */
#define ADC_STATUS1             0x46            /* [7] conversion fault */
#define ADC_EOC_STS             0x4a            /* [0] result slot 0 converted */
#define ADC_EOC_CLR             0x4b
#define ADC_CONV_ERR_CLR        0x4e
#define ADC_SID                 0x4f            /* then 0x50 channel/request, 0x51 timer, 0x52 digital, 0x53 averaging, 0x54 input, 0x55 settle */
#define ADC_PERPH_CH            0x50
#define ADC_DATA0               0x5c
#define ADC_CONV_REQ            0xe5

#define VBAT_SID                0x27            /* the charger PMIC: slave 7 on the second bus */
#define VBAT_CHANNEL            0x8f
#define VBAT_SECONDS            10

static struct hakios_spmi arb;
static uint32_t load_mv = 105;          /* boot-arg vbat_load_mv: the sag under load added back (see vbat_thread) */
static uint16_t adc_channel;
static vm_offset_t adc_write;

static const char *
adc_read(uint8_t reg, uint8_t *bytes, uint32_t count)
{
	const char *problem = NULL;

	for (int tries = 0; tries < 3; tries++) {
		hakios_spmi_lock();
		problem = hakios_spmi_read(hakios_spmi_observer(&arb, adc_channel), reg, bytes, count);
		hakios_spmi_unlock();
		if (problem == NULL || strcmp(problem, SPMI_SAYS_DROPPED) != 0) {
			break;
		}
	}
	return problem;
}

/* one byte to one of the ADC's request registers (no others are ever written) */
static const char *
adc_put(uint8_t reg, uint8_t value)
{
	const char *problem = NULL;

	if (!((reg >= ADC_EOC_CLR && reg <= 0x55) || reg == ADC_CONV_REQ) || reg == 0x4c || reg == 0x4d) {
		return "a register that is not to be written";
	}
	for (int tries = 0; tries < 3; tries++) {
		hakios_spmi_lock();
		problem = hakios_spmi_write(adc_write, reg, value);
		hakios_spmi_unlock();
		if (problem == NULL || strcmp(problem, SPMI_SAYS_DROPPED) != 0) {
			break;
		}
	}
	return problem;
}

static uint8_t
adc_byte(uint8_t reg)
{
	uint8_t b = 0xff;

	(void)adc_read(reg, &b, 1);
	return b;
}

static void
adc_wait_ms(unsigned ms)
{
	delay_for_interval(ms, NSEC_PER_MSEC);
}

/* One conversion of a channel of a PMIC: its raw code, or -1. */
static int
adc_convert(uint8_t sid, uint8_t channel)
{
	uint8_t c[7], code[2];
	const char *problem = NULL;
	int i;

	if (adc_byte(ADC_STATUS1) & 0x80) {
		/* a fault left by an earlier request: cleared as Linux clears one */
		(void)adc_put(ADC_CONV_ERR_CLR, 1);
		(void)adc_put(ADC_PERPH_CH, 0);
		(void)adc_put(ADC_CONV_REQ, 1);
	}
	for (i = 0; i < 150 && !(adc_byte(ADC_HS) == 1 && adc_byte(ADC_CONV_REQ) == 0); i++) {
		delay_for_interval(100, NSEC_PER_USEC);
	}
	if (i == 150) {
		say("vbat: the ADC is not ready (handshake %#x)\n", adc_byte(ADC_HS));
		return -1;
	}
	if ((problem = adc_read(ADC_SID, c, 7)) != NULL) {
		say("vbat: ADC setup: %s\n", problem);
		return -1;
	}
	c[0] = sid;                                     /* which PMIC, and on which bus */
	c[1] = 0x80;                                    /* a conversion request, on result slot 0 */
	c[2] = 1;                                       /* at once */
	c[3] = (uint8_t)((c[3] & ~0x3c) | 2 << 4 | 2 << 2);     /* absolute calibration, decimation 1360 */
	c[4] = 0x80;                                    /* averaging on, one sample */
	c[5] = channel;
	c[6] = 0;                                       /* settling 15 us */
	for (i = 0; i < 7 && problem == NULL; i++) {
		problem = adc_put((uint8_t)(ADC_SID + i), c[i]);
	}
	if (problem != NULL || (problem = adc_put(ADC_CONV_REQ, 1)) != NULL) {
		say("vbat: ADC request: %s\n", problem);
		return -1;
	}
	for (i = 0; i < 500 && !(adc_byte(ADC_EOC_STS) & 1); i++) {
		if (adc_byte(ADC_STATUS1) & 0x80) {
			say("vbat: ADC conversion fault (status %#x)\n", adc_byte(ADC_STATUS1));
			break;
		}
		adc_wait_ms(1);
	}
	problem = adc_read(ADC_DATA0, code, 2);
	/* the end of conversion cleared, as Linux does: the clear, then a request that only says "clear" */
	(void)adc_put(ADC_EOC_CLR, 1);
	(void)adc_put(ADC_PERPH_CH, 0);
	(void)adc_put(ADC_CONV_REQ, 1);
	if (i >= 500 || problem != NULL) {
		say("vbat: ADC channel %#x/%#x: no result (%s)\n", sid, channel, problem ? problem : "timed out or a fault");
		return -1;
	}
	return code[0] | code[1] << 8;
}

/* a code of a channel with the 1/3 divider (battery, system supply) in microvolts: 1.875 V full scale at 0x70e4 */
static int
adc_microvolts_div3(int code)
{
	return code < 0 || code > 0x7fff ? -1 : (int)((int64_t)code * 1875000 * 3 / 0x70e4);
}

/* charge from voltage: a lithium-ion polymer cell of 4.45 V full (the device tree's max_vbat 4455 mV) */
static int
battery_percent(int mv)
{
	static const int16_t curve[][2] = {
		{ 4400, 100 }, { 4330, 95 }, { 4260, 90 }, { 4190, 85 }, { 4120, 80 }, { 4060, 75 }, { 4000, 70 },
		{ 3950, 65 }, { 3900, 60 }, { 3860, 55 }, { 3820, 50 }, { 3795, 45 }, { 3775, 40 }, { 3755, 35 },
		{ 3735, 30 }, { 3715, 25 }, { 3695, 20 }, { 3665, 15 }, { 3625, 10 }, { 3575, 5 }, { 3400, 0 },
	};

	if (mv >= curve[0][0]) {
		return 100;
	}
	for (unsigned i = 1; i < sizeof(curve) / sizeof(curve[0]); i++) {
		if (mv >= curve[i][0]) {
			return curve[i][1] + (curve[i - 1][1] - curve[i][1]) * (mv - curve[i][0]) / (curve[i - 1][0] - curve[i][0]);
		}
	}
	return 0;
}

static void
vbat_thread(__unused void *parameter, __unused wait_result_t result)
{
	int smoothed = -1;
	uint8_t is[2] = { 0, 0 };

	if (adc_read(0x04, is, 2) == NULL) {
		say("vbat: %s: type %#x, subtype %#x; handshake %#x, status %#x\n", "the PMK8850's voltage ADC", is[0], is[1],
		    adc_byte(ADC_HS), adc_byte(ADC_STATUS1));
	}
	for (unsigned tick = 0;; tick++) {
		int code = adc_convert(VBAT_SID, VBAT_CHANNEL), uv = adc_microvolts_div3(code);

		if (uv > 2500000 && uv < 4700000) {
			struct hakios_battery_state s;

			/* a slow average: the voltage dips with each burst of work */
			smoothed = smoothed < 0 ? uv : (smoothed * 7 + uv) / 8;
			memset(&s, 0, sizeof(s));
			s.size = sizeof(s);
			/* (11-23) the curve is the cell's resting voltage; under iOS 27's load it reads lower: 3622 mV here when HyperOS's
			 * fuel gauge said 28 % (= 3727 mV on the curve) -> vbat_load_mv (default 105) added before the curve */
			s.percent_hundredths = battery_percent(smoothed / 1000 + (int)load_mv) * 100;
			s.voltage_uv = smoothed;
			s.temperature_hundredths = 2500;        /* not measured here */
			s.present = 1;
			s.external = 1;                         /* these runs need the USB cable */
			s.status = s.percent_hundredths >= 10000 ? 4 : 1;      /* (POWER_SUPPLY_STATUS_*: 1 charging, 4 full) */
			hakios_battery_report(&s);
			if (tick < 3 || tick % 30 == 0) {
				/* (and the charger's input current channel, pmih010x_iin 0x17, and the system supply, PMK8850 0x8e: on 16.5,
				 * charging from the computer, iin read codes 0xc00-0x1500 at 4389 mV -- whether charge goes in at all) */
				int iin = adc_convert(VBAT_SID, 0x17), vph = adc_convert(1, 0x8e);

				say("vbat: %d mV now (code %#x), %d mV smoothed: %d %%; charger input code %#x, system supply %d mV\n",
				    uv / 1000, code, smoothed / 1000, s.percent_hundredths / 100, iin, adc_microvolts_div3(vph) / 1000);
			}
		} else if (tick < 3 || tick % 30 == 0) {
			say("vbat: no usable reading (code %d, %d uV)\n", code, uv);
		}
		delay_for_interval(VBAT_SECONDS, NSEC_PER_SEC);
	}
}

void
hakios_vbat_init(void)
{
	uint32_t wanted = 0;
	thread_t thread;
	bool found = false;

	if (!PE_parse_boot_argn("vbat", &wanted, sizeof(wanted)) || wanted == 0) {
		return;
	}
	PE_parse_boot_argn("vbat_load_mv", &load_mv, sizeof(load_mv));
	load_mv = load_mv > 400 ? 400 : load_mv;
	if (hakios_board()->spmi.core == 0 || hakios_board()->spmi.channels == 0) {
		say("vbat: disabled: the SoC file's spmi { } does not say where the arbiter is\n");
		return;
	}
	if (!hakios_spmi_map(&arb) || arb.version >> 28 != 8) {
		/* (the ADC's addresses and the request layout are popsicle's: PMK8850 on an arbiter of version 8) */
		say("vbat: disabled: PMIC arbiter version %#x, not 8\n", arb.version);
		return;
	}
	for (uint32_t n = 0; n < arb.channels; n++) {
		uint32_t map = hakios_spmi_channel_map(&arb, n);

		if (map != 0 && SPMI_ID_OF(map) == ADC_ID) {
			uint32_t owner = hakios_spmi_channel_owner(&arb, n);

			say("vbat: channel %u is the PMK8850's voltage ADC; written by system %u%s\n", n, owner,
			    owner == arb.system ? ", which is us" : "");
			if (owner == arb.system) {
				adc_channel = (uint16_t)n;
				found = true;
			}
		}
	}
	if (!found) {
		say("vbat: the voltage ADC is not this system's to ask: no battery level\n");
		return;
	}
	adc_write = hakios_spmi_map_write(&arb, adc_channel);
	if (adc_write == 0) {
		say("vbat: the ADC's write channel cannot be mapped\n");
		return;
	}
	if (kernel_thread_start(vbat_thread, NULL, &thread) == KERN_SUCCESS) {
		thread_deallocate(thread);
	}
}
