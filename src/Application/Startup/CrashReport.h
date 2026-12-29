#pragma once

#include <string_view>

/**
 * Writes a crash report into the `crashes` folder of the user folder, and adds a line about it to the list of crashes
 * in `crashes/crashes.md`. Does nothing if there's no user folder yet.
 *
 * @param reason                        What went wrong.
 * @param trace                         Stack trace of the crash, can be empty.
 */
void writeCrashReport(std::string_view reason, std::string_view trace);
