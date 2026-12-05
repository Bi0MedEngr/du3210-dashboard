#!/bin/sh
# Dashboard supervisor.
#   installed: started at boot by /etc/tc_hook, which the stock S12app sources
#              instead of starting sdvcam. DASH_HOME=/etc/dash.
#   test:      started from the SD card by tclink.sh while the stock app runs;
#              pauses the stock app and changes nothing on the mirror's flash.
H=${DASH_HOME:-/etc/dash}
MODE=${DASH_MODE:-installed}
log() { echo "$(date +%T) run: $*"; }

. $H/dash.conf
[ -f /mnt/extsd/dash.conf ] && . /mnt/extsd/dash.conf  # settings override without reflashing
[ "$MODE" = test ] && DASH_SD=/nonexistent             # never start a firmware update from a test
export DASH_URL DASH_REFRESH DASH_ROTATE DASH_TOUCH DASH_SD

CHIP=
for c in ap6334 ap6337 rtl8733bs; do [ -d /etc/firmware/$c ] && { CHIP=$c; break; }; done
log "mode $MODE, home $H, wifi chip ${CHIP:-unknown}"

wifi_down() {
  killall wpa_supplicant hostapd udhcpc udhcpd dnsmasq 2>/dev/null
  [ -n "$CHIP" ] && /etc/firmware/sta_ctrl.sh $CHIP unload >/dev/null 2>&1
}

wifi_up() {
  wifi_down
  sleep 1
  [ -n "$CHIP" ] && /etc/firmware/sta_ctrl.sh $CHIP load
  i=0
  while [ ! -e /sys/class/net/wlan0 ] && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
  ifconfig wlan0 up
  wpa_supplicant -B -Dnl80211 -iwlan0 -c$H/wpa.conf
  udhcpc -i wlan0 -b -R -t 20 -s /usr/share/udhcpc/default.script
}

sd_loop() {  # installed mode: the stock app used to mount the card
  mkdir -p /mnt/extsd
  n=0
  while :; do
    if ! grep -q " /mnt/extsd " /proc/mounts; then
      for d in /dev/mmcblk0p1 /dev/mmcblk0; do
        [ -b $d ] && mount -t vfat -o rw,noatime $d /mnt/extsd 2>/dev/null && { log "sd mounted $d"; break; }
      done
    elif [ ! -b /dev/mmcblk0 ]; then
      umount -l /mnt/extsd && log "sd removed"
    fi
    [ -f /tmp/dash.log ] && [ $(wc -c < /tmp/dash.log) -gt 1000000 ] && tail -c 200000 /tmp/dash.log > /tmp/dash.log.1 && mv /tmp/dash.log.1 /tmp/dash.log
    # If the card has a dash/ folder, leave diagnostics and the log there for debugging.
    if [ -d /mnt/extsd/dash ]; then
      if [ ! -f /tmp/dash_diag_done ]; then
        mkdir -p /mnt/extsd/dash/log && DASH_HOME=$H sh $H/diag.sh > /mnt/extsd/dash/log/diag.txt 2>&1
        touch /tmp/dash_diag_done
      fi
      n=$((n + 1))
      [ $((n % 12)) -eq 1 ] && cp /tmp/dash.log /mnt/extsd/dash/log/dash.log 2>/dev/null && sync
    fi
    sleep 5
  done
}

stock_app() {
  log "starting the stock app: $1"
  [ -n "$SDPID" ] && kill $SDPID
  wifi_down
  exec /usr/bin/sdvcam >/dev/null 2>&1
}

if [ "$MODE" = test ]; then
  log "pausing the stock app"
  killall -STOP sdvcam 2>/dev/null
  killall tclink 2>/dev/null
else
  sd_loop &
  SDPID=$!
  sleep 3
  [ -f /mnt/extsd/stock.txt ] && stock_app "stock.txt on the SD card"
fi

wifi_up
killall adbd 2>/dev/null
sleep 1
ADB_TRANSPORT_PORT=5555 /bin/adbd >/dev/null 2>&1 &
log "adbd listening on tcp 5555"

fails=0
while :; do
  t0=$(cut -d. -f1 /proc/uptime)
  log "ip $(ifconfig wlan0 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p')"
  $H/dash
  rc=$?
  t1=$(cut -d. -f1 /proc/uptime)
  log "dash exited rc=$rc after $((t1 - t0))s"
  if [ $((t1 - t0)) -lt 60 ]; then fails=$((fails + 1)); else fails=0; fi
  if [ $fails -ge 5 ]; then
    if [ "$MODE" = test ]; then
      log "giving up; resuming the stock app"
      killall -CONT sdvcam
      exit 1
    fi
    stock_app "dash keeps exiting"
  fi
  sleep 3
done
