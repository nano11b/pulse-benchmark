"""Exercise private encrypted auto-save against local Wrangler using isolated profiles."""

import json
import os
from pathlib import Path
import subprocess
import tempfile

client = Path(__file__).resolve().parents[1] / "build/pulse-cloud-test"
url = "http://127.0.0.1:" + str(int(os.environ.get("PORT", 8787)))


def run(profile, *args, data=None, ok=True):
    result = subprocess.run(
        [client, *args],
        input=data,
        capture_output=True,
        text=True,
        env={**os.environ, "PULSE_URL": url, "XDG_CONFIG_HOME": str(profile)},
    )
    assert (result.returncode == 0) == ok, (args, result.stderr)
    return result.stdout


with tempfile.TemporaryDirectory() as root:
    a, b = Path(root) / "userA", Path(root) / "userB"
    assert run(a, "autosave", "status") == "off"
    run(a, "store", "orbit", data="{}", ok=False)
    assert not a.exists()
    for profile in [a, b]:
        run(profile, "autosave", "on")
        assert run(profile, "autosave", "status") == "on"
    for i in range(21):
        run(a, "store", "orbit", data=json.dumps({"sample": i}))
    run(a, "store", "orbit", data=json.dumps({"sample": 20}))
    results = json.loads(run(a, "recall", "orbit"))
    assert (
        len(results) == 20 and results[0]["sample"] == 20 and results[-1]["sample"] == 1
    )
    assert json.loads(run(b, "recall", "orbit")) == []
    assert json.loads(run(a, "recall", "stress")) == []
    assert sorted(f.name for f in a.rglob("*") if f.is_file()) == [
        "autosave",
        "device.key",
    ]
    run(a, "autosave", "off")
    run(a, "store", "orbit", data="{}", ok=False)
    run(a, "autosave", "on")
    assert json.loads(run(a, "recall", "orbit")) == results
    run(a, "erase-cloud", "orbit")
    assert json.loads(run(a, "recall", "orbit")) == []
    print(
        "Consent, restart, isolation, deduplication, retention, removal and opt-out passed"
    )
