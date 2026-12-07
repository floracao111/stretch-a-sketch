#!/usr/bin/env bash
# Run this on the laptop while it is joined to the Brick Pro's hotspot (no internet then).
# It finds the device, tries SSH, and saves what it learns to out/device-probe.txt.
# Everything it runs on the device only reads information; it changes nothing.
#   scripts/probe-device.sh            use the Wi-Fi router address (the device, on its own hotspot)
#   scripts/probe-device.sh 192.168.x.y   use a specific address
set -uo pipefail

cd "$(dirname "$0")/.."
mkdir -p out
OUT="out/device-probe.txt"
IFACE="${IFACE:-en0}"
{
  echo "probe run: $(date)"
  echo "Wi-Fi network: $(networksetup -getairportnetwork "$IFACE" 2>&1)"
  echo "this laptop:   $(ipconfig getifaddr "$IFACE" 2>&1)"
  GW="${1:-$(ipconfig getoption "$IFACE" router 2>/dev/null)}"
  echo "device guess:  ${GW:-none found}"
  echo
} | tee "$OUT"

GW="${1:-$(ipconfig getoption "$IFACE" router 2>/dev/null)}"
if [ -z "$GW" ]; then
  echo "No router address found. Check the laptop is joined to the handheld's hotspot, then run this again." | tee -a "$OUT"
  exit 0
fi

if ! nc -z -G 4 "$GW" 22 2>/dev/null; then
  {
    echo "Nothing answered on port 22 at $GW, so SSH is not reachable there."
    echo "Check on the handheld: Settings > Developer > Enable SSH is on, and the hotspot is on."
    echo "Other devices this laptop can see right now:"
    arp -a | grep -v incomplete
  } | tee -a "$OUT"
  exit 0
fi

# Make sure the target really is the handheld, not a router. The handheld's Wi-Fi address starts dc:40:60.
ping -c 1 -t 2 "$GW" >/dev/null 2>&1
MAC=$(arp -an | grep "($GW)" | sed -E 's/.* at ([0-9a-f:]+) .*/\1/' | awk -F: '{for(i=1;i<=NF;i++) printf "%s%02x", (i>1?":":""), strtonum("0x"$i)}' 2>/dev/null)
[ -z "$MAC" ] && MAC=$(arp -an | grep "($GW)" | sed -E 's/.* at ([0-9a-f:]+) .*/\1/')
echo "Target $GW has hardware address: ${MAC:-unknown}" | tee -a "$OUT"
case "$MAC" in
  dc:40:60:*|DC:40:60:*) echo "That matches the TrimUI's Wi-Fi address prefix (dc:40:60)." | tee -a "$OUT" ;;
  *)
    echo "WARNING: that does NOT match the TrimUI's Wi-Fi address prefix (dc:40:60)." | tee -a "$OUT"
    echo "It may be your router or another device, and you should not log in to it with the handheld's password." | tee -a "$OUT"
    printf "Continue anyway? [y/N] "
    read -r answer || answer=n
    [ "$answer" = "y" ] || { echo "Stopped. Join the handheld's hotspot first, then run this again." | tee -a "$OUT"; exit 0; }
    ;;
esac

echo "SSH answers at $GW. Logging in as root; type the device's password when asked (it will not show as you type)." | tee -a "$OUT"
cat > /tmp/probe-commands.sh << 'EOF'
echo "== who and what"; id; uname -a; head -5 /etc/os-release 2>/dev/null
echo "== c library"; ls -l /lib/ld-* /lib/libc.so* /lib/libc-* 2>/dev/null; (/lib/libc.so.6 2>&1 | head -1) 2>/dev/null
echo "== memory and storage"; free -m 2>/dev/null; df -h
echo "== sd card and apps"; ls -la /mnt/SDCARD 2>&1 | head -30; ls -la /mnt/SDCARD/Apps 2>&1 | head -30
echo "== tools"; for t in python3 python lua luajit gcc sh bash busybox scp curl wget; do printf "%s: " "$t"; command -v "$t" || echo none; done
echo "== graphics and input libraries"; ls /usr/lib 2>/dev/null | grep -i -E "sdl|freetype|png|curl|ssl" | head -20
echo "== input devices"; grep -E "Name=|Handlers=" /proc/bus/input/devices 2>/dev/null | head -40; ls /dev/input 2>/dev/null
echo "== screen and sound"; ls /dev/fb* /dev/dri /dev/snd 2>/dev/null; cat /sys/class/graphics/fb0/virtual_size 2>/dev/null
echo "== network"; ifconfig 2>/dev/null | head -30
EOF
ssh -o ConnectTimeout=10 -o StrictHostKeyChecking=accept-new -o UserKnownHostsFile="$HOME/.ssh/known_hosts_trimui" \
    -o HostKeyAlgorithms=+ssh-rsa -o PubkeyAcceptedKeyTypes=+ssh-rsa \
    "root@$GW" 'sh -s' < /tmp/probe-commands.sh 2>&1 | tee -a "$OUT"
echo
echo "Saved to $OUT. Now rejoin your normal Wi-Fi and tell Claude it is done." | tee -a "$OUT"
