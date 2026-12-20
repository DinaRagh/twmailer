#!/usr/bin/env python3
"""Smoke test: server must already be running."""
import socket
import sys

host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 1234

with socket.create_connection((host, port), timeout=3) as sock:
    stream = sock.makefile("rwb", buffering=0)
    stream.write(b"LIST\n")
    answer = stream.readline()
    if answer != b"ERR\n":
        raise SystemExit(f"FAIL: expected ERR, got {answer!r}")
    stream.write(b"QUIT\n")

print("OK: unauthenticated LIST rejected; QUIT accepted")
