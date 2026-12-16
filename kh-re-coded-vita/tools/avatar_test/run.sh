#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/avatar_test
cc -std=gnu11 -O2 -Wall -Wextra -Iplatform/hw tools/avatar_test/test.c \
    platform/hw/avatar_local.c -o build/avatar_test/test
build/avatar_test/test
