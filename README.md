# Bowwow Portal

書桌上的賽博龐克小城。每棟建築代表一個真的在跑的服務，平常安安靜靜，**有事的居民才會出現**。

![Hermes 出錯時，小白和小龍出來通知](docs/firmware-preview/stuck.png)

第一版完成於 2026-12-26，已燒錄到實機。

- 硬體：Waveshare ESP32-S3-Touch-LCD-4.3B，800×480 觸控，16 MB Flash、8 MB PSRAM
- 螢幕只負責顯示，資料由 Mac mini 收集。只讀，不控制任何系統

## 畫面

| 一切正常 | 大家都在忙 |
|---|---|
| ![一切正常](docs/firmware-preview/idle.png) | ![大家都在忙](docs/firmware-preview/busy.png) |
| **DGX 小卡** | **備份小卡** |
| ![DGX](docs/firmware-preview/dgx.jpg) | ![備份](docs/firmware-preview/files.jpg) |

這些圖是用韌體裡同一份畫面程式在 Mac 上畫的，數字和檔名為示意。實機長這樣：

<img src="docs/portal-real.jpg" width="560" alt="放在 Mac mini 上的實機，小鹿和小狐狸正在上班">

- 點 **DGX**、**Mac mini**、**備份**（綠色玻璃槽）的建築或招牌，打開詳細資料
- 左下角「關螢幕」關背光，碰任何地方亮回來。關著時出錯也不會自動亮
- 30 分鐘沒碰鍵盤滑鼠和螢幕，會自己關背光，一動就亮回來。自動關的時候出錯會亮起來
- 出錯時街上只留小白和出事的那一位，按「知道了」收起提醒

## 待機動畫

城市自己會動，有居民在忙時也照演；出錯、打開小卡或連不上 Mac mini 時停下來。

| 動畫 | 多久一次 |
|---|---|
| Hermes 塔頂燈呼吸 | 一直 |
| 小流星 | 5～10 秒，一次 1～3 顆 |
| 流星雨 | 約 10 分鐘 |
| 時光車、大樓窗戶、廣場全息球、備份光點、霓虹招牌 | 10～30 秒輪一樣。備份正常時光點才出場 |

程式在 `main/portal_idle.c`，小圖由 `tools/make_idle_assets.py` 產生。實機約每秒 20 格。

## 居民和燈號

右上角五顆燈：沒用到不亮、使用中綠燈、出錯紅燈。

| 居民 | 負責 | 綠燈 | 紅燈 |
|---|---|---|---|
| 小白 | 總管 | | 任何一個出錯時出來叫人 |
| 小鹿 | Mac mini | 10 分鐘內動過鍵盤滑鼠，或 CPU 持續 50% 以上 | 磁碟剩不到 5%，或備份沒更新 |
| 喵喵 | DGX | GPU 使用率 10% 以上 | 連不上，或 GPU 85°C 以上 |
| 小龍 | Hermes | 排程在跑、正在回覆、終端機使用中 | 沒在執行，或排程失敗 |
| 小熊 | Codex | 剛打開、正在做事、等回覆 | |
| 小狐狸 | Claude | 剛打開、正在做事、等回覆 | |
| 小兔 | LINE | 圖已備好，還沒接上 | |

終端機程式關掉就熄燈；開著但 10 分鐘沒動靜也會熄。

**備份**：Hermes 每天 09:00 抓前一天的備份，用檔案日期判斷。10:00 後還不是昨天的日期就亮紅燈。Hermes 的「成功」只代表下載已開始，不代表檔案真的到了。

## 架構

```
DGX ──ssh──┐
Hermes ────┤
Codex ─────┼─→ Mac mini（mac/）──家裡 Wi-Fi，每 5 秒──→ 4.3 吋螢幕（main/）
Claude ────┤
備份檔 ────┘
```

- `mac/run.sh`：啟動點。用系統的 ssh 連 DGX，把結果用管線交給 Python。macOS 會擋背景 Python 連區域網路，所以不要改成由 Python 連
- `mac/portal_status.py`（只留在本機，不進 git）：整理狀態，提供 `/api/status`，要有 `~/.config/bowwow-portal/token` 的金鑰才讀得到。對話內容不會送出去
- `main/portal_ui.c`：畫面。`main/portal_net.c`：Wi-Fi（主要、備用兩組）和讀取狀態

## 使用

狀態程式由 LaunchAgent `com.bowwow.portal-status` 在登入後自動啟動，當掉會自己重開。改過 `mac/` 後重新啟動：

```bash
launchctl kickstart -k gui/$(id -u)/com.bowwow.portal-status
tail ~/Library/Logs/bowwow-portal/status.log
```

搬動或改名專案資料夾時，要一起改 `~/Library/LaunchAgents/com.bowwow.portal-status.plist` 的路徑。

韌體（ESP-IDF 5.5.2、LVGL 9）：

```bash
tools/configure.sh 主要WiFi 備用WiFi   # 自己輸入密碼，只支援 2.4 GHz
tools/make_assets.py                   # 改了圖片或介面文字才需要
tools/make_idle_assets.py              # 改了待機動畫的圖才需要
tools/build.sh                         # 只編譯，不燒錄
```

燒錄前先用 USB 序號確認是這塊螢幕，不要只看埠名：

```bash
source ~/github/esp32/esp-idf/export.sh
python -m esptool --port /dev/cu.usbmodemXXXX read_mac      # 和自己記下的序號比對
cd build && python -m esptool --chip esp32s3 -p /dev/cu.usbmodemXXXX -b 921600 write_flash @flash_args
```

## 自己寫一隻 portal_status.py

這個 repo 沒有附 `mac/portal_status.py`，因為每個人家裡的服務都不一樣。螢幕只認 JSON，自己新增一隻就能動。

下面是最簡單的範例，只用 Python 內建套件，存成 `mac/portal_status.py`：

```python
#!/usr/bin/env python3
import argparse, hmac, json, os, secrets, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

TOKEN_FILE = os.path.expanduser('~/.config/bowwow-portal/token')


def status():
    # 示範：每 10 秒換一位居民出來。換成自己的檢查，例如程式有沒有在跑、排程有沒有成功
    names = ['mac', 'dgx', 'hermes', 'codex', 'claude']
    on = names[int(time.time() / 10) % len(names)]
    out = {n: {'state': 'busy' if n == on else 'idle', 'note': '正在做事' if n == on else ''} for n in names}
    # 出錯時：out['hermes'] = {'state': 'error', 'note': '排程失敗'}
    alerts = [{'who': n, 'title': f"主人，{n} {out[n]['note']}", 'sub': '修好會自動恢復'}
              for n in names if out[n]['state'] == 'error']
    return {'epoch': int(time.time()), 'alerts': alerts, **out}


def token():
    # 第一次執行會自動產生金鑰，tools/configure.sh 會把它寫進螢幕
    if not os.path.exists(TOKEN_FILE):
        os.makedirs(os.path.dirname(TOKEN_FILE), mode=0o700, exist_ok=True)
        with open(os.open(TOKEN_FILE, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600), 'w') as f:
            f.write(secrets.token_urlsafe(24))
    return open(TOKEN_FILE).read().strip()


class Handler(BaseHTTPRequestHandler):
    def do_GET(self):
        ok = hmac.compare_digest(self.headers.get('Authorization', '').encode(), f'Bearer {TOKEN}'.encode())
        code = 401 if not ok else 200 if self.path == '/api/status' else 404
        body = json.dumps(status(), ensure_ascii=False).encode() if code == 200 else b'{}'
        self.send_response(code)
        self.send_header('Content-Type', 'application/json; charset=utf-8')
        self.send_header('Content-Length', str(len(body)))  # 螢幕需要這個長度
        self.end_headers()
        self.wfile.write(body)


a = argparse.ArgumentParser()
a.add_argument('--host', default='127.0.0.1')
a.add_argument('--port', type=int, default=8790)
a = a.parse_args()
TOKEN = token()
ThreadingHTTPServer((a.host, a.port), Handler).serve_forever()
```

先在電腦上試，看得到 JSON 就對了：

```bash
python3 mac/portal_status.py
curl -H "Authorization: Bearer $(cat ~/.config/bowwow-portal/token)" http://127.0.0.1:8790/api/status   # 另開一個終端機
```

要給螢幕讀，把電腦的區網 IP 寫進 `~/.config/bowwow-portal/host`，`mac/run.sh` 和 `tools/configure.sh` 都會讀它。再執行 `tools/configure.sh`、編譯、燒錄。

| 欄位 | 內容 |
|---|---|
| `epoch` | 現在的 Unix 時間，螢幕用它對時 |
| `mac`、`dgx`、`hermes`、`codex`、`claude` | `state` 是 `idle`（不亮）、`busy`（綠燈）或 `error`（紅燈），`note` 是一句說明 |
| `alerts` | 要跳出的通知，只顯示第一筆。`who` 是出事的那一位，`title`、`sub` 是兩行文字 |

- 小卡的 CPU、記憶體、曲線和備份清單是選填，欄位看 `main/portal_ui.c` 的 `machine_card` 和 `backup_card`
- 整包 JSON 要小於 16 KB
- 字型收了 5401 個常用字，少見的字會顯示不出來

## 不可 commit 或分享

`sdkconfig`、`sdkconfig.secrets`、`build/` 含 Wi-Fi 密碼和金鑰。

## 還沒做或沒試過

- 沒試過：備用 Wi-Fi、Mac mini 真正重開機
- 之後再說：Hermes「重跑」按鈕、Codex 和 Claude 的「允許」按鈕、LINE 通知

## 美術

城市和居民由 Muse 生成，原圖在 `docs/mockup/`；`docs/mockup/index.html` 是最早的設計稿。居民的造型來自 `../bowwow-ai-town`。中文字型為 Noto Sans CJK TC（`assets/fonts/OFL.txt`）。

## 授權

程式碼採用 [MIT License](LICENSE)，以下除外：

- `main/portal_font_*.c`：由 Noto Sans CJK TC 轉出，採用 [SIL Open Font License 1.1](assets/fonts/OFL.txt)
- `main/waveshare_rgb_lcd_port.*`：來自 Espressif／Waveshare 範例，採用 CC0 1.0
- 城市和居民的圖（`docs/` 的圖片和 `main/assets/`）：由 Muse 生成，不在 MIT 授權範圍內
