#!/usr/bin/env python3
"""Fake K-line on a pty: echoes every byte (as a KKL cable does) and logs it.
With --ecu, also answers a few KWP2000 requests like an ECU would."""
import os, sys, time, select, tty
link = sys.argv[1]
ecu = "--ecu" in sys.argv
m, s = os.openpty()
tty.setraw(s)
name = os.ttyname(s)
try: os.unlink(link)
except FileNotFoundError: pass
os.symlink(name, link)
print("pty", name, "->", link, flush=True)

def checksum(b): return sum(b) & 0xFF

def reply_for(msg):
    """msg = one complete KWP2000 frame from the tester. Returns reply frame or None."""
    fmt = msg[0]
    if fmt & 0x80 and (fmt & 0x3F):
        n = fmt & 0x3F; tgt, src = msg[1], msg[2]; data = msg[3:3+n]
    elif fmt & 0x80:
        tgt, src = msg[1], msg[2]; n = msg[3]; data = msg[4:4+n]
    else:
        return None
    sid = data[0]
    if sid == 0x81:   out = bytes([0xC1, 0xD5, 0x8F])          # StartCommunication +ve, key bytes
    elif sid == 0x3E: out = bytes([0x7E])                      # TesterPresent
    elif sid == 0x10: out = bytes([0x50]) + data[1:2]          # StartDiagnosticSession
    elif sid == 0x82: out = bytes([0xC2])                      # StopCommunication
    else:             out = bytes([0x7F, sid, 0x11])           # serviceNotSupported
    frame = bytes([0x80 | len(out), src, tgt]) + out
    return frame + bytes([checksum(frame)])

def frame_len(buf):
    if not buf: return None
    fmt = buf[0]
    if not fmt & 0x80: return None
    if fmt & 0x3F: return 3 + (fmt & 0x3F) + 1
    if len(buf) < 4: return None
    return 4 + buf[3] + 1

t0 = time.time()
buf = b""
last = time.time()
while True:
    r, _, _ = select.select([m], [], [], 0.2)
    if not r:
        if buf and time.time() - last > 0.3: buf = b""
        continue
    try: data = os.read(m, 4096)
    except OSError as e:
        print("read error", e, flush=True); time.sleep(0.2); continue
    if not data:
        time.sleep(0.05); continue
    last = time.time()
    print(f"{time.time()-t0:9.3f} RX {data.hex(' ')}", flush=True)
    os.write(m, data)                      # K-line echo
    if not ecu: continue
    buf += data
    while True:
        while buf and not (buf[0] & 0x80): buf = buf[1:]      # resync (e.g. 0x00 from a baud-rate break)
        n = frame_len(buf)
        if n is None or len(buf) < n: break
        msg, buf = buf[:n], buf[n:]
        if checksum(msg[:-1]) != msg[-1]:
            print(f"{time.time()-t0:9.3f} bad checksum {msg.hex(' ')}", flush=True); continue
        rep = reply_for(msg)
        if rep:
            time.sleep(0.03)               # P2 delay
            os.write(m, rep)
            print(f"{time.time()-t0:9.3f} TX {rep.hex(' ')}", flush=True)
