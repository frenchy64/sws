#pragma once

// Counts of __localizeDialog() calls since the last ResetLocalizedDialogs().
// Mode 0 creates a modeless window, mode 1 runs a modal DialogBox.
void ResetLocalizedDialogs();
int LocalizedDialogCount(int mode);
