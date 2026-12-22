# Audio meter for headless tests: ALSA's file plugin pipes the game's output here; reads it at
# a fixed byte rate (real time) and logs per second the share of non-zero bytes and the
# float32 peak. Silence = "nz=0.000". Used by smoke-linux.sh with SMOKE_AUDIO=1.
import sys, time, array
rate = int(sys.argv[1]); out = open(sys.argv[2], "w", buffering=1)
t0 = time.time(); n = 0; sec = 0
inp = sys.stdin.buffer
while True:
    b = inp.read(rate)
    if not b: break
    nz = sum(1 for x in b[::64] if x) / max(1, len(b[::64]))
    a = array.array("f"); a.frombytes(b[:len(b)//4*4])
    peak = max((abs(v) for v in a[::16] if v == v and abs(v) < 10), default=0)
    out.write(f"{time.time()-t0:6.1f} nz={nz:.3f} f32peak={peak:.3f}\n")
    sec += 1
    d = t0 + sec - time.time()
    if d > 0: time.sleep(d)
