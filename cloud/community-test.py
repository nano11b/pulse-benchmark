"""Local Wrangler integration test. Use a fresh development DB and two test accounts."""

import json
import os
from pathlib import Path
import subprocess
import tempfile

client = Path(__file__).resolve().parents[1] / "build/pulse-cloud-test"
url = "http://127.0.0.1:" + str(int(os.environ.get("PORT", 8787)))
owner = os.environ["PULSE_RESULTS_TOKEN"]
guest = json.loads(os.environ["PULSE_MEMBERS"])["guest"]


def run(token, *args, ok=True):
    p = subprocess.run(
        [client, *args],
        text=True,
        capture_output=True,
        env={**os.environ, "PULSE_URL": url, "PULSE_RESULTS_TOKEN": token},
    )
    assert (p.returncode == 0) == ok, (args, p.stderr)
    return p.stdout if ok else p.stderr


def sync(token, folder):
    run(token, "sync", folder)
    assert not (folder / "pulse-history.json").exists()
    return [{"id": line.split()[-1]} for line in run(token, "history").splitlines()]


with tempfile.TemporaryDirectory() as d:
    root = Path(d)
    uploads = []
    try:
        assert "401" in run("X" * 40, "board", "8", "Quick", ok=False)
        for token, value in ((owner, 90), (guest, 70)):
            assert sync(token, root) == []
            file = root / "export.csv"
            file.write_text(
                "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume\n"
                f"2026-03-12T08:05:05,Memory,Latency,ns,{value},{value},,,OK,4,Quick,PRIVATE_CPU,PRIVATE_GPU,PRIVATE_VOLUME\n"
            )
            rows = sync(token, root)
            assert len(rows) == 1 and "PRIVATE" not in str(rows)
            uploads.append((token, rows[0]["id"]))
            assert sync(token, root) == rows
            file.unlink()
            assert sync(token, root) == rows
        a, b = [item[1] for item in uploads]
        assert "Latency" in run(owner, "history", a)
        assert "unknown history ID" in run(guest, "history", a, ok=False)
        assert "No shared" in run(owner, "board", "8", "Quick")
        assert "404" in run(guest, "share", a, "8", "Test", ok=False)
        assert "400" in run(owner, "share", a, "2", "Test", ok=False)
        run(owner, "share", a, "8", "Memory A")
        run(guest, "share", b, "8", "Memory B")
        board = run(owner, "board", "8", "Quick")
        assert board.index("Memory B") < board.index("Memory A") and "(yours)" in board
        assert a not in board and b not in board
        assert "No shared" in run(owner, "board", "8", "Extended")
        run(guest, "hide", b)
        assert "Memory B" not in run(owner, "board", "8", "Quick")
        assert sync(guest, root)[0]["id"] == b
        run(owner, "forget", a)
        assert "No shared" in run(guest, "board", "8", "Quick")
        assert sync(owner, root) == []
        print(
            "Local history, account isolation, ranking, unsharing and deletion passed."
        )
    finally:
        for token, ident in uploads:
            run(token, "forget", ident)
