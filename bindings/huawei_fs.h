#pragma once
#include "LittleFS.h"
#include <cstdint>

#define FS_SAVE_DEBOUNCE_MS 5000U

bool settings_committed;
bool filesystem_corrupted;

void fs_save_settings(struct settings *self)
{
	printf("saving...\n");
	File f = LittleFS.open("/settings.bin", "w");

	if (!f) {
		printf("failed opening '/settings.bin' for write\n");
		return;
	}

	f.write((uint8_t *)self, sizeof(struct settings));
	f.close();
}

void fs_load_settings(struct settings *self)
{
	/** First run. */
	if (!LittleFS.exists("/settings.bin"))
		fs_save_settings(self);

	printf("loading...\n");
	File f = LittleFS.open("/settings.bin", "r");
	if (!f) {
		printf("failed opening '/settings.bin' for read\n");
		return;
	}

	f.read((uint8_t *)self, sizeof(struct settings));

	f.close();
}

void fs_commit_settings(struct settings *self) { settings_committed = true; }

bool fs_is_corrupted(struct settings *self) { return filesystem_corrupted; }

void fs_init(struct settings *self)
{
	settings_committed   = false;
	filesystem_corrupted = false;

	if (!LittleFS.begin(true)) {
		printf("failed to mount filesystem (corrupted)\n");
		filesystem_corrupted = true;
	}

	fs_load_settings(self);
}

void fs_update(struct settings *self, uint32_t delta_time_ms)
{
	static uint32_t save_timer_ms = 0U;

	if (filesystem_corrupted) {
		printf("failed to update filesystem (corrupted)\n");
		return;
	}

	if (settings_committed) {
		save_timer_ms += delta_time_ms;
	}

	if (save_timer_ms >= FS_SAVE_DEBOUNCE_MS) {
		save_timer_ms = 0U;
		fs_save_settings(self);
		settings_committed = false;
	}
}
