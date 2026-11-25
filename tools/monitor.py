#!/usr/bin/env python3
"""Print the device log (UART via CH340) without holding the ESP32 in reset.
   python3 tools/monitor.py [seconds] [--reset]"""
import sys, time, glob
import serial  # pip install pyserial
port = (glob.glob('/dev/cu.usbserial-*') + glob.glob('/dev/cu.wchusbserial*'))[0]
secs = float(sys.argv[1]) if len(sys.argv) > 1 and sys.argv[1][0].isdigit() else 1e9
s = serial.Serial()
s.port, s.baudrate, s.timeout = port, 115200, 0.5
s.dtr = False; s.rts = False
s.open()
if '--reset' in sys.argv:          # pulse EN via RTS (same as esptool's hard reset)
    s.rts = True; time.sleep(0.1); s.rts = False
t0 = time.time()
while time.time() - t0 < secs:
    line = s.readline()
    if line:
        sys.stdout.write(line.decode('utf-8', 'replace')); sys.stdout.flush()
