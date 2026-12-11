#!/usr/bin/env python3
"""waitscene.py OX OY [TIMEOUT_S]: poll the Xvfb root window ($DISPLAY) until the game's HUD bar
(bottom of the 640x480 area at OX,OY) is drawn, i.e. the LOADING screen is over. Exit 0 as soon as
it is, 1 on timeout. Used by run_original.sh to start the input clock when the world appears."""
import subprocess
import struct
import sys
import time

import numpy as np


def grab():
    raw = subprocess.run(["xwd", "-root", "-silent"], capture_output=True, check=True).stdout
    h = struct.unpack(">25I", raw[:100])
    off = h[0] + h[19] * 12
    w, ht, bpl = h[4], h[5], h[12]
    a = np.frombuffer(raw, dtype=np.uint8, count=bpl * ht, offset=off).reshape(ht, bpl)
    return a[:, : w * 4].reshape(ht, w, 4)[:, :, :3]  # BGR


def main():
    ox, oy = int(sys.argv[1]), int(sys.argv[2])
    title = "--title" in sys.argv
    end = time.time() + (float(sys.argv[3]) if len(sys.argv) > 3 else 30.0)
    while time.time() < end:
        if title:   # the Title Screen's first lit frame: anything but black in the game area
            if grab()[oy : oy + 480, ox : ox + 640].mean() > 0.3:
                return 0
            time.sleep(0.01)
            continue
        a = grab()[oy + 425 : oy + 475, ox + 40 : ox + 500]
        if a.mean() > 25:
            return 0
        time.sleep(0.03)
    return 1


if __name__ == "__main__":
    sys.exit(main())
