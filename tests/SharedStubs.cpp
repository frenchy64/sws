// Stand-ins used by more than one suite. They live here, rather than in a suite's
// stub file, because sws_unit_tests links every suite into a single executable and
// a symbol defined twice would fail to link.

// Must precede the SWS headers; clang-format would move it below them.
// clang-format off
#include "stdafx.h"
// clang-format on

#include "SnM/SnM_ChunkParserPatcher.h"
#include "WDL/localize/localize.h"

int g_disable_chunk_guid_filtering = 0;

const char* __localizeFunc(const char* str, const char*, int) { return str; }
