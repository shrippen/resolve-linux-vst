"""Steht für klecks-key (tests/vram-hook-test.sh): grüßt, antwortet auf "park" und legt dabei die Datei an.

Aufruf: fake-key-service.py <Socket> <Datei> [silent]; silent: grüßt nie, wie ein Dienst, der noch startet.
"""

import json
import socket
import struct
import sys
import time
from pathlib import Path

SIZES = struct.Struct("<IQ")
MOVE_S = 0.5  # so lange braucht das Modell


def send(client: socket.socket, head: dict) -> None:
    text = json.dumps(head).encode()
    client.sendall(SIZES.pack(len(text), 0) + text)


def main(place: str, parked: str, silent: str = "") -> None:
    listener = socket.socket(socket.AF_UNIX)
    listener.bind(place)
    listener.listen()
    kept = []
    while True:
        client, _ = listener.accept()
        if silent:
            kept.append(client)
            continue
        send(client, {"service": "klecks-key"})
        length, _ = SIZES.unpack(client.recv(SIZES.size, socket.MSG_WAITALL))
        asked = json.loads(client.recv(length, socket.MSG_WAITALL))
        if asked["ask"] == "park":
            time.sleep(MOVE_S)
            Path(parked).touch()
            send(client, {"id": asked["id"], "status": "done"})
        client.close()


main(*sys.argv[1:])
