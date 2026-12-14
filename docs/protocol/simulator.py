# SPDX-License-Identifier: 0BSD
"""Emit a private session on stdout, or play in real time into a MIDI byte sink."""
import sys
import time

def frame(t, seq, *data):
    return bytes([240, 125, 86, 77, 80, 1, 0, t, seq % 128, seq // 128, len(data), *data, 247])

for i in range(8):
    packets = [frame(1, i*4, 15,0,42,0), frame(2,i*4+1,0,53,21,100,1),
               frame(3,i*4+2,0,17,1,0,94,2),frame(5,i*4+3,1+i%2,90)]
    sys.stdout.buffer.write(b''.join(packets)+bytes([144 if i%2==0 else 128,64,80]))
    sys.stdout.flush()
    if '--live' in sys.argv:
        time.sleep(0.5)
