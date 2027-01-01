#!/bin/bash
# Start the Zenoh bridge in the background, then run the given command (default: bash).
# TT02_BRIDGE=0 disables the bridge. TT02_BRIDGE_CONFIG selects another config file.

source /etc/tt02/setup.bash

if [ "${TT02_BRIDGE:-1}" = "1" ]; then
    log=/tmp/zenoh-bridge.log
    # Restarted if it exits, so that the operator can connect again.
    (
        while true; do
            zenoh-bridge-ros2dds -c "${TT02_BRIDGE_CONFIG:-/etc/tt02/zenoh-bridge.json5}" || true
            echo "[start-tt02] the bridge exited; restarting in 2 s"
            sleep 2
        done
    ) >"$log" 2>&1 &
    echo "[start-tt02] Zenoh bridge started (log: $log)"
fi

if [ $# -eq 0 ]; then
    set -- /bin/bash
fi
exec "$@"
