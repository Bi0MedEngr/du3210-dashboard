#!/bin/sh
# SD-card entry point. The stock tc_daemon runs /mnt/extsd/tclink/tclink.sh instead
# of /usr/bin/tclink when it exists, so this runs on unmodified firmware.
# Copy to the card as /tclink/tclink.sh; the dashboard kit goes in /dash/.
D=/mnt/extsd/dash
mkdir -p $D/log
echo "$(date) tclink.sh ran (args: $*)" >> $D/log/entry.log
if mkdir /tmp/dash_ran 2>/dev/null; then
  sh $D/diag.sh > $D/log/diag.txt 2>&1
  sync
  if [ -f $D/ENABLE ]; then
    DASH_HOME=$D DASH_MODE=test sh $D/run.sh >> $D/log/run.log 2>&1 &
    exit 0
  fi
fi
exec /usr/bin/tclink "$@"
