#!/bin/bash
# 由主人自己執行：configure.sh 主要WiFi [備用WiFi]，只會問密碼。
# 連同 Mac mini 的金鑰寫進不會進 git 的 sdkconfig.secrets。
set -euo pipefail
cd "$(dirname "$0")/.."
[ $# -ge 1 ] || { echo '用法：configure.sh 主要WiFi [備用WiFi]'; exit 1; }
esc() { printf '%s' "$1" | sed 's/[\\"]/\\&/g'; }
ask() { read -rsp "$1 的密碼（不會顯示）：" REPLY; echo; [ ${#REPLY} -ge 8 ] || { echo '密碼至少 8 個字，沒有存檔。'; exit 1; }; }
ask "$1"; p1=$REPLY; p2=
[ $# -lt 2 ] || { ask "$2"; p2=$REPLY; }
umask 077
cat > sdkconfig.secrets <<EOF
CONFIG_PORTAL_WIFI_SSID="$(esc "$1")"
CONFIG_PORTAL_WIFI_PASSWORD="$(esc "$p1")"
CONFIG_PORTAL_WIFI2_SSID="$(esc "${2:-}")"
CONFIG_PORTAL_WIFI2_PASSWORD="$(esc "$p2")"
CONFIG_PORTAL_TOKEN="$(esc "$(cat ~/.config/bowwow-portal/token)")"
CONFIG_PORTAL_URL="http://$(cat ~/.config/bowwow-portal/host):8790/api/status"
EOF
rm -f sdkconfig
echo '設定好了。'
