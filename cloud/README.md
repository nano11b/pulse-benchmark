# Pulse Cloud

[Download Pulse](https://pulse-benchmark.labspool.workers.dev/) · [Service status](https://pulse-benchmark.labspool.workers.dev/health)

## Automatic saving in 3.3

Use **Cloud off** in the top bar and confirm once. **Cloud on** turns the
feature off. The following helper commands also work from a terminal. On
Windows, use `.\pulse-cloud.exe` from the ZIP directory.

```sh
pulse-cloud autosave status
pulse-cloud autosave on
pulse-cloud autosave off
```

Opt-in applies to future completed runs for the current OS user. It does
not upload previous results. The app restores suites at launch and through
History. Use `pulse-cloud recall orbit` or `pulse-cloud recall stress` to
inspect the encrypted summaries after local decryption. Each type retains
20 entries. To permanently clear remote records while enabled, use
`pulse-cloud erase-cloud suite`, `pulse-cloud erase-cloud orbit` or
`pulse-cloud erase-cloud stress`. Exit and reopen to clear in-memory history.
Turning auto-save off leaves existing remote data and the local key intact.

Pulse generates a random device secret on opt-in and derives separate
authentication, identity and AES-256-GCM encryption keys. The app stores
the key and consent flag under %APPDATA%\PulseBenchmark on Windows
(DPAPI-protected key) or ~/.config/PulseBenchmark on Linux (user-only file,
honors XDG_CONFIG_HOME). Losing the key means losing access to the data.
No account setup or shared credentials are needed. Other devices have
separate histories. References are session-only. Existing local reports
from older versions are left alone. There are no local result exports.

Cloudflare receives encrypted data, a device capability over HTTPS,
record identifiers, category and network metadata. The database stores
a digest of the capability. Records include time, hardware and benchmark
measurements inside the encrypted payload. No private results are posted
to a leaderboard. A failed upload stays in memory for the session with no
disk queue. D1 access for the original owner and member APIs remains separate.

## Check for updates

Run `pulse-cloud check`. The official client pins
`https://pulse-benchmark.labspool.workers.dev` and the
[public key](https://github.com/nano11b/pulse-benchmark/blob/aa0f866938b8e92e56a2bf7ddbf222b7ba066223/Pulse-update-key.txt).
Changing PULSE_URL or PULSE_UPDATE_KEY cannot redirect the production
helper. The private signing seed belongs only on the publisher's machine.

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

For local tests, build `make build/pulse-cloud-test` from the repository
root. Only that test binary accepts a loopback HTTP endpoint. In `cloud/`
run `npm test` and `python3 vault-test.py`. For legacy compatibility tests
run `sh local-test.sh` and `(set -a; . ./.dev.vars; set +a; python3 community-test.py)`
with a fresh local database. The latter requires PULSE_MEMBERS to be a JSON
object containing a guest key with its own test token.

## Older owner and member APIs

The v1 upload, list and delete commands require an owner PULSE_RESULTS_TOKEN.
The v2 history, sync, share, hide, forget and board commands use an owner or
invited member token. For members, the Worker accepts a PULSE_MEMBERS secret
mapping unique account names to distinct high-entropy random tokens of 32+
characters. Set only the individual token on a member's device. These
commands do not access the encrypted v3 history. `sync DIRECTORY` imports
legacy suite CSVs and no longer writes a local cache. Sharing a legacy result
with `share ID TEST MODEL` is explicit. Only members can read the board.

## Signed update feed

Keep the publisher seed on a trusted build machine outside the repository,
the assets folder and the client devices. Back it up privately. In `cloud/`
the following creates a new seed once and prints the public key. Use the same
seed for later updates.

```sh
../build/pulse-cloud keygen ~/pulse-release.seed
../build/pulse-cloud sign ~/pulse-release.seed linux-amd64 3.3.0 ../build/pulse-benchmark_3.3.0-1_amd64.deb public
../build/pulse-cloud sign ~/pulse-release.seed windows-amd64 3.3.0 ../Pulse-3.3.exe public
```

The command writes a platform-specific manifest and artifact under
`public/v1/updates`. Only publish genuine release files. Set the three-part
version to the actual build version. Bump the client version in main.go
when packaging a new release. The per-file limit is 24 MiB. Restart local
Wrangler after adding new files if needed.

For a private fork, replace production and trustedKey in client/main.go
with your own origin and public key and rebuild both clients.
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
  startup or when using the Windows Pulse-online.cmd launcher. The launcher prompts before starting a verified update. Automatic updates and result saving are independent choices.
  The Windows update executable embeds the matching helper. Use the ZIP
  for the standalone command line tools.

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
