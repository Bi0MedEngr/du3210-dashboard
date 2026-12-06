#!/bin/sh
# Install the DU3210 launch pad helper on this Mac: copies it to Application Support,
# creates ~/.config/du3210-launchpad/ (buttons.json: the shared file or the example; the
# dashboard key), and starts it at login with a LaunchAgent. Run again to update.
#   ./install.sh [path-to-dash_key-file]
set -e
cd "$(dirname "$0")"
APP="$HOME/Library/Application Support/du3210-launchpad"
CFG="$HOME/.config/du3210-launchpad"
PLIST="$HOME/Library/LaunchAgents/com.du3210.launchpad.plist"
PY=$(command -v python3 || true)
[ -n "$PY" ] || { echo "python3 not found (install the Xcode command line tools: xcode-select --install)"; exit 1; }
mkdir -p "$APP" "$CFG"
cp launchpad.py "$APP/"
# A shared button file next to the repo (du3210/launchpad-config/buttons.json, e.g. in Dropbox)
# is linked, so every Mac uses the same buttons; its "host" says which Mac runs the pad.
SHARED="$(cd ../.. && pwd)/launchpad-config/buttons.json"
if [ -f "$SHARED" ]; then
  ln -sf "$SHARED" "$CFG/buttons.json"; echo "using the shared $SHARED"
elif [ ! -f "$CFG/buttons.json" ]; then
  cp buttons.example.json "$CFG/buttons.json"; echo "created $CFG/buttons.json (edit it)"
fi
if [ -n "$1" ]; then cp "$1" "$CFG/dash_key"; fi
if [ ! -s "$CFG/dash_key" ]; then
  printf "Dashboard key (input hidden): "; stty -echo; read -r k; stty echo; echo
  printf '%s\n' "$k" > "$CFG/dash_key"
fi
chmod 600 "$CFG/dash_key"
cat > "$PLIST" <<P
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>Label</key><string>com.du3210.launchpad</string>
  <key>ProgramArguments</key><array><string>$PY</string><string>$APP/launchpad.py</string></array>
  <key>RunAtLoad</key><true/>
  <key>KeepAlive</key><true/>
  <key>StandardOutPath</key><string>$APP/launchpad.log</string>
  <key>StandardErrorPath</key><string>$APP/launchpad.log</string>
</dict></plist>
P
launchctl bootout "gui/$(id -u)/com.du3210.launchpad" 2>/dev/null || true
launchctl bootstrap "gui/$(id -u)" "$PLIST"
echo "running; log: $APP/launchpad.log"
