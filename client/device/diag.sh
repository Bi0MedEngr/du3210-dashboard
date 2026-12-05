#!/bin/sh
# One-shot device facts for the dashboard port. Output goes to the SD card.
D=${DASH_HOME:-/mnt/extsd/dash}
s() { echo; echo "=== $*"; sh -c "$*" 2>&1; }
s date
s uname -a
s cat /proc/cmdline
s cat /etc/img_config.cfg
s /bin/misc_rw -rs
s cat /proc/mounts
s df
s ls -la /etc/firmware /dev/fb* /dev/input
s cat /proc/bus/input/devices
s 'for f in /sys/class/graphics/fb0/*; do [ -f $f ] && echo "$f: $(sed -n 1,3p $f 2>/dev/null)"; done'
s $D/dash --info
s ifconfig -a
s cat /etc/resolv.conf
s ps
s lsmod
s ls -la /data /tmp/data /overlay /etc/dash 2>/dev/null
s 'ls /sys/class/backlight/ && cat /sys/class/backlight/*/brightness'
s 'dmesg | tail -150'
