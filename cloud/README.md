# Pulse Cloud

[Download Pulse](https://pulse-benchmark.labspool.workers.dev/) · [Service status](https://pulse-benchmark.labspool.workers.dev/health) · [Release checksums](https://github.com/nano11b/pulse-benchmark/blob/aa0f866938b8e92e56a2bf7ddbf222b7ba066223/Pulse-3.2-SHA256SUMS.txt)

The public Worker serves a download page and signed update feeds. D1 history,
uploads and the member leaderboard require authentication. There is no open
registration. The desktop apps stay offline until configured.

## Connect to the public updater

Check the [verification key](https://github.com/nano11b/pulse-benchmark/blob/aa0f866938b8e92e56a2bf7ddbf222b7ba066223/Pulse-update-key.txt)
on GitHub before enabling updates. These commands affect the current shell.
They do not send your benchmark results or install anything.

In PowerShell from the extracted Windows ZIP, run

```powershell
$env:PULSE_URL = "https://pulse-benchmark.labspool.workers.dev"
$env:PULSE_UPDATE_KEY = "f3ba592bbf20945bcae410075abcd06d12ee0a61abc969d1a86c8ff65e51a956"
.\pulse-cloud.exe check
```

On Debian, run

```sh
export PULSE_URL=https://pulse-benchmark.labspool.workers.dev
export PULSE_UPDATE_KEY=f3ba592bbf20945bcae410075abcd06d12ee0a61abc969d1a86c8ff65e51a956
pulse-cloud check
```

Set `PULSE_AUTO_UPDATE=1` in the same shell before launching
`Pulse-online.cmd` or `pulse-benchmark` for automatic checks and verified
downloads. Use the full ZIP for the Windows helper and launcher. A member
token is only needed for results features. Keep tokens private and remove
them from your environment before switching service origins.

## Build the helper

Use Go 1.23+ in `cloud/client`. The helper has no external Go dependencies.

```sh
mkdir -p ../../build
go test ./...
CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o ../../build/pulse-cloud .
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o ../../build/pulse-cloud.exe .
```

## Start a local service

Use Node 22+ and npm. From `cloud/` run

```sh
npm ci
npm test
umask 077
test -f .dev.vars || printf 'PULSE_RESULTS_TOKEN=%s\n' "$(openssl rand -hex 32)" >.dev.vars
npx wrangler d1 execute pulse-results --local --file=schema.sql
npm run dev -- --ip 127.0.0.1 --port 8787
```

Run client commands from a second shell. The helper accepts HTTPS origins
or HTTP on localhost, 127.0.0.1 and ::1. It rejects redirects. Do not send
credentials over a non-local plain HTTP connection.

## Original owner uploads

Set `PULSE_URL` and a random `PULSE_RESULTS_TOKEN` with at least 32 characters
only on your own devices. Keep the token out of source, executables, distributed
archives and shell history. It grants read, write and delete access to every
result on the original owner-only API. Never distribute it to app users.

For a local trial in `cloud/`, use the generated .dev.vars and an original suite
CSV exported from Results on the same platform as the client.

```sh
export PULSE_URL=http://127.0.0.1:8787
set -a; . ./.dev.vars; set +a
../build/pulse-cloud preview /path/to/results.csv
../build/pulse-cloud upload /path/to/results.csv
../build/pulse-cloud list
../build/pulse-cloud delete RUN_UUID
```

Preview is offline. Upload is always explicit. The four transmitted fields
are the client version and platform, run profile and a 12-position array
of medians, with null for missing values. The order follows the Results table.
Server time and an ID are added. There are no file paths, CPU/GPU names or
raw samples in the payload. A deployed provider would also see network
metadata. Data remains in D1 until deleted. List returns the latest 100.
This original upload route is owner-only and separate from synchronized history.

## Private history and member comparisons

Use a fresh, random token for each member. The owner credential also works
for this API. To create a test guest in a new local setup, append this line
once from Bash in `cloud/` and restart Wrangler. Keep .dev.vars private.

```sh
printf 'PULSE_MEMBERS=\x27{"guest":"%s"}\x27\n' "$(openssl rand -hex 32)" >> .dev.vars
```

The Worker accepts `PULSE_MEMBERS` as a secret JSON object mapping stable
account names to distinct random tokens of at least 32 characters. Use unique
names of 1–40 ASCII letters, digits, underscores or hyphens. The name
`owner` is reserved. Never reassign a name to another person. Give each
client only their own token as `PULSE_RESULTS_TOKEN` and the service origin
as `PULSE_URL`. The Worker operator has database access. This setup is for a
small trusted group and does not provide public registration.

After setting those variables, start Pulse and choose **History → Sync history**.
It reads up to 20 saved desktop runs. The helper sends medians, profile,
platform, helper version and local run timestamp without timezone. Names,
paths, worker counts, drive health and raw samples stay local. Repeating a
sync deduplicates identical summaries. All private summaries download to
`pulse-history.json` in the desktop history directory, separate from local
scoring. Sync does not reconstruct missing samples or replace references.

The following examples assume `pulse-cloud` is on PATH. On Windows use
`.\pulse-cloud.exe` in PowerShell from the extracted folder. Replace RUN_ID
with the 64-character ID shown by `history`.

```sh
pulse-cloud sync
pulse-cloud history
pulse-cloud history RUN_ID
pulse-cloud share RUN_ID 1 "Example CPU"
pulse-cloud board 1 Quick
pulse-cloud hide RUN_ID
pulse-cloud forget RUN_ID
```

- `sync DIRECTORY` uses only the regular CSV files in that directory and
  replaces its `pulse-history.json`. Choose a dedicated folder of completed
  suite CSVs from the same platform. An empty folder only downloads. Both
  sync modes label summaries with the syncing helper's platform and version.
- `share` explicitly exposes one selected median, the model label you type,
  test, platform, version and profile to other members. Use a generic model
  name with no personal information. Re-sharing replaces your prior entry
  for that test, platform, version and profile. Boards show the top 100
  self-reported results for the client's platform and version. They are
  unverified and cannot be used to infer population percentiles.
- Tests 1–12 follow Results order. They are single thread, multi-thread,
  integer mix, shader compute, RAM read, write, copy, latency, sequential
  read, sequential write, 4 KiB read and 4 KiB write. Lower latency ranks
  higher. Choose Quick or Extended with matching capitalization.
- `hide` removes all shares for the run. `forget` deletes the remote private
  summary and its shares. Local copies remain. Syncing the original run
  again recreates its private record. It never reshares it automatically.

### Local verification

Use an empty local development database with the test guest above. Build
the helper first. With Wrangler running on loopback, in `cloud/` run

```sh
sh local-test.sh
(set -a; . ./.dev.vars; set +a; python3 community-test.py)
```

The tests exercise both APIs using synthetic values. Set PORT if using a port
other than 8787.

## Signed update feed

Keep the publisher seed on a trusted build machine outside the repository,
the assets folder and the client devices. Back it up privately. In `cloud/`
the following creates a new seed once and prints the public key. Use the same
seed for later updates.

```sh
../build/pulse-cloud keygen ~/pulse-release.seed
../build/pulse-cloud sign ~/pulse-release.seed linux-amd64 3.2.0 ../build/pulse-benchmark_3.2.0-1_amd64.deb public
../build/pulse-cloud sign ~/pulse-release.seed windows-amd64 3.2.0 ../Pulse-3.2.exe public
```

The command writes a platform-specific manifest and artifact under
`public/v1/updates`. Only publish genuine release files. Set the three-part
version to the actual build version. Bump the client version in main.go
when packaging a new release. The per-file limit is 24 MiB. Restart local
Wrangler after adding new files if needed.

Give clients the public key independently of the Worker. Set `PULSE_UPDATE_KEY`
to its hex text and `PULSE_URL` to the Worker origin. No result token is needed.
Only newer versions for the client's platform are accepted. The Ed25519
signature covers platform, version, byte length and SHA-256. Downloads are
verified before being moved to the user's cache. Unsigned or modified files
fail verification. The signature protects the feed. It is separate from
Windows Authenticode or a Debian archive signature.

- `pulse-cloud check` checks for a newer signed manifest.
- `pulse-cloud update` stages a verified download and prints its path.
- `pulse-cloud install` opens the staged Debian package in the desktop installer
  or starts the new portable Windows executable alongside the original.
  If your desktop lacks a package handler, run `sudo apt install /absolute/path/to/pulse.deb`
  with the verified path. No background elevation or silent system installation.
- Set `PULSE_AUTO_UPDATE=1` to check and download automatically on Debian GUI
  startup or when using the Windows Pulse-online.cmd launcher. The launcher prompts before starting a verified update. Direct Windows
  executable launches and headless benchmark runs stay offline. The current
  executable is preserved for rollback. The Windows feed carries the app
  executable only. Use the full ZIP for the matching helper and launcher.

## Deploy your own public Worker

The production bundle serves the signed manifests in `release.js` and
streams the exact GitHub artifacts pinned in `homepage.js`. It never forwards
client headers or query parameters to GitHub. The local Wrangler configuration
uses a separate Static Assets binding for testing future signed releases.
The two modes use the same authentication and database schema.

Use the Cloudflare dashboard or authenticated Wrangler to create a D1
database named `pulse-results`. In `cloud/`, run the following commands
after installing dependencies and setting `PULSE_D1_ID` to your database UUID.
Choose a unique Worker name in wrangler.jsonc for a separate deployment.

```sh
node production.mjs
npx wrangler deploy --dry-run --config wrangler.production.json
npx wrangler d1 execute pulse-results --remote --config wrangler.production.json --file=schema.sql
npx wrangler deploy --config wrangler.production.json
npx wrangler secret put PULSE_RESULTS_TOKEN --config wrangler.production.json
```

Set the owner secret once through the secure prompt, using a new random value.
Never reuse local development credentials. Add the optional `PULSE_MEMBERS`
secret the same way. Deployments preserve existing secrets. Keep
`wrangler.production.json` local. The rate limiter allows 120 requests to
private routes per minute per client IP at each Cloudflare location. The
Worker samples operational logs and traces. No application logs contain
request bodies or credentials.

For a new release, sign both artifacts with the publisher seed, verify the
downloads by SHA-256, then update the pinned GitHub commit, filenames,
version labels and both signed manifest objects before redeploying. Keep
the original signing seed backed up privately. Verify both public URLs
against the signed hashes after a release. The `/health` route checks Worker
liveness only. Use an authenticated `pulse-cloud history` to check D1.
