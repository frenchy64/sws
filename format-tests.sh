#!/usr/bin/env bash
#
# Formats in place the .cpp and .h files of the unit test directories, using
# clang-format with the style from the repository's .clang-format file.
# Vendored code is not included.
#
#   ./format-tests.sh                     format test sources
#   ./format-tests.sh --dry-run --Werror  check only, fail if any file changes
#
# Arguments are forwarded to clang-format before the file list.

set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
test_dirs=(
  "$root/tests"
  "$root/Breeder/tests"
  "$root/cfillion/tests"
  "$root/Color/tests"
)

if ! command -v clang-format >/dev/null 2>&1; then
  echo "error: clang-format not found in PATH" >&2
  exit 1
fi

files=()
while IFS= read -r -d '' file; do
  files+=("$file")
done < <(find "${test_dirs[@]}" -type f \( -name '*.cpp' -o -name '*.h' \) -print0)

clang-format -i "$@" "${files[@]}"
