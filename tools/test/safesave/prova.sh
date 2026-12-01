#!/bin/sh
# Safe saving on the PC (docs/SAFE-SAVING.md): builds source/utils/safesave.c
# with the test and runs every power-cut case. No Dolphin needed, 1 second.
set -e
here=$(dirname "$0")
cc -std=gnu99 -Wall -DSAFESAVE_HOST_TEST -o /tmp/safesave-test \
	"$here/test.c" "$here/../../../source/utils/safesave.c"
/tmp/safesave-test
