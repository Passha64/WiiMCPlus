#!/usr/bin/env python3
"""A TCP proxy that can make a test server slow (server.sh "lenta").

    proxy_lento.py <listen port> <server port> <file with the delay in ms>

Every piece of data the server sends back waits the delay written in the
file (0 or no file: none), read again at every piece, so a scenario can
make the server slow and fast again while it runs. Used for SMB: smbd
listens on 4450 and this proxy on 445, where WiiMC+ connects.
"""
import os
import socket
import sys
import threading
import time

LISTEN, TARGET, DELAY_FILE = int(sys.argv[1]), int(sys.argv[2]), sys.argv[3]


def delay():
    try:
        with open(DELAY_FILE) as f:
            return int(f.read().strip() or 0) / 1000.0
    except (OSError, ValueError):
        return 0


def pump(src, dst, slow):
    try:
        while True:
            data = src.recv(65536)
            if not data:
                break
            if slow:
                d = delay()
                if d:
                    time.sleep(d)
            dst.sendall(data)
    except OSError:
        pass
    for s in (src, dst):
        try:
            s.shutdown(socket.SHUT_RDWR)
        except OSError:
            pass


def serve(client):
    try:
        server = socket.create_connection(('127.0.0.1', TARGET))
    except OSError:
        client.close()
        return
    threading.Thread(target=pump, args=(client, server, False), daemon=True).start()
    pump(server, client, True)


def main():
    ls = socket.socket()
    ls.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    ls.bind(('0.0.0.0', LISTEN))
    ls.listen(16)
    while True:
        c, _ = ls.accept()
        threading.Thread(target=serve, args=(c,), daemon=True).start()


if __name__ == '__main__':
    main()
