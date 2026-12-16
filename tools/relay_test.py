#!/usr/bin/env python3
"""Checks tools/relay.py with voice-sized packets (Python 3.8+, standard library only).

  python3 tools/relay_test.py

Starts a relay on a free local port, joins two members to one room and passes binary messages the size of the game's voice
packets (net/LockstepImpl.h kMaxVoicePacket is 480 bytes; a normal Opus frame packet is about 63) in both directions, at the
voice rate (50 per second). The relay never looks inside a packet, so voice rides it like every other lockstep packet.
"""
import asyncio
import os
import socket
import struct
import subprocess
import sys
import time

RELAY = os.path.join(os.path.dirname(os.path.abspath(__file__)), "relay.py")
failures = 0


def check(ok, what):
    global failures
    print(("ok   " if ok else "FAIL ") + what, flush=True)
    failures += 0 if ok else 1


async def send(writer, opcode, data):
    mask = b"\x01\x02\x03\x04"
    size = len(data)
    head = struct.pack("!BB", 0x80 | opcode, 0x80 | size) if size < 126 else struct.pack("!BBH", 0x80 | opcode, 0x80 | 126, size)
    masked = bytes(b ^ mask[i % 4] for i, b in enumerate(data))
    writer.write(head + mask + masked)
    await writer.drain()


async def receive(reader):
    first, second = await reader.readexactly(2)
    size = second & 0x7F
    if size == 126:
        size = struct.unpack("!H", await reader.readexactly(2))[0]
    return first & 0x0F, await reader.readexactly(size)


async def connect(port, request):
    reader, writer = await asyncio.open_connection("127.0.0.1", port)
    writer.write(b"GET / HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n"
                 b"Sec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n")
    await reader.readuntil(b"\r\n\r\n")
    await send(writer, 0x1, request.encode())
    opcode, data = await receive(reader)
    return reader, writer, opcode, data.decode()


async def run(port):
    r1, w1, _, line = await connect(port, "host voicetest")
    _, code, id1, _ = line.split()
    r2, w2, _, line = await connect(port, "join %s voicetest" % code)
    id2 = int(line.split()[2])
    for size in (63, 480):
        packet = bytes(range(256)) * 2
        packet = packet[:size]
        await send(w1, 0x2, int(id2).to_bytes(8, "little") + packet)
        opcode, data = await asyncio.wait_for(receive(r2), 3)
        check(opcode == 0x2 and int.from_bytes(data[:8], "little") == int(id1) and data[8:] == packet,
              "%d byte packet reaches the other member with the sender's id" % size)
        await send(w2, 0x2, int(id1).to_bytes(8, "little") + packet)
        opcode, data = await asyncio.wait_for(receive(r1), 3)
        check(opcode == 0x2 and int.from_bytes(data[:8], "little") == id2 and data[8:] == packet, "%d byte packet the other way" % size)
    # one second of talking: 50 packets in order, none lost
    for n in range(50):
        await send(w1, 0x2, int(id2).to_bytes(8, "little") + n.to_bytes(2, "little") + bytes(61))
        await asyncio.sleep(0.02)
    got = []
    for _ in range(50):
        opcode, data = await asyncio.wait_for(receive(r2), 3)
        got.append(int.from_bytes(data[8:10], "little"))
    check(got == list(range(50)), "50 packets at 50 per second arrive in order")
    for w in (w1, w2):
        w.close()


def main():
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
    relay = subprocess.Popen([sys.executable, RELAY, "--port", str(port)], stdout=subprocess.DEVNULL)
    try:
        for _ in range(50):
            try:
                socket.create_connection(("127.0.0.1", port), 0.1).close()
                break
            except OSError:
                time.sleep(0.1)
        asyncio.run(run(port))
    finally:
        relay.terminate()
        relay.wait()
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
