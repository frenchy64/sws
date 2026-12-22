#pragma once

#include <map>
#include <string>

// Config vars served to get_config_var() by test fixtures, keyed by name.
using ConfigVarMap = std::map<std::string, int>;

inline void SetConfigVar(ConfigVarMap& vars, const std::string& name,
                         int value) {
  vars[name] = value;
}

// Enables envelope locking (bit 14) with every element lock bit set, so
// IsLocked() reports true for any element type.
inline void SetEnvelopesLocked(ConfigVarMap& vars, bool locked) {
  SetConfigVar(vars, "projsellock", locked ? (1 << 14) | 0x3FFF : 0);
}

// Counts of SWELL dialog calls since the last ResetLocalizedDialogs(), while
// InstallFakeSwellDialogs() is active. Mode 0 creates a modeless window, mode 1
// runs a modal DialogBox.
void ResetLocalizedDialogs();
int LocalizedDialogCount(int mode);
void InstallFakeSwellDialogs();
void UninstallFakeSwellDialogs();
