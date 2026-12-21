"""Checks the iPad remote server: page, art, API, and large files over a slow client with a tiny receive buffer."""
import json, socket, sys, threading, time
host = sys.argv[1] if len(sys.argv) > 1 else "127.0.0.1"
port = int(sys.argv[2]) if len(sys.argv) > 2 else 8320
ok = True
def fetch(path, method="GET", body=None, slow=False):
    s = socket.create_connection((host, port), timeout=15)
    if slow: s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
    data = (body or "").encode()
    s.sendall(f"{method} {path} HTTP/1.1\r\nHost: x\r\nContent-Length: {len(data)}\r\n\r\n".encode() + data)
    out = b""
    while True:
        c = s.recv(4096)
        if not c: break
        out += c
        if slow: time.sleep(0.002)
    hdr, _, payload = out.partition(b"\r\n\r\n")
    status = int(hdr.split(b" ")[1])
    cl = int([l for l in hdr.split(b"\r\n") if l.lower().startswith(b"content-length")][0].split(b":")[1])
    return status, cl, payload
def check(name, cond):
    global ok
    print(("PASS " if cond else "FAIL ") + name); ok = ok and cond
results = {}
def big(path):
    st, cl, p = fetch(path, slow=True); results[path] = (st, cl, len(p))
threads = [threading.Thread(target=big, args=(p,)) for p in ["/", "/bg.jpg", "/title.png", "/pedal/red", "/pedal/purple", "/font/display.ttf"]]
[t.start() for t in threads]; [t.join() for t in threads]
for path, (st, cl, n) in results.items(): check(f"{host} {path}: {n}/{cl} bytes", st == 200 and cl == n and n > 0)
st, cl, p = fetch("/api/state"); check(f"{host} /api/state", st == 200 and "params" in json.loads(p))
state = json.loads(fetch("/api/state")[2])
if "rows" in state:   # Apollo Nexus: drive a block parameter
    st, cl, p = fetch("/api/block", "POST", json.dumps({"action": "toggle", "row": 0, "col": 0})); check(f"{host} POST /api/block", st == 200 and json.loads(p).get("ok"))
else:
    st, cl, p = fetch("/api/param", "POST", json.dumps({"id": "dly_on", "value": 1})); check(f"{host} POST /api/param", st == 200 and json.loads(p).get("ok"))
sys.exit(0 if ok else 1)
