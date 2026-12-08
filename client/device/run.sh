#!/bin/sh
# Dashboard supervisor.
#   installed: started at boot by /etc/tc_hook, which the stock S12app sources
#              instead of starting sdvcam. DASH_HOME=/etc/dash.
#   test:      started from the SD card by tclink.sh while the stock app runs;
#              pauses the stock app and changes nothing on the mirror's flash.
#
# SD card hooks (installed mode, read after the card is mounted):
#   /stock.txt        run the stock app instead of the dashboard
#   /dash.conf        shell settings that override /etc/dash/dash.conf
#   /dash/bin/dash    run this client binary instead of /etc/dash/dash
#   /dash/wpa.conf    more Wi-Fi networks (wpa_supplicant blocks), added to the built-in ones
#   /dash/wpa_saved.conf  copy of the networks joined on the Wi-Fi screen (restored after a reflash)
#   /dash/log/        diag.txt, net.txt and a copy of the log are written here
H=${DASH_HOME:-/etc/dash}
MODE=${DASH_MODE:-installed}
SD=/mnt/extsd
log() { echo "$(date +%T) run: $*"; }

CHIP=
for c in ap6334 ap6337 rtl8733bs; do [ -d /etc/firmware/$c ] && { CHIP=$c; break; }; done
log "mode $MODE, home $H, wifi chip ${CHIP:-unknown}"

wifi_down() {
  killall wpa_supplicant hostapd udhcpc udhcpd dnsmasq 2>/dev/null
  [ -n "$CHIP" ] && /etc/firmware/sta_ctrl.sh $CHIP unload >/dev/null 2>&1
}

# The network list: built in (home, work), then the ones joined on the mirror's Wi-Fi
# screen (/etc/dash/wpa_saved.conf, written by the client), then any on the SD card.
# (Named wifi_start so an old SD dash.conf that redefines wifi_up has no effect.)
SAVED=/etc/dash/wpa_saved.conf
wpa_list() {
  if [ ! -f $SAVED ] && [ -f $SD/dash/wpa_saved.conf ]; then
    cp $SD/dash/wpa_saved.conf $SAVED && chmod 600 $SAVED && log "wifi: saved networks restored from the SD card"
  fi
  cat $H/wpa.conf > /tmp/wpa.conf
  [ -f $SAVED ] && cat $SAVED >> /tmp/wpa.conf
  if [ -f $SD/dash/wpa.conf ]; then
    grep -v -e '^ctrl_interface' -e '^update_config' $SD/dash/wpa.conf >> /tmp/wpa.conf && log "wifi: adding the SD card's dash/wpa.conf"
  fi
  chmod 600 /tmp/wpa.conf
  log "wifi: $(grep -c 'network={' /tmp/wpa.conf) networks"
}

wifi_start() {
  wifi_down
  wpa_list
  sleep 1
  [ -n "$CHIP" ] && /etc/firmware/sta_ctrl.sh $CHIP load
  i=0
  while [ ! -e /sys/class/net/wlan0 ] && [ $i -lt 20 ]; do sleep 1; i=$((i + 1)); done
  ifconfig wlan0 up
  wpa_supplicant -B -Dnl80211 -iwlan0 -c/tmp/wpa.conf
  udhcpc -i wlan0 -b -R -t 20 -s /usr/share/udhcpc/default.script
}

wlan_ip() { ifconfig wlan0 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p'; }

sd_mount() {
  mkdir -p $SD
  if ! grep -q " $SD " /proc/mounts; then
    for d in /dev/mmcblk0p1 /dev/mmcblk0; do
      [ -b $d ] && mount -t vfat -o rw,noatime $d $SD 2>/dev/null && { log "sd mounted $d"; return 0; }
    done
    return 1
  elif [ ! -b /dev/mmcblk0 ]; then
    umount -l $SD && log "sd removed"
    return 1
  fi
  return 0
}

sd_loop() {  # installed mode: the stock app used to mount the card
  n=0
  while :; do
    sd_mount
    [ -f /tmp/dash.log ] && [ $(wc -c < /tmp/dash.log) -gt 1000000 ] && tail -c 200000 /tmp/dash.log > /tmp/dash.log.1 && mv /tmp/dash.log.1 /tmp/dash.log
    if [ -d $SD/dash ]; then
      mkdir -p $SD/dash/log
      if [ ! -f /tmp/dash_diag_done ]; then
        DASH_HOME=$H sh $H/diag.sh > $SD/dash/log/diag.txt 2>&1
        touch /tmp/dash_diag_done
      fi
      if [ ! -f /tmp/dash_net_done ] && [ -n "$(wlan_ip)" ]; then
        { date; ifconfig wlan0; route -n; cat /etc/resolv.conf; ps; netstat -ltn 2>&1; } > $SD/dash/log/net.txt 2>&1
        touch /tmp/dash_net_done
      fi
      n=$((n + 1))
      [ $((n % 6)) -eq 1 ] && cp /tmp/dash.log $SD/dash/log/dash.log 2>/dev/null && sync
    fi
    sleep 5
  done
}

stock_app() {
  log "starting the stock app: $1"
  [ -n "$SDPID" ] && kill $SDPID
  wifi_down
  sync
  umount $SD 2>/dev/null  # the stock app mounts the card itself
  exec /usr/bin/sdvcam >/dev/null 2>&1
}

. $H/dash.conf
if [ "$MODE" = test ]; then
  log "pausing the stock app"
  killall -STOP sdvcam 2>/dev/null
  killall tclink 2>/dev/null
else
  i=0
  until sd_mount || [ $i -ge 3 ]; do sleep 1; i=$((i + 1)); done
  [ -f $SD/stock.txt ] && stock_app "stock.txt on the SD card"
  [ -f $SD/dash.conf ] && . $SD/dash.conf && log "using $SD/dash.conf"
  sd_loop &
  SDPID=$!
fi
[ "$MODE" = test ] && DASH_SD=/nonexistent  # never start a firmware update from a test
export DASH_URL DASH_REFRESH DASH_ROTATE DASH_TOUCH DASH_SD DASH_PRESENT DASH_KEY

wifi_start
ADB_TRANSPORT_PORT=5555 /bin/adbd >/dev/null 2>&1 &
log "adbd started (tcp 5555)"

fails=0
while :; do
  BIN=$H/dash
  [ "$MODE" = installed ] && [ -f $SD/dash/bin/dash ] && cp $SD/dash/bin/dash /tmp/dash.sd && chmod 755 /tmp/dash.sd && BIN=/tmp/dash.sd
  t0=$(cut -d. -f1 /proc/uptime)
  log "starting $BIN, ip $(wlan_ip)"
  $BIN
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
    if [ "$BIN" != "$H/dash" ]; then
      log "the SD card binary keeps exiting; ignoring it"
      mv $SD/dash/bin/dash $SD/dash/bin/dash.failed 2>/dev/null
      fails=0
      continue
    fi
    stock_app "dash keeps exiting"
  fi
  sleep 3
done
