#include "psu_box_ui.h"
#include "twai_dri.h"
#include <cstdint>
#include <stdint.h>

struct psu_box_ui ui;

#define HUAPSU_CONTACTOR_PIN 25
#define HUAPSU_MAX_VOLTAGE_DEVIATION_V 5

/******************************************************************************
 * SETTINGS
 *****************************************************************************/
struct settings {
	float set_voltage_V;
	float set_current_A;
	bool  charging_enabled;
} settings;

#include "huawei_fs.h"

/******************************************************************************
 * PSU
 *****************************************************************************/
char psu_dev_info_str[0xFF];
bool psu_dev_info_conn_established = false;

#include "delta_time.h"

/* #define HUAPSU_LOG(a) printf a */ /* DEBUG ONLY */
#include "huawei_psu.h"

static void huapsu_print_all(struct huapsu *self)
{
	uint8_t iter;

	for (iter = 0; iter < HUAPSU_MAX_ENTRIES; iter++) {
		struct huapsu_val_entry entry;

		if (!huapsu_get_param_entry(self, iter, &entry) ||
		    !entry.initialized) {
			continue;
		}

		printf("%30s: %f %s\n", entry.meta.name,
		       (float)entry.value / (float)entry.bits_per_unit,
		       entry.meta.unit);
	}

	printf("\n");

	for (iter = 0; iter < HUAPSU_MAX_ENTRIES; iter++) {
		struct huapsu_val_entry entry;

		if (!huapsu_get_data_value(self, iter, &entry) ||
		    !entry.initialized) {
			continue;
		}

		printf("%30s: %f %s\n", entry.meta.name,
		       (float)entry.value / (float)entry.bits_per_unit,
		       entry.meta.unit);
	}

	printf("\n\n");
}

#define CHARGE_COUNTER_IMPL
#include "charge_counter.h"

struct delta_time dt;
struct huapsu	  huapsu_dri;

/* Charge counter (coloumb counter) watt/hours */
struct chgc	   chgc;
struct chgc_config chgc_cfg;

void setup_psuBOX()
{
	Serial.begin(921600);

	pinMode(HUAPSU_CONTACTOR_PIN, OUTPUT);
	digitalWrite(HUAPSU_CONTACTOR_PIN, LOW);

	esp32_twai_init(&twai_bus_0, 125u);
	// esp32_twai_init(&twai_bus_1);

	delta_time_init(&dt);
	huapsu_init(&huapsu_dri, HUAPSU_HW_VARIANT_R33640G1);

	psu_dev_info_str[0] = '\0';

	/* Charger counter config */
	chgc_init(&chgc);

	chgc_cfg.max_energy_wh	    = 99999;
	chgc_cfg.update_interval_ms = 100u;
	chgc_cfg.multiplier_V	    = 10u;
	chgc_cfg.multiplier_A	    = 10u;
	chgc_cfg.report_timeout_ms  = 500u;

	chgc_set_config(&chgc, chgc_cfg);
}

void loop_psuBOX(uint32_t delta_time_ms)
{
	uint8_t iter;

	huapsu_val_entry voltage;
	huapsu_val_entry current;

	struct huapsu_frame frame;

	static uint32_t log_all_timer_ms = 0U;

	esp32_twai_update();

	/* Bounded loop to prevent deadlock */
	for (iter = 0U; iter < 10U; iter++) {
		if (huapsu_pop_tx_frame(&huapsu_dri, &frame)) {
			esp32_twai_send_frame(
			    0, (struct esp32_twai_frame *)&frame, true);
		}
	}

	/** We can only receive one message at a time */
	if (esp32_twai_recv_frame(0, (struct esp32_twai_frame *)&frame)) {
		huapsu_push_rx_frame(&huapsu_dri, &frame);
	}

	/* Bounded loop to prevent deadlock */
	for (iter = 0U; iter < 10U; iter++) {
		uint8_t event;

		event = huapsu_step(&huapsu_dri);
		if (event == HUAPSU_EVENT_REQ_TIME) {
			huapsu_update_timers(&huapsu_dri, delta_time_ms);
		} else if (event == HUAPSU_EVENT_ONLINE) {
			snprintf(psu_dev_info_str, 0xFF, "STATUS: OK");
		} else if (event == HUAPSU_EVENT_OFFLINE) {
			snprintf(psu_dev_info_str, 0xFF, "OFFLINE");
		}

		if (huapsu_yield(&huapsu_dri)) {
			break;
		}
	}

	if (huapsu_dri.online &&
	    huapsu_get_data_value(&huapsu_dri, HUAPSU_DATA_ID_OUT_VOLTAGE_V,
				  &voltage) &&
	    huapsu_get_data_value(&huapsu_dri, HUAPSU_DATA_ID_OUT_CURRENT0_A,
				  &current)) {
		chgc_set_voltage_V(&chgc, voltage.value / 102.4f);
		chgc_set_current_A(&chgc, current.value / 102.4f);
		chgc_update(&chgc, delta_time_ms);
	}

	/** Log some info every 5 sec. */
	log_all_timer_ms += delta_time_ms;

	if (log_all_timer_ms >= 5000U) {
		log_all_timer_ms = 0U;
		huapsu_print_all(&huapsu_dri);
	}
}

bool psu_deviation(float set_voltage, float present_voltage)
{
	float diff = set_voltage - present_voltage;

	if (isnan(diff)) {
		return true;
	}

	return (fabsf(diff) >= HUAPSU_MAX_VOLTAGE_DEVIATION_V);
}

/******************************************************************************
 * DISPLAY
 *****************************************************************************/
#include "lvgl_dri.h"

void setup()
{
	fs_init(&settings);

	lvgl_dri_setup();
	psu_box_ui_init(&ui);

	/* Restore settings from flash */
	ui.set_voltage_V    = settings.set_voltage_V;
	ui.set_current_A    = settings.set_current_A;
	ui.charging_enabled = settings.charging_enabled;

	if (ui.charging_enabled) {
		ui.arm_state = PSU_BOX_UI_STATE_ENABLED;
	}

	ui.min_voltage_V = 300;
	ui.max_voltage_V = 400;
	ui.min_current_A = 0;
	ui.max_current_A = 40;
	psu_box_ui_update(&ui);

	setup_psuBOX();
	strcpy(psu_dev_info_str, "Device info is not available");
}

void loop(void)
{
	static uint32_t ui_update_timer = 0U;
	uint32_t	delta_time_ms	= delta_time_update_ms(&dt, millis());

	huapsu_val_entry voltage;
	huapsu_val_entry current;

	float current_limit = 0.0F;
	if (ui.charging_enabled) {
		current_limit =
		    (ui.set_current_A / ui.max_current_A) * 1024.0F;
	} else {
		/** Provide 1A while stopped */
		current_limit = (1.0F / ui.max_current_A) * 1024.0F;
	}

	if (huapsu_dri.online &&
	    huapsu_get_data_value(&huapsu_dri, HUAPSU_DATA_ID_OUT_VOLTAGE_V,
				  &voltage) &&
	    huapsu_get_data_value(&huapsu_dri, HUAPSU_DATA_ID_OUT_CURRENT0_A,
				  &current)) {
		ui.out_voltage_V = voltage.value / 1024.0;
		ui.out_current_A = current.value / 1024.0;
		ui.total_wh	 = chgc_get_energy_wh(&chgc);
	} else {
		ui.out_voltage_V = 0;
		ui.out_current_A = 0;
	}

	ui_update_timer += delta_time_ms;

	if (ui_update_timer >= 250U) {
		ui_update_timer = 0u;

		psu_box_ui_stats_update(&ui);
		psu_box_ui_info_update(&ui, psu_dev_info_str);

		lvgl_dri_update();
		fs_update(&settings, 250U);

		if (huapsu_dri.online && settings.charging_enabled &&
		    !psu_deviation(ui.set_voltage_V, ui.out_voltage_V)) {
			digitalWrite(HUAPSU_CONTACTOR_PIN, HIGH);
		} else {
			digitalWrite(HUAPSU_CONTACTOR_PIN, LOW);
		}
	}

	if (huapsu_set_param_value(&huapsu_dri,
				   HUAPSU_PARAM_ID_ONLINE_OUTPUT_VOLTAGE_V,
				   ui.set_voltage_V * 1024.0f)) {
		settings.set_voltage_V = ui.set_voltage_V;
		fs_commit_settings(&settings);
	}
	huapsu_set_param_value(&huapsu_dri,
			       HUAPSU_PARAM_ID_OFFLINE_OUTPUT_VOLTAGE_V,
			       ui.set_voltage_V * 1024.0f);
	huapsu_set_param_value(&huapsu_dri,
			       HUAPSU_PARAM_ID_OVERVOLTAGE_PROTECTION_V,
			       ui.max_voltage_V * 1024);

	if (huapsu_set_param_value(&huapsu_dri,
				   HUAPSU_PARAM_ID_ONLINE_CURRENT_LIMIT_RATIO,
				   current_limit)) {
		settings.charging_enabled = ui.charging_enabled;
		settings.set_current_A	  = ui.set_current_A;
		fs_commit_settings(&settings);
	}
	huapsu_set_param_value(&huapsu_dri,
			       HUAPSU_PARAM_ID_OFFLINE_CURRENT_LIMIT_RATIO,
			       current_limit);

	loop_psuBOX(delta_time_ms);
}
