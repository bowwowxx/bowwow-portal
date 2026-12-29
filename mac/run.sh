#!/bin/sh
# 啟動狀態程式。DGX 由系統的 ssh 連線，資料用管線交給 Python（macOS 會擋背景 Python 連區域網路）。
cd "$(dirname "$0")" || exit 1
while :; do
  /usr/bin/ssh -T -o BatchMode=yes -o ConnectTimeout=8 -o ServerAliveInterval=5 -o ServerAliveCountMax=2 gb10 'sh -s' < dgx_report.sh 2>/dev/null
  echo OFF || exit
  sleep 15
done | /opt/homebrew/bin/python3 -u portal_status.py --host "$(cat ~/.config/bowwow-portal/host)" "$@"
