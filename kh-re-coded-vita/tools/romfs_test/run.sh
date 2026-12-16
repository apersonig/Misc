#!/bin/sh
set -eu
cd "$(dirname "$0")/../.."
mkdir -p build/romfs_test
cc -std=gnu11 -O2 -Wall -Wextra -Iplatform -Iplatform/core tools/romfs_test/test.c \
    platform/nitro/romfs.c -o build/romfs_test/test
build/romfs_test/test
