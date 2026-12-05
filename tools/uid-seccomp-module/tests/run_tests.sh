#!/usr/bin/env sh
set -eu

HERE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
MODULE=$(dirname "$HERE")
BUILD=$(mktemp -d)
trap 'rm -rf "$BUILD"' EXIT

python3 "$HERE/test_version.py"
python3 "$HERE/test_release_tag.py"
"${CXX:-c++}" -std=c++17 -O1 -Wall -Wextra -Werror -I"$MODULE" \
    "$HERE/hma_policy_test.cpp" -o "$BUILD/hma_policy_test"
"$BUILD/hma_policy_test"
echo "HMA policy tests passed"
"${CXX:-c++}" -std=c++17 -O1 -Wall -Wextra -Werror -pthread -I"$MODULE" \
    "$MODULE/hma_watch.cpp" "$HERE/hma_watch_test.cpp" -o "$BUILD/hma_watch_test"
python3 "$HERE/test_watch.py" "$BUILD/hma_watch_test"
