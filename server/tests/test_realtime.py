"""Run with Python 3 and websockets >= 14 against a built SoulHarbor server."""
import json
from uuid import uuid4

from websockets.exceptions import InvalidStatus
from websockets.sync.client import connect

from test_exchange import exchange, guest, ok, port, root, server, shutil

url = f"ws://127.0.0.1:{port}/api/v1/exchange/events"


def events(token=None):
    headers = {"Authorization": f"Bearer {token}"} if token else {}
    return connect(url, additional_headers=headers, open_timeout=3, close_timeout=1)


def event(socket, **expected):
    actual = json.loads(socket.recv(timeout=3))
    assert all(actual.get(key) == value for key, value in expected.items()), actual
    assert "body" not in actual and "guestId" not in actual
    return actual


def quiet(socket):
    try:
        raise AssertionError(f"Unexpected realtime event: {socket.recv(timeout=0.25)}")
    except TimeoutError:
        pass


def verify():
    with server():
        for token in (None, "f" * 64):
            try:
                with events(token):
                    raise AssertionError("WebSocket upgraded without a valid guest")
            except InvalidStatus as error:
                assert error.response.status_code == 401
        a, b, outsider = guest(), guest(), guest()
        book = ok(exchange + "/create", a, {}, 201)
        book_id = book["id"]
        room = f"{exchange}/{book_id}"
        with events(a) as owner, events(b) as partner, events(b) as another_device, events(outsider) as other:
            assert owner.ping(b"health").wait(2)
            nonce = uuid4().hex
            owner.send(json.dumps({"type": "ping", "nonce": nonce}))
            event(owner, type="pong", nonce=nonce)
            ok(exchange + "/join", b, {"code": book["invite"]})
            for socket in (owner, partner, another_device):
                event(socket, type="changed", bookId=book_id)
            other.send(json.dumps({"type": "typing", "bookId": book_id}))
            quiet(owner)
            quiet(partner)
            owner.send(json.dumps({"type": "typing", "bookId": book_id}))
            for socket in (partner, another_device):
                event(socket, type="typing", bookId=book_id)
            quiet(owner)
            quiet(other)

            letter = {"body": "This body stays in HTTP", "operationId": uuid4().hex}
            first = ok(room + "/entries", a, letter, 201)["id"]
            event(owner, type="changed", messageId=first, incoming=False)
            for socket in (partner, another_device):
                event(socket, type="changed", kind="entry", messageId=first, incoming=True)
            assert ok(room + "/entries", a, letter)["id"] == first
            quiet(partner)
            assert ok(exchange + "/books", b)["books"][0]["latestIncomingEntryId"] == first
            assert ok(room + "/messages", a)["messages"][0]["operationId"] == letter["operationId"]
            assert "operationId" not in ok(room + "/messages", b)["messages"][0]

            partner.close()
            note = {"bookId": book_id, "body": "A note", "color": "sage", "operationId": uuid4().hex}
            second = ok(exchange + "/notes", a, note, 201)["id"]
            event(another_device, type="changed", kind="note", messageId=second)
            quiet(other)
            with events(b) as reconnected:
                missed = ok(f"{room}/messages?after={first}", b)
                assert [m["id"] for m in missed["messages"]] == [second]
                ok(room + "/archive", a, {})
                event(reconnected, type="changed", bookId=book_id)
        with events(a) as owner, events(b) as partner:
            assert ok(exchange + "/match", a, {"mood": "calm"})["state"] == "queued"
            match = ok(exchange + "/match", b, {"mood": "calm"})
            event(owner, type="changed", bookId=match["bookId"])
            event(partner, type="changed", bookId=match["bookId"])
    print("PASS: WebSocket auth, heartbeat, membership, typing, multi-device fanout, dedup, cursor recovery, matching")


if __name__ == "__main__":
    try:
        verify()
    finally:
        shutil.rmtree(root)
