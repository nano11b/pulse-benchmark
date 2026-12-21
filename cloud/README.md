# Optional Pulse Cloud

Local-first setup for a single owner. The included Worker uses Cloudflare
Static Assets for downloads and D1 for private results. No service URL, real
database ID, credentials or signing keys are bundled. No telemetry is sent
by default. This is a local development configuration, not a live service.

## Build the helper

Use Go 1.23+ in `cloud/client`. The helper has no external Go dependencies.

```sh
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

## Private results

Set `PULSE_URL` and a random `PULSE_RESULTS_TOKEN` with at least 32 characters
only on your own devices. Keep the token out of source, executables, distributed
archives and shell history. It grants read, write and delete access to every
result in this single-owner database. Never distribute it to app users.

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
Public scoreboards and multi-user logins are outside this service's scope.

## Signed update feed

Keep the publisher seed on a trusted build machine outside the repository,
the assets folder and the client devices. Back it up privately. In `cloud/`
the following creates a new seed once and prints the public key. Use the same
seed for later updates.

```sh
../build/pulse-cloud keygen ~/pulse-release.seed
../build/pulse-cloud sign ~/pulse-release.seed linux-amd64 3.1.0 ../build/pulse-benchmark_3.1.0-1_amd64.deb public
../build/pulse-cloud sign ~/pulse-release.seed windows-amd64 3.1.0 ../Pulse-3.1.exe public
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
  executable is preserved for rollback.

## Future hosting

To go live later, provision a D1 database and replace the placeholder
database_id in wrangler.jsonc. Apply schema.sql to that database and store
PULSE_RESULTS_TOKEN as a Worker secret. Configure access restrictions and
rate limits appropriate for your account before deploying the Worker and
signed assets. Use the resulting HTTPS origin for clients. Never use a test
signing key or a development token in production.
