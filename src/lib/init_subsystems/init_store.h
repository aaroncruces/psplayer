#pragma once

/*
 * Ensures the runtime store folder and default settings file exist.
 *
 * Call this before initSettingsState(). It preserves an existing settings file
 * and only writes defaults when no visible settings file can be found.
 */
int init_store(void);
