#!/usr/bin/env python3
"""A resident X input injector (XTest through ctypes): reads `move X Y`, `down N`, `up N`, `keydown NAME`, `keyup NAME`
lines from stdin and does them at once. run_original.sh uses it instead of one xdotool process per event, so an
event reaches the game about a millisecond after the engine's tick counter changed (xdotool's process start made
that 5..20 ms, which put the event on either side of the game's input poll from run to run: the original's replies
to a script then differed by a whole frame between two runs)."""
import ctypes, ctypes.util, sys
x11 = ctypes.CDLL(ctypes.util.find_library("X11"))
xtst = ctypes.CDLL(ctypes.util.find_library("Xtst"))
x11.XOpenDisplay.restype = ctypes.c_void_p
x11.XOpenDisplay.argtypes = [ctypes.c_char_p]
x11.XStringToKeysym.restype = ctypes.c_ulong
x11.XKeysymToKeycode.restype = ctypes.c_ubyte
x11.XKeysymToKeycode.argtypes = [ctypes.c_void_p, ctypes.c_ulong]
x11.XFlush.argtypes = [ctypes.c_void_p]
xtst.XTestFakeMotionEvent.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int, ctypes.c_ulong]
xtst.XTestFakeButtonEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
xtst.XTestFakeKeyEvent.argtypes = [ctypes.c_void_p, ctypes.c_uint, ctypes.c_int, ctypes.c_ulong]
d = x11.XOpenDisplay(None)
if not d:
    sys.exit("xin: cannot open the display")
for line in sys.stdin:
    p = line.split()
    if not p:
        continue
    if p[0] == "move":
        xtst.XTestFakeMotionEvent(d, -1, int(p[1]), int(p[2]), 0)
    elif p[0] in ("down", "up"):
        xtst.XTestFakeButtonEvent(d, int(p[1]), p[0] == "down", 0)
    elif p[0] in ("keydown", "keyup"):
        kc = x11.XKeysymToKeycode(d, x11.XStringToKeysym(p[1].encode()))
        xtst.XTestFakeKeyEvent(d, kc, p[0] == "keydown", 0)
    x11.XFlush(d)
    print("ok", flush=True)
