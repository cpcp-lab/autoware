#!/usr/bin/env bash
# Start a TigerVNC server with an XFCE desktop and a noVNC web client, then
# run the given command
# (default: an interactive bash). Runs as the aw user via the entrypoint.
#
# Environment variables:
#   VNC_DISPLAY   display number; the port is 5900 + VNC_DISPLAY (default: 1)
#   VNC_GEOMETRY  desktop size WxH (default: 1920x1200)
#   VNC_PASSWORD  VNC password (default: ubuntu)
#   NOVNC_PORT    port of the noVNC web client (default: 6080)
set -e

VNC_DISPLAY=${VNC_DISPLAY:-1}
VNC_GEOMETRY=${VNC_GEOMETRY:-1920x1200}
VNC_PASSWORD=${VNC_PASSWORD:-ubuntu}
NOVNC_PORT=${NOVNC_PORT:-6080}

mkdir -p "$HOME/.vnc"
echo "$VNC_PASSWORD" | vncpasswd -f >"$HOME/.vnc/passwd"
chmod 600 "$HOME/.vnc/passwd"

vncserver ":${VNC_DISPLAY}" -geometry "$VNC_GEOMETRY" -depth 24 -localhost no
export DISPLAY=":${VNC_DISPLAY}"

# noVNC: serve the web client and relay WebSocket connections to the VNC server
websockify -D --web /usr/share/novnc "$NOVNC_PORT" "localhost:$((5900 + VNC_DISPLAY))" \
    >"$HOME/.vnc/novnc.log" 2>&1

if [ $# -eq 0 ]; then
    set -- /bin/bash
fi
exec "$@"
