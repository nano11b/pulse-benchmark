CREATE TABLE IF NOT EXISTS runs (
  id TEXT PRIMARY KEY,
  created INTEGER NOT NULL,
  body TEXT NOT NULL
);
CREATE INDEX IF NOT EXISTS runs_by_date ON runs(created DESC);

-- Separate namespaces keep v1 owner-only uploads private.
CREATE TABLE IF NOT EXISTS history (
  account TEXT NOT NULL,
  id TEXT NOT NULL,
  recorded TEXT NOT NULL,
  body TEXT NOT NULL,
  PRIMARY KEY(account,id)
);
CREATE TABLE IF NOT EXISTS shared (
  account TEXT NOT NULL,
  run TEXT NOT NULL,
  test INTEGER NOT NULL,
  model TEXT NOT NULL,
  value REAL NOT NULL,
  platform TEXT NOT NULL,
  profile TEXT NOT NULL,
  version TEXT NOT NULL,
  PRIMARY KEY(account,platform,profile,version,test),
  FOREIGN KEY(account,run) REFERENCES history(account,id) ON DELETE CASCADE
);
CREATE INDEX IF NOT EXISTS board ON shared(platform,profile,version,test,value);

-- v3 only stores sealed records. The account is a digest of a device capability.
CREATE TABLE IF NOT EXISTS vault (
  seq INTEGER PRIMARY KEY AUTOINCREMENT,
  account TEXT NOT NULL,
  kind TEXT NOT NULL,
  item TEXT NOT NULL,
  sealed TEXT NOT NULL,
  UNIQUE(account,kind,item)
);
CREATE INDEX IF NOT EXISTS vault_recent ON vault(account,kind,seq DESC);
