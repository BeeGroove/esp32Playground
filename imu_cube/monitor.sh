#!/usr/bin/env bash
set -euo pipefail
source /mnt/Dev2/esp/esp-idf/export.sh
cd "$(dirname "$0")"
exec idf.py -p "${1:-/dev/ttyACM0}" monitor
