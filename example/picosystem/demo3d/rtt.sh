#!/bin/bash
# Print the log (SEGGER RTT) through the probe for SECONDS (default 10)
# without stopping the program
cd "$(dirname "$0")"
SECONDS_TO_READ=${1:-10}
openocd -f interface/cmsis-dap.cfg -f target/rp2040.cfg -c "adapter speed 5000" \
  -c "init" -c "rtt setup 0x20000000 0x42000 \"SEGGER RTT\"" -c "rtt start" \
  -c "rtt server start 19021 0" >/dev/null 2>&1 &
OCD=$!
sleep 3
timeout "$SECONDS_TO_READ" nc localhost 19021
kill $OCD 2>/dev/null
wait $OCD 2>/dev/null
