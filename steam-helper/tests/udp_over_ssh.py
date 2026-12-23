"""Carry a game's UDP between the headset and a server on this PC through ssh, so nothing has to be opened in a
firewall and only the two of them can reach the server.

    python3 udp_over_ssh.py SERVER_PORT -- ssh frame python3 -u - --far LISTEN_PORT

The game then joins 127.0.0.1:LISTEN_PORT. One player at a time. It ends when either side does.
"""
import os
import select
import socket
import struct
import subprocess
import sys


def carry(sock, read_fd, write_fd, peer):
    data = b""
    while True:
        for ready in select.select([sock, read_fd], [], [])[0]:
            if ready is sock:
                try:
                    packet, address = sock.recvfrom(65535)
                except ConnectionError:
                    continue
                if peer is None or peer[0] == "127.0.0.1" and address[0] == "127.0.0.1":
                    peer = address
                    message = struct.pack("<H", len(packet)) + packet
                    while message:
                        message = message[os.write(write_fd, message):]
            else:
                more = os.read(read_fd, 65536)
                if not more:
                    return
                data += more
                while len(data) >= 2 and len(data) >= 2 + struct.unpack_from("<H", data)[0]:
                    size = struct.unpack_from("<H", data)[0]
                    if peer:
                        sock.sendto(data[2:2 + size], peer)
                    data = data[2 + size:]


def main():
    sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    if sys.argv[1] == "--far":
        sock.bind(("127.0.0.1", int(sys.argv[2])))
        carry(sock, 0, 1, None)
        return
    port, command = int(sys.argv[1]), sys.argv[3:]
    sock.bind(("127.0.0.1", 0))
    # The far side runs this same file, sent ahead of the packets
    source = open(__file__, "rb").read()
    far = command.index("-")
    start = f'import os\nb = b""\nwhile len(b) < {len(source)}: b += os.read(0, {len(source)} - len(b))\nexec(b)'
    command[far:far + 1] = ["-c", f"'{start}'"]
    process = subprocess.Popen(command, stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0)
    process.stdin.write(source)
    try:
        carry(sock, process.stdout.fileno(), process.stdin.fileno(), ("127.0.0.1", port))
    finally:
        process.stdin.close()
        process.wait()


if __name__ == "__main__":
    main()
