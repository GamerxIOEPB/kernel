#!/bin/sh
# Replay this finding: one boot of the minimized window.
set -eu
cd /home/abhinav/Projects/kernel/tools/fuzzer
exec python3 tools/campaign.py replay --seed 0x000000005eed2026 --start 40000 --count 2000
