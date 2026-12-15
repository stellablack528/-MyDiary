"""Privacy integration checks. Install Python cryptography to generate the due-key fixture."""
from datetime import datetime, timedelta, timezone
import hashlib
import json
import secrets
import sqlite3
from uuid import uuid4

from cryptography.hazmat.primitives.ciphers.aead import AESGCM

from test_exchange import config, exchange, guest, ok, root, server, shutil

shanghai = timezone(timedelta(hours=8))


def capsule_checks():
    future = (datetime.now(shanghai) + timedelta(days=40)).date()
    midnight = int(datetime.combine(future, datetime.min.time(), shanghai).timestamp())
    capsule = f"/capsules/{uuid4().hex}"
    payload = {"unlockOn": future.isoformat(), "key": secrets.token_hex(32), "claim": secrets.token_hex(32)}
    endpoint = capsule + "/release"
    with server():
        assert ok(capsule + "/seal", data=payload, code=201)["unlockAt"] == midnight
        assert ok(capsule + "/seal", data=payload)["unlockAt"] == midnight
        assert ok(capsule + "/seal", data={**payload, "key": secrets.token_hex(32)}, code=409)["error"] == "capsule_conflict"
        assert ok(capsule + "/seal", data={**payload, "unlockOn": "2028-02-30"}, code=400)["error"] == "invalid_capsule_date"
        assert ok(endpoint, data={"claim": secrets.token_hex(32)}, code=404)["error"] == "capsule_not_found"
        assert ok(endpoint, data={"claim": payload["claim"]}, code=423) == {"error": "capsule_locked"}

        key_file = root / "data/exchange.sqlite.capsule-key"
        assert key_file.stat().st_mode & 0o077 == 0
        master = key_file.read_bytes()
        assert len(master) == 32
        claim_hash = hashlib.sha256(payload["claim"].encode()).hexdigest()
        capsule_id = capsule.rsplit("/", 1)[1]
        with sqlite3.connect(root / "data/exchange.sqlite") as db:
            row = db.execute("SELECT claim_hash, wrapped_key FROM capsule_keys WHERE id=?", (capsule_id,)).fetchone()
            assert row[0] == claim_hash and row[0] != payload["claim"]
            assert payload["key"] not in row[1]
            wrapped = bytes.fromhex(row[1])
            context = f"soulharbor:capsule-key:v1:{capsule_id}:{claim_hash}:{midnight}".encode()
            assert AESGCM(master).decrypt(wrapped[:12], wrapped[12:], context).hex() == payload["key"]

            # A test fixture already due in real time, encrypted exactly like a legitimate vault record.
            due_id, due_claim = uuid4().hex, secrets.token_hex(32)
            due_at = int((datetime.now(timezone.utc) - timedelta(days=1)).timestamp())
            due_key = secrets.token_bytes(32)
            due_hash = hashlib.sha256(due_claim.encode()).hexdigest()
            nonce = secrets.token_bytes(12)
            context = f"soulharbor:capsule-key:v1:{due_id}:{due_hash}:{due_at}".encode()
            packed = nonce + AESGCM(master).encrypt(nonce, due_key, context)
            db.execute("INSERT INTO capsule_keys VALUES (?, ?, ?, ?)", (due_id, due_hash, due_at, packed.hex()))
    with server():
        released = ok(f"/capsules/{due_id}/release", data={"claim": due_claim})
        assert released["key"] == due_key.hex() and released["utcMs"] >= due_at * 1000
        assert ok(endpoint, data={"claim": payload["claim"]}, code=423) == {"error": "capsule_locked"}
        # The authenticated key envelope binds the authority date and the claim hash.
        with sqlite3.connect(root / "data/exchange.sqlite") as db:
            db.execute("UPDATE capsule_keys SET unlock_at = unlock_at - 1 WHERE id=?", (due_id,))
        assert ok(f"/capsules/{due_id}/release", data={"claim": due_claim}, code=500) == {"error": "server_error"}


def moderation_checks():
    dictionary = root / "test-words.txt"
    dictionary.write_text("\ufeff  # comments and BOM\n  代刷流水  \r\nabcx\nbc\n", encoding="utf-8")
    config["anonymous_word_file"] = dictionary.name
    (root / "config.json").write_text(json.dumps(config))
    with server():
        a, b = guest(), guest()
        assert ok(exchange + "/match", a, {"mood": "calm"})["state"] == "queued"
        book = ok(exchange + "/match", b, {"mood": "calm"})["bookId"]
        route = f"{exchange}/{book}"
        for phrase in ("测试代刷流水测试", "starts with ABC then stops"):
            draft = {"body": phrase, "operationId": uuid4().hex}
            assert ok(route + "/entries", a, draft, code=422)["error"] == "anonymous_content_blocked"
        note = {"bookId": book, "body": "代刷流水", "color": "cream", "operationId": uuid4().hex}
        assert ok(exchange + "/notes", a, note, code=422)["error"] == "anonymous_content_blocked"
        feed = ok(route + "/messages", a)
        assert len(feed["messages"]) == 0 and feed["book"]["myTurn"]
        accepted = {"body": "这是一封普通的来信", "operationId": uuid4().hex}
        message = ok(route + "/entries", a, accepted, code=201)["id"]

        invitation = ok(exchange + "/create", a, {}, code=201)
        ok(exchange + "/join", b, {"code": invitation["invite"]})
        friend = f"{exchange}/{invitation['id']}"
        ok(friend + "/entries", a, {"body": "代刷流水", "operationId": uuid4().hex}, code=201)
    with dictionary.open("a", encoding="utf-8") as words:
        words.write("普通的来信\n")
    with server():
        assert ok(route + "/entries", a, accepted)["id"] == message
        assert len(ok(route + "/messages", b)["messages"]) == 1


if __name__ == "__main__":
    try:
        capsule_checks()
        moderation_checks()
        print("PASS: escrow idempotency, release time, independent claim, at-rest key wrapping, AC failure links, anonymous scope")
    finally:
        shutil.rmtree(root)
