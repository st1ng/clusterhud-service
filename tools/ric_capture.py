#!/usr/bin/env python3
"""ric_capture.py <listen port> <target host:port> <out file> [--for SECONDS]

A recording TCP proxy for SOME/IP: a client (tools/ric_send, the someip-ric back end with CHS_RIC_ADDR=127.0.0.1:<listen
port>) connects here, every byte goes on to the target (a cluster, an HMIEmu run's announced `tcp` port for 30502) and
back, and each SOME/IP message is written to the out file, one line each:

    <seconds> <dir> service.method session type rc len <payload hex>

dir is '>' towards the cluster, '<' from it. Stops after --for seconds (default 280, inside the 5-minute rule of the
emulator runs) or when the client goes. Records only what passes through it: use it with our own client, never between
a third party's writer and the cluster."""
import select
import socket
import struct
import sys
import time


def main():
    a = sys.argv[1:]
    if len(a) < 3:
        sys.exit(__doc__)
    lport = int(a[0]); host, tport = a[1].rsplit(':', 1); out = a[2]
    limit = float(a[a.index('--for') + 1]) if '--for' in a else 280.0
    ls = socket.socket(); ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind(('127.0.0.1', lport)); ls.listen(1)
    t0 = time.time(); log = open(out, 'w')
    ls.settimeout(max(1.0, limit))
    try:
        c, _ = ls.accept()
    except socket.timeout:
        print('ric_capture: no client'); return
    s = socket.create_connection((host, int(tport)), timeout=5)
    bufs = {c: b'', s: b''}
    peer = {c: s, s: c}
    while time.time() - t0 < limit:
        r, _, _ = select.select([c, s], [], [], 0.2)
        done = False
        for x in r:
            d = x.recv(65536)
            if not d:
                done = True; break
            peer[x].sendall(d)
            bufs[x] += d
            while len(bufs[x]) >= 16:
                n = 8 + struct.unpack('>I', bufs[x][4:8])[0]
                if len(bufs[x]) < n: break
                m, bufs[x] = bufs[x][:n], bufs[x][n:]
                svc, meth, _, _, sess, _, _, typ, rc = struct.unpack('>HHIHHBBBB', m[:16])
                log.write('%.3f %s %04X.%04X %04X %02X %02X %d %s\n' % (time.time() - t0, '>' if x is c else '<', svc, meth, sess,
                                                                         typ, rc, n - 16, m[16:].hex()))
                log.flush()
        if done: break
    for x in (c, s, ls): x.close()
    log.close()


if __name__ == '__main__':
    main()
