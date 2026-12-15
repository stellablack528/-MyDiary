#!/usr/bin/env python3
"""Run the two exchange workloads against a disposable local Drogon server."""

import argparse
from contextlib import contextmanager
from hashlib import sha256
import json
from pathlib import Path
import secrets
import shutil
import socket
import sqlite3
import subprocess
import tempfile
import time
from urllib.error import URLError
from urllib.request import urlopen
from uuid import uuid4

EXCHANGE = "/api/v1/exchange"
LETTERS_PER_BOOK = 16
LETTER = "A small moment from today. " * 9 + "Warmly."


@contextmanager
def start_server(binary, root):
    config = json.loads(binary.with_name("config.json").read_text(encoding="utf-8"))
    with socket.socket() as sock:
        sock.bind(("127.0.0.1", 0))
        port = sock.getsockname()[1]
    config["listeners"] = [{"address": "127.0.0.1", "port": port, "https": False}]
    config["db_clients"][0]["filename"] = "data/benchmark.sqlite"
    config.pop("capsule_master_key_file", None)
    config.pop("anonymous_word_file", None)
    path = root / "config.json"
    path.write_text(json.dumps(config), encoding="utf-8")
    shutil.copyfile(binary.with_name("schema.sql"), root / "schema.sql")

    origin = f"http://127.0.0.1:{port}"
    log_path = root / "server.log"
    with log_path.open("w", encoding="utf-8") as log:
        process = subprocess.Popen([binary, path], cwd=root, stdout=log, stderr=log)
        try:
            for _ in range(120):
                if process.poll() is not None:
                    raise RuntimeError("Drogon stopped before it became ready")
                try:
                    with urlopen(origin + "/api/v1/time", timeout=0.5) as response:
                        json.load(response)["utcMs"]
                    break
                except (URLError, TimeoutError):
                    time.sleep(0.05)
            else:
                raise RuntimeError("Drogon startup timed out")
            yield origin, root / config["db_clients"][0]["filename"]
        except Exception:
            log.flush()
            if content := log_path.read_text(encoding="utf-8", errors="replace"):
                print(content[-4000:], end="")
            raise
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait(timeout=5)


def seed_guests(db, count):
    guests = [(uuid4().hex, secrets.token_hex(32)) for _ in range(count)]
    db.executemany("INSERT INTO guests (id, token_hash, expires_at) VALUES (?, ?, unixepoch() + 3600)",
                   ((guest, sha256(token.encode()).hexdigest()) for guest, token in guests))
    return guests


def match_jobs(db, count, workers):
    lanes = [[] for _ in range(workers)]
    for index, (_, token) in enumerate(seed_guests(db, count)):
        lanes[index % workers].append(
            {"path": f"{EXCHANGE}/match", "token": token, "body": {"mood": "calm"}, "status": 200})
    return lanes


def letter_jobs(db, count, workers):
    lanes = [[] for _ in range(workers)]
    books = count // LETTERS_PER_BOOK
    people = iter(seed_guests(db, books * 2))
    for index in range(books):
        owner, owner_token = next(people)
        partner, partner_token = next(people)
        book = uuid4().hex
        db.execute("INSERT INTO books (id, owner_id, partner_id, turn_id, mode, mood) "
                   "VALUES (?, ?, ?, ?, 'anonymous', 'calm')", (book, owner, partner, owner))
        lane = lanes[index % workers]
        for turn in range(LETTERS_PER_BOOK):
            lane.append({"path": f"{EXCHANGE}/{book}/entries", "status": 201,
                         "token": partner_token if turn % 2 else owner_token,
                         "body": {"body": LETTER, "operationId": uuid4().hex}})
    return lanes


def verify_match(db, count):
    matched, books = db.execute("SELECT COUNT(book_id), COUNT(DISTINCT book_id) FROM match_queue").fetchone()
    valid = db.execute(
        "SELECT COUNT(*) FROM books b JOIN match_queue owner ON owner.guest_id = b.owner_id "
        "JOIN match_queue partner ON partner.guest_id = b.partner_id "
        "WHERE b.mode = 'anonymous' AND owner.book_id = b.id AND partner.book_id = b.id").fetchone()[0]
    if matched != count or books != count // 2 or valid != books:
        raise RuntimeError(f"Match verification failed: guests={matched}, rooms={books}, valid={valid}")


def verify_letters(db, count):
    entries = db.execute("SELECT COUNT(*) FROM messages WHERE kind = 'entry'").fetchone()[0]
    mismatches = db.execute(
        "SELECT COUNT(*) FROM ("
        "  SELECT b.owner_id, b.partner_id, b.turn_id, m.guest_id, "
        "    ROW_NUMBER() OVER (PARTITION BY b.id ORDER BY m.id) AS turn "
        "  FROM books b JOIN messages m ON m.book_id = b.id"
        ") WHERE turn_id != owner_id OR guest_id != CASE WHEN turn % 2 = 1 THEN owner_id ELSE partner_id END"
    ).fetchone()[0]
    incomplete = db.execute(
        "SELECT COUNT(*) FROM books b WHERE (SELECT COUNT(*) FROM messages WHERE book_id = b.id) != ?",
        (LETTERS_PER_BOOK,)).fetchone()[0]
    if entries != count or mismatches or incomplete:
        raise RuntimeError(f"Delivery verification failed: entries={entries}, invalid turns={mismatches}, "
                           f"incomplete rooms={incomplete}")


def measure(args, scenario, count, workers, run):
    seed, verify = (match_jobs, verify_match) if scenario == "match" else (letter_jobs, verify_letters)
    with tempfile.TemporaryDirectory(prefix="soulharbor-bench-") as temporary:
        root = Path(temporary)
        with start_server(args.server, root) as (origin, database):
            with sqlite3.connect(database) as db:
                lanes = seed(db, count, workers)
            jobs = root / "jobs.json"
            jobs.write_text(json.dumps(lanes, separators=(",", ":")), encoding="utf-8")
            result = subprocess.run([args.loadgen, origin, jobs], check=False, text=True,
                                    stdout=subprocess.PIPE, cwd=root, timeout=180)
            try:
                report = json.loads(result.stdout)
            except json.JSONDecodeError as error:
                raise RuntimeError(f"{scenario} load generator did not report JSON "
                                   f"(exit {result.returncode}): {result.stdout[-1000:]}") from error
            if result.returncode or report["ok"] != count or report["errors"]:
                raise RuntimeError(f"{scenario} load failed: {report}")
            with sqlite3.connect(database) as db:
                verify(db, count)
            return {"scenario": scenario, "concurrency": workers, "run": run, **report}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--server", required=True, type=lambda path: Path(path).resolve())
    parser.add_argument("--loadgen", required=True, type=lambda path: Path(path).resolve())
    parser.add_argument("--workers", nargs="+", type=int, default=[1, 8, 32])
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--match-requests", type=int, default=12000)
    parser.add_argument("--entry-requests", type=int, default=32768)
    args = parser.parse_args()
    if not 1 <= args.runs <= 10 or any(value < 1 or value > 128 for value in args.workers):
        parser.error("use 1 to 10 runs and 1 to 128 concurrent clients")
    if not max(args.workers) <= args.match_requests <= 16384 or args.match_requests % 2:
        parser.error("match requests must be even, no fewer than the workers, and at most 16384")
    if (args.entry_requests < max(args.workers) * LETTERS_PER_BOOK or
            args.entry_requests % LETTERS_PER_BOOK):
        parser.error(f"entry requests must fill books of {LETTERS_PER_BOOK} turns, with at least one book per worker")
    for run in range(1, args.runs + 1):
        for workers in args.workers:
            for scenario, count in (("match", args.match_requests), ("entries", args.entry_requests)):
                print(json.dumps(measure(args, scenario, count, workers, run)), flush=True)


if __name__ == "__main__":
    main()
