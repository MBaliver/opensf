"""interop_proxy.py LISTEN TARGET LOG: logging TCP proxy for the ShadowFlare protocol (localhost only)."""
import socket, struct, sys, threading, time
L, T, LOG = int(sys.argv[1]), int(sys.argv[2]), open(sys.argv[3], "w", buffering=1)
t0 = time.time(); lk = threading.Lock()
def log(s):
    with lk: LOG.write("%8.3f %s\n" % (time.time() - t0, s))
class Str:
    def __init__(s, frm, st): s.b = b""; s.frm = frm; s.st = st; s.skip = None; s.dead = False
    def feed(s, d):
        s.b += d
        if s.frm == "C" and s.st["idx"] is None and len(s.b) >= 4: s.st["idx"] = struct.unpack("<I", s.b[:4])[0]; log("open idx %d" % s.st["idx"])
        i = s.st["idx"]
        if i is None or s.dead: return
        if (s.frm == "C") != (i & 1 == 1):   # the ack side
            s.b = s.b[-4:] if s.frm == "S" or len(s.b) > 8 else s.b; return
        if s.skip is None: s.skip = 8 if s.frm == "C" else (12 if i == 0 else 8)
        if s.skip:
            if len(s.b) < s.skip: return
            s.b = s.b[s.skip:]; s.skip = 0
        while len(s.b) >= 4:
            n = struct.unpack("<I", s.b[:4])[0]
            if n > 1 << 22: log("%s idx %d BAD LENGTH %x" % (s.frm, i, n)); s.dead = True; return
            if len(s.b) < 4 + n: return
            f = s.b[4:4 + n]; s.b = s.b[4 + n:]; o = 0
            while o + 12 <= n:
                ser, sz, info = struct.unpack("<III", f[o:o + 12]); p = f[o + 12:o + 12 + sz]; o += 12 + sz
                log("%s l%d info %02x n %x %s" % (s.frm, i // 2, info, sz, p[:0x60 if info != 1 else 0x40].hex(" ", 4)))
def pump(a, b, st):
    try:
        while True:
            d = a.recv(65536)
            if not d: break
            b.sendall(d); st.feed(d)
    except OSError as e: log("%s %s" % (st.frm, e))
    log("%s idx %s closed" % (st.frm, st.st["idx"]))
    for x in (a, b):
        try: x.shutdown(socket.SHUT_RDWR)
        except OSError: pass
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(("127.0.0.1", L)); s.listen(16)
while True:
    c, _ = s.accept(); u = socket.create_connection(("127.0.0.1", T)); st = {"idx": None}
    for x in (c, u): x.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
    threading.Thread(target=pump, args=(c, u, Str("C", st)), daemon=True).start()
    threading.Thread(target=pump, args=(u, c, Str("S", st)), daemon=True).start()
