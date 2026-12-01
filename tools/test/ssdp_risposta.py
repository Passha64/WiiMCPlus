#!/usr/bin/env python3
"""Answers the Wii's DLNA search inside Dolphin (started by server.sh with dlna).

Dolphin sends the console's M-SEARCH out of the host's network card, but the
host never receives its own multicast back, so minidlna, on the same machine,
does not hear it and the console finds no server. This script sees those
packets leave (a packet socket, as tcpdump does: it needs root) and answers
each one in minidlna's place with the address of its description:
    http://<host>:8200/rootDesc.xml
A real network does not need this: there the server hears the search itself.

    ssdp_risposta.py <host address>
"""
import socket
import struct
import sys

HOST = sys.argv[1]
LOCATION = f'http://{HOST}:8200/rootDesc.xml'
ETH_P_ALL = 0x0003

def answer(st, dst):
    msg = ('HTTP/1.1 200 OK\r\n'
           'CACHE-CONTROL: max-age=1800\r\n'
           'EXT:\r\n'
           f'LOCATION: {LOCATION}\r\n'
           'SERVER: Linux DLNADOC/1.50 UPnP/1.0 MiniDLNA/1.3\r\n'
           f'ST: {st}\r\n'
           f'USN: uuid:4d696e69-444c-164e-9d41-000000000001::{st}\r\n'
           'Content-Length: 0\r\n\r\n')
    out = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    out.sendto(msg.encode(), dst)
    out.close()

def main():
    sniff = socket.socket(socket.AF_PACKET, socket.SOCK_DGRAM, socket.htons(ETH_P_ALL))
    print(f'ssdp_risposta: rispondo con {LOCATION}', flush=True)
    while True:
        data, _ = sniff.recvfrom(65535)
        # data starts at the IP header (SOCK_DGRAM: no link header)
        if len(data) < 28 or data[0] >> 4 != 4 or data[9] != 17:
            continue
        ihl = (data[0] & 15) * 4
        src = socket.inet_ntoa(data[12:16])
        dst = socket.inet_ntoa(data[16:20])
        sport, dport = struct.unpack('!HH', data[ihl:ihl + 4])
        if dport != 1900 or src != HOST or sport == 1900:
            continue   # not a search from the console (minidlna sends from 1900)
        text = data[ihl + 8:].decode('latin-1', 'replace')
        if not text.startswith('M-SEARCH'):
            continue
        st = 'upnp:rootdevice'
        for line in text.split('\r\n'):
            if line.upper().startswith('ST:'):
                st = line[3:].strip()
        if 'MediaServer' in st or 'ContentDirectory' in st or st in ('ssdp:all', 'upnp:rootdevice'):
            answer(st, (src, sport))
            print(f'ssdp_risposta: {dst} {st} -> {src}:{sport}', flush=True)

if __name__ == '__main__':
    main()
