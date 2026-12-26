/**
 * @file
 * @brief Check for existing settings before writing first-run defaults. The
 *        settings module reads the chosen file separately.
 */
#pragma once

/**
 * @brief Preserve the first readable settings file, or try creating
 *        store/settings.ini.
 * @return 1 for a readable candidate or successful default write, 0 on open
 *         or write failure. File contents are checked later.
 */
int init_store(void);
