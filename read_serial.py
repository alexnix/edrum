#!/usr/bin/env python3
import sys
import serial

if len(sys.argv) != 3:
    print(f"Usage: {sys.argv[0]} <serial_port> <baud_rate>")
    sys.exit(1)

port = sys.argv[1]
baud = int(sys.argv[2])

with serial.Serial(port, baud, timeout=1) as ser:
    while True:
        line = ser.readline()
        if line:
            print(line.decode(errors="replace").rstrip())
