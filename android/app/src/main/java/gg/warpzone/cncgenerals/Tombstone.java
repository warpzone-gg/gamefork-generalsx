package gg.warpzone.cncgenerals;

import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;

/** Turns Android's protobuf tombstone (ApplicationExitInfo.getTraceInputStream of a native
 *  crash, API 31+) into text: signal, abort message, the crashing thread's backtrace and the
 *  game's last log lines. Field numbers from AOSP system/core/debuggerd/proto/tombstone.proto. */
final class Tombstone {
    private Tombstone() {}

    private static final class Pb {
        final byte[] b; int p; final int end;
        Pb(byte[] b, int off, int end) { this.b = b; this.p = off; this.end = end; }
        boolean more() { return p < end; }
        long varint() {
            long v = 0; int s = 0;
            while (p < end) { int x = b[p++] & 0xff; v |= (long) (x & 0x7f) << s; if (x < 0x80) return v; s += 7; }
            throw new IllegalStateException("truncated");
        }
        int tag; int wire; long num; int lo, hi;
        boolean next() {
            if (!more()) return false;
            long k = varint(); tag = (int) (k >>> 3); wire = (int) (k & 7);
            switch (wire) {
                case 0: num = varint(); break;
                case 1: p += 8; break;
                case 5: p += 4; break;
                case 2: { int n = (int) varint(); lo = p; hi = p + n; if (hi > end || n < 0) throw new IllegalStateException("bad length"); p = hi; break; }
                default: throw new IllegalStateException("wire " + wire);
            }
            return true;
        }
        String str() { return new String(b, lo, hi - lo, StandardCharsets.UTF_8); }
        Pb sub() { return new Pb(b, lo, hi); }
    }

    /** Null when the bytes are not a tombstone proto (older Android gives text). */
    static String decode(byte[] data) {
        try {
            Pb t = new Pb(data, 0, data.length);
            long tid = -1;
            String abort = "", signal = "";
            List<int[]> threads = new ArrayList<>();
            List<int[]> logs = new ArrayList<>();
            while (t.next()) {
                if (t.tag == 6 && t.wire == 0) tid = t.num;
                else if (t.tag == 14 && t.wire == 2) abort = t.str();
                else if (t.tag == 10 && t.wire == 2) {
                    Pb s = t.sub();
                    while (s.next()) if ((s.tag == 2 || s.tag == 4) && s.wire == 2) signal += s.str() + " ";
                } else if (t.tag == 16 && t.wire == 2) threads.add(new int[] { t.lo, t.hi });
                else if (t.tag == 18 && t.wire == 2) logs.add(new int[] { t.lo, t.hi });
            }
            if (tid < 0) return null;
            StringBuilder o = new StringBuilder();
            o.append("signal ").append(signal.trim()).append('\n');
            if (!abort.isEmpty()) o.append("abort: ").append(abort).append('\n');
            for (int[] r : threads) {
                Pb e = new Pb(data, r[0], r[1]);
                long key = -1; int vlo = -1, vhi = -1;
                while (e.next()) {
                    if (e.tag == 1 && e.wire == 0) key = e.num;
                    else if (e.tag == 2 && e.wire == 2) { vlo = e.lo; vhi = e.hi; }
                }
                if (key != tid || vlo < 0) continue;
                Pb th = new Pb(data, vlo, vhi);
                while (th.next()) {
                    if (th.tag == 2 && th.wire == 2) o.append("thread ").append(th.str()).append('\n');
                    if (th.tag != 4 || th.wire != 2) continue;
                    Pb f = th.sub();
                    long rel = 0, foff = 0; String fn = "", file = "";
                    while (f.next()) {
                        if (f.tag == 1 && f.wire == 0) rel = f.num;
                        else if (f.tag == 4 && f.wire == 2) fn = f.str();
                        else if (f.tag == 5 && f.wire == 0) foff = f.num;
                        else if (f.tag == 6 && f.wire == 2) file = f.str();
                    }
                    int slash = file.lastIndexOf('/');
                    o.append("  ").append(Long.toHexString(rel)).append(' ').append(slash >= 0 ? file.substring(slash + 1) : file);
                    if (!fn.isEmpty()) o.append(" (").append(fn).append('+').append(foff).append(')');
                    o.append('\n');
                }
            }
            // The game's own output (stdout/stderr -> logcat tag GeneralsX) and warnings, last 40.
            List<String> lines = new ArrayList<>();
            for (int[] r : logs) {
                Pb lb = new Pb(data, r[0], r[1]);
                while (lb.next()) {
                    if (lb.tag != 2 || lb.wire != 2) continue;
                    Pb m = lb.sub();
                    long prio = 0; String tag = "", msg = "";
                    while (m.next()) {
                        if (m.tag == 4 && m.wire == 0) prio = m.num;
                        else if (m.tag == 5 && m.wire == 2) tag = m.str();
                        else if (m.tag == 6 && m.wire == 2) msg = m.str();
                    }
                    if (tag.equals("GeneralsX") || prio >= 5) lines.add(tag + ": " + msg.trim());
                }
            }
            if (!lines.isEmpty()) {
                o.append("log:\n");
                for (String l : lines.subList(Math.max(0, lines.size() - 40), lines.size())) o.append("  ").append(l).append('\n');
            }
            return o.toString();
        } catch (RuntimeException e) {
            return null;
        }
    }
}
