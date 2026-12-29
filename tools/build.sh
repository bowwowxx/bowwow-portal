#!/bin/bash
# 只編譯，不燒錄。
set -euo pipefail
cd "$(dirname "$0")/.."
source ~/github/esp32/esp-idf/export.sh >/dev/null
defaults=sdkconfig.defaults; [ -f sdkconfig.secrets ] && defaults="$defaults;sdkconfig.secrets"
umask 077
idf.py -DSDKCONFIG_DEFAULTS="$defaults" reconfigure build
