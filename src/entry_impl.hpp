// The three CLAP entry functions, implemented in plugin.cpp and exported by entry.cpp (clap-wrapper
// recompiles entry.cpp once per format).
#pragma once

bool wt_entry_init(const char* pluginPath);
void wt_entry_deinit();
const void* wt_entry_get_factory(const char* factoryId);
