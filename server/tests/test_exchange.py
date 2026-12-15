from concurrent.futures import ThreadPoolExecutor
from contextlib import contextmanager
from datetime import datetime, timezone
from pathlib import Path
import json
import shutil
import socket
import sqlite3
import subprocess
import sys
import tempfile
import time
from urllib.error import HTTPError, URLError
from urllib.request import Request, urlopen
from uuid import uuid4

if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 server/tests/test_exchange.py /path/to/soulharbor-server")

app = Path(sys.argv[1]).resolve()
if not app.is_file():
    raise SystemExit(f"Server executable not found: {app}")
root = Path(tempfile.mkdtemp(prefix="soulharbor-api-"))
config = json.loads(app.with_name("config.json").read_text())
with socket.socket() as sock:
    sock.bind(("127.0.0.1", 0))
    port = sock.getsockname()[1]
config["listeners"][0].update(address="127.0.0.1", port=port)
(root / "config.json").write_text(json.dumps(config))
shutil.copyfile(app.with_name("schema.sql"), root / "schema.sql")
prefix = f"http://127.0.0.1:{port}/api/v1"
exchange = "/exchange"

def request(path, token=None, data=None, method=None):
    headers = {"Accept": "application/json"}
    if token:
        headers["Authorization"] = "Bearer " + token
    payload = None
    if data is not None:
        payload = json.dumps(data).encode()
        headers["Content-Type"] = "application/json"
    req = Request(prefix + path, data=payload, headers=headers, method=method)
    try:
        reply = urlopen(req, timeout=4)
    except HTTPError as error:
        reply = error
    with reply:
        raw = reply.read()
        try:
            output = json.loads(raw)
        except json.JSONDecodeError:
            output = raw[:220].decode(errors="replace")
        return reply.status, output, reply.headers

def ok(path, token=None, data=None, code=200, method=None):
    status, result, _ = request(path, token, data, method)
    assert status == code, (path, status, result)
    return result

@contextmanager
def server():
    with (root / "server.log").open("a") as log:
        proc = subprocess.Popen([app, root / "config.json"], stdout=log, stderr=log)
        try:
            for _ in range(80):
                if proc.poll() is not None:
                    raise RuntimeError((root / "server.log").read_text())
                try:
                    if request("/time")[0] == 200:
                        break
                except (URLError, OSError):
                    time.sleep(0.05)
            else:
                raise RuntimeError("HTTP startup timeout")
            yield
        finally:
            proc.terminate()
            try:
                proc.wait(timeout=5)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait(timeout=5)

def guest():
    return ok("/auth/guest", data={}, code=201)["token"]

def verify():
    with server():
        status, now, headers = request("/time")
        assert status == 200 and headers["Cache-Control"] == "no-store"
        assert abs(int(datetime.now(timezone.utc).timestamp() * 1000) - now["utcMs"]) < 5000
        ok(exchange + "/books", code=401)
        ok(exchange + "/create", "a" * 64, {}, 401)
        a, b, c, d, e = (guest() for _ in range(5))
        create_data = {"operationId": uuid4().hex}
        with ThreadPoolExecutor(max_workers=2) as workers:
            creations = list(workers.map(lambda _: request(exchange + "/create", a, create_data), range(2)))
        assert sorted(r[0] for r in creations) == [200, 201] and creations[0][1] == creations[1][1]
        book = creations[0][1]
        assert len(book["invite"]) == 6 and book["invite"].isdigit()
        room = exchange + "/" + book["id"]
        ok(exchange + "/join", a, {"code": book["invite"]}, 404)

        with ThreadPoolExecutor(max_workers=2) as workers:
            joins = list(workers.map(lambda t: request(exchange + "/join", t, {"code": book["invite"]}), (b, c)))
        assert sorted(result[0] for result in joins) == [200, 404], joins
        if joins[0][0] != 200:
            b, c = c, b
        assert ok(exchange + "/join", b, {"code": book["invite"]})["id"] == book["id"]
        assert "invite" not in ok(exchange + "/books", b)["books"][0]
        ok(room + "/messages", c, code=404)

        draft = {"body": "第一封信", "operationId": uuid4().hex}
        ok(room + "/entries", b, draft, 409)
        with ThreadPoolExecutor(max_workers=3) as workers:
            attempts = list(workers.map(lambda payload: request(room + "/entries", a, payload),
                (draft, draft, {"body": "并发发信", "operationId": uuid4().hex})))
        assert sum(item[0] == 201 for item in attempts) == 1, attempts
        winning_draft = draft if attempts[0][0] != 409 else None
        feed = ok(room + "/messages?after=0", b)
        assert len(feed["messages"]) == 1 and feed["book"]["myTurn"] and not feed["messages"][0]["mine"]
        if winning_draft:
            assert ok(room + "/entries", a, draft)["id"] == feed["cursor"]
            assert ok(room + "/entries", a, {**draft, "body": "内容变了"}, 409)["error"] == "operation_reused"
        back = {"body": "第二封信", "operationId": uuid4().hex}
        ok(room + "/entries", b, back, 201)
        sticky = {"bookId": book["id"], "body": "读到了！", "color": "sage", "operationId": uuid4().hex}
        ok(exchange + "/notes", c, sticky, 404)
        ok(exchange + "/notes", b, sticky, 201)
        follow = ok(f"{room}/messages?after={feed['cursor']}", a)
        assert [m["kind"] for m in follow["messages"]] == ["entry", "note"]
        assert follow["messages"][1]["color"] == "sage" and follow["book"]["myTurn"]
        assert not ok(f"{room}/messages?after={follow['cursor']}", a)["messages"]
        ok(room + "/messages?after=-1", a, code=400)
        ok(room + "/archive", c, {}, 404)
        assert ok(room + "/archive", b, {})["state"] == "archived"
        assert ok(room + "/archive", a, {})["state"] == "archived"
        assert ok(room + "/entries", a, {"body": "归档以后", "operationId": uuid4().hex}, 409)["error"] == "archived"
        assert len(ok(room + "/messages", a)["messages"]) == 3

        assert ok(exchange + "/match", c, {"mood": "calm"})["state"] == "queued"
        assert ok(exchange + "/match", d, {"mood": "tired"})["state"] == "queued"
        assert ok(exchange + "/match", d, method="DELETE")["state"] == "idle"
        assert ok(exchange + "/match", c)["state"] == "queued"
        with ThreadPoolExecutor(max_workers=2) as workers:
            list(workers.map(lambda t: ok(exchange + "/match", t, {"mood": "calm"}), (d, e)))
        matches = [(t, ok(exchange + "/match", t)) for t in (c, d, e)]
        paired = [(t, m) for t, m in matches if m["state"] == "matched"]
        assert len(paired) == 2 and paired[0][1]["bookId"] == paired[1][1]["bookId"]
        anonymous = exchange + "/" + paired[0][1]["bookId"]
        for t, _ in paired:
            details = ok(anonymous + "/messages", t)["book"]
            assert details["mode"] == "anonymous" and "invite" not in details and "partnerId" not in details
        with sqlite3.connect(root / "data/exchange.sqlite") as db:
            assert db.execute("select count(*) from books where mode='anonymous'").fetchone()[0] == 1
            assert db.execute("select count(*) from guests where token_hash=?", (a,)).fetchone()[0] == 0
    with server():
        assert len(ok(room + "/messages", a)["messages"]) == 3
        for t, _ in paired:
            assert ok(exchange + "/match", t)["bookId"] == paired[0][1]["bookId"]
    print("PASS: clock, Bearer, invite race, turn and idempotency, cursor, notes, archive, anonymous race, restart")

if __name__ == "__main__":
    try:
        verify()
    except BaseException:
        print((root / "server.log").read_text(), file=sys.stderr)
        raise
    finally:
        shutil.rmtree(root)
