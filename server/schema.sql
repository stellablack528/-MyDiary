PRAGMA journal_mode = WAL;
BEGIN IMMEDIATE;

CREATE TABLE IF NOT EXISTS guests (
  id TEXT PRIMARY KEY,
  token_hash TEXT NOT NULL UNIQUE,
  expires_at INTEGER NOT NULL
);

CREATE TABLE IF NOT EXISTS books (
  id TEXT PRIMARY KEY,
  owner_id TEXT NOT NULL REFERENCES guests(id),
  partner_id TEXT REFERENCES guests(id),
  turn_id TEXT NOT NULL REFERENCES guests(id),
  mode TEXT NOT NULL CHECK (mode IN ('friends', 'anonymous')),
  mood TEXT NOT NULL DEFAULT '',
  create_operation_id TEXT,
  invite TEXT UNIQUE,
  invite_until INTEGER,
  archived_at INTEGER,
  created_at INTEGER NOT NULL DEFAULT (unixepoch()),
  UNIQUE (owner_id, create_operation_id),
  CHECK (owner_id <> partner_id),
  CHECK (turn_id = owner_id OR (partner_id IS NOT NULL AND turn_id = partner_id))
);

CREATE INDEX IF NOT EXISTS books_owner ON books(owner_id, created_at);
CREATE INDEX IF NOT EXISTS books_partner ON books(partner_id, created_at);

CREATE TABLE IF NOT EXISTS match_queue (
  guest_id TEXT PRIMARY KEY REFERENCES guests(id),
  mood TEXT NOT NULL,
  queued_at INTEGER NOT NULL,
  book_id TEXT REFERENCES books(id)
);

CREATE INDEX IF NOT EXISTS match_waiting ON match_queue(mood, queued_at) WHERE book_id IS NULL;

CREATE TRIGGER IF NOT EXISTS record_anonymous_match
AFTER INSERT ON books WHEN NEW.mode = 'anonymous'
BEGIN
  UPDATE match_queue SET book_id = NEW.id WHERE guest_id IN (NEW.owner_id, NEW.partner_id);
END;

CREATE TABLE IF NOT EXISTS messages (
  id INTEGER PRIMARY KEY AUTOINCREMENT,
  book_id TEXT NOT NULL REFERENCES books(id),
  guest_id TEXT NOT NULL REFERENCES guests(id),
  operation_id TEXT NOT NULL,
  kind TEXT NOT NULL CHECK (kind IN ('entry', 'note')),
  body TEXT NOT NULL,
  color TEXT NOT NULL DEFAULT '',
  created_at INTEGER NOT NULL DEFAULT (unixepoch()),
  UNIQUE (book_id, guest_id, operation_id)
);

CREATE INDEX IF NOT EXISTS messages_cursor ON messages(book_id, id);

CREATE TRIGGER IF NOT EXISTS advance_exchange_turn
AFTER INSERT ON messages WHEN NEW.kind = 'entry'
BEGIN
  UPDATE books SET turn_id = CASE WHEN owner_id = NEW.guest_id THEN partner_id ELSE owner_id END
    WHERE id = NEW.book_id;
END;

CREATE TABLE IF NOT EXISTS capsule_keys (
  id TEXT PRIMARY KEY,
  claim_hash TEXT NOT NULL,
  unlock_at INTEGER NOT NULL,
  wrapped_key TEXT NOT NULL
);

COMMIT;
