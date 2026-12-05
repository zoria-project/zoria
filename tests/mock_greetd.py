#!/usr/bin/env python3
"""A stand-in for greetd's IPC socket, for testing the ReviSH greeter without greetd, PAM or any real account.

    mock_greetd.py SOCKET LOG

It speaks greetd's protocol (a native-endian u32 length, then JSON) and knows one account, `tester`, whose password is
`test-pass`. A login first gets an informational message, then the password question; a right answer is a success, a
wrong one an auth_error. Every request is appended to LOG as one JSON line, so a test can see exactly what the greeter
asked for (the session command above all). Nothing here authenticates anything real.
"""
import json
import os
import socket
import struct
import sys

USER, PASSWORD = "tester", "test-pass"


def recv(conn):
    head = b""
    while len(head) < 4:
        part = conn.recv(4 - len(head))
        if not part:
            return None
        head += part
    (size,) = struct.unpack("=I", head)
    body = b""
    while len(body) < size:
        part = conn.recv(size - len(body))
        if not part:
            return None
        body += part
    return json.loads(body)


def send(conn, msg):
    data = json.dumps(msg).encode()
    conn.sendall(struct.pack("=I", len(data)) + data)


def serve(path, log):
    if os.path.exists(path):
        os.unlink(path)
    srv = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    srv.bind(path)
    srv.listen(4)
    while True:
        conn, _ = srv.accept()
        state = {"user": None, "step": 0}
        with conn:
            while True:
                req = recv(conn)
                if req is None:
                    break
                with open(log, "a") as f:
                    f.write(json.dumps(req) + "\n")
                kind = req.get("type")
                if kind == "create_session":
                    state.update(user=req.get("username"), step=1)
                    send(conn, {"type": "auth_message", "auth_message_type": "info", "auth_message": "This is a test machine"})
                elif kind == "post_auth_message_response":
                    if state["step"] == 1:                       # the answer to the information: now the password
                        state["step"] = 2
                        send(conn, {"type": "auth_message", "auth_message_type": "secret", "auth_message": "Password: "})
                    elif state["step"] == 2 and state["user"] == USER and req.get("response") == PASSWORD:
                        state["step"] = 3
                        send(conn, {"type": "success"})
                    else:
                        state.update(user=None, step=0)
                        send(conn, {"type": "error", "error_type": "auth_error", "description": "Authentication failed"})
                elif kind == "start_session":
                    if state["step"] == 3:
                        send(conn, {"type": "success"})
                    else:
                        send(conn, {"type": "error", "error_type": "error", "description": "no session to start"})
                elif kind == "cancel_session":
                    state.update(user=None, step=0)
                    send(conn, {"type": "success"})
                else:
                    send(conn, {"type": "error", "error_type": "error", "description": f"unknown request {kind}"})


if __name__ == "__main__":
    serve(sys.argv[1], sys.argv[2])
