#!/bin/bash
# Live log of the device (115200 baud over the CH340). Ctrl+C to quit.
PORT="${PORT:-$(ls /dev/cu.usbserial-* /dev/cu.wchusbserial* 2>/dev/null | head -1 || true)}"
exec arduino-cli monitor -p "$PORT" -c baudrate=115200
