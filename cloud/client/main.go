// Pulse Cloud is optional. Its updater uses a locally trusted public key and
// never transmits the results token while requesting public releases.
package main

import (
	"bytes"
	"crypto/ed25519"
	"crypto/rand"
	"crypto/sha256"
	"encoding/csv"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"math"
	"net/http"
	"net/url"
	"os"
	"os/exec"
	"path/filepath"
	"regexp"
	"runtime"
	"strconv"
	"strings"
	"time"
)

const version = "3.3.0"
const production = "https://pulse-benchmark.labspool.workers.dev"
const trustedKey = "f3ba592bbf20945bcae410075abcd06d12ee0a61abc969d1a86c8ff65e51a956"

// Only test builds permit a loopback service. Shipping clients have no server
// or signing-key overrides.
var development string

func serviceOrigin() string {
	if development == "yes" {
		if base := os.Getenv("PULSE_URL"); endpoint(base) && strings.HasPrefix(base, "http://") {
			return base
		}
	}
	return production
}
func verifyKey() string {
	if serviceOrigin() != production {
		return os.Getenv("PULSE_UPDATE_KEY")
	}
	return trustedKey
}

const maxSize = 24 << 20

var semver = regexp.MustCompile(`^(0|[1-9][0-9]{0,3})\.(0|[1-9][0-9]{0,3})\.(0|[1-9][0-9]{0,3})$`)
var host = runtime.GOOS + "-" + runtime.GOARCH
var artifacts = map[string]string{"linux-amd64": "pulse.deb", "windows-amd64": "Pulse.exe"}
var client = &http.Client{Timeout: 45 * time.Second, CheckRedirect: func(*http.Request, []*http.Request) error { return http.ErrUseLastResponse }}

type Release struct {
	Platform  string `json:"platform"`
	Version   string `json:"version"`
	SHA       string `json:"sha256"`
	Size      int    `json:"size"`
	Signature string `json:"signature"`
}

func (r Release) signed() []byte {
	return []byte(fmt.Sprintf("pulse-v1\n%s\n%s\n%s\n%d\n", r.Platform, r.Version, r.SHA, r.Size))
}
func (r Release) verify(public string) error {
	key, e := hex.DecodeString(public)
	if e != nil || len(key) != ed25519.PublicKeySize {
		return errors.New("invalid update verification key")
	}
	sig, e := hex.DecodeString(r.Signature)
	if e != nil || r.Platform != host || !semver.MatchString(r.Version) || r.Size <= 0 || r.Size > maxSize || !ed25519.Verify(key, r.signed(), sig) {
		return errors.New("invalid release signature or target")
	}
	return nil
}
func newer(a, b string) bool {
	if !semver.MatchString(a) || !semver.MatchString(b) {
		return false
	}
	for i, s := range strings.Split(a, ".") {
		v, _ := strconv.Atoi(s)
		w, _ := strconv.Atoi(strings.Split(b, ".")[i])
		if v != w {
			return v > w
		}
	}
	return false
}
func keygen(file string) error {
	pub, key, e := ed25519.GenerateKey(rand.Reader)
	if e != nil {
		return e
	}
	f, e := os.OpenFile(file, os.O_CREATE|os.O_EXCL|os.O_WRONLY, 0600)
	if e != nil {
		return e
	}
	if _, e = f.Write(key.Seed()); e != nil {
		f.Close()
		return e
	}
	if e = f.Close(); e != nil {
		return e
	}
	fmt.Printf("%x\n", pub)
	return nil
}
func sign(seed, platform, ver, src, dir string) error {
	if !semver.MatchString(ver) || artifacts[platform] == "" {
		return errors.New("invalid version or platform")
	}
	secret, e := os.ReadFile(seed)
	if e != nil || len(secret) != ed25519.SeedSize {
		return errors.New("invalid signing seed")
	}
	data, e := os.ReadFile(src)
	if e != nil {
		return e
	}
	if len(data) == 0 || len(data) > maxSize {
		return errors.New("invalid package size")
	}
	r := Release{platform, ver, fmt.Sprintf("%x", sha256.Sum256(data)), len(data), ""}
	r.Signature = hex.EncodeToString(ed25519.Sign(ed25519.NewKeyFromSeed(secret), r.signed()))
	path := filepath.Join(dir, "v1", "updates", platform)
	if e = os.MkdirAll(path, 0755); e != nil {
		return e
	}
	if e = os.WriteFile(filepath.Join(path, artifacts[platform]), data, 0644); e != nil {
		return e
	}
	j, _ := json.Marshal(r)
	return os.WriteFile(filepath.Join(path, "manifest.json"), j, 0644)
}
func endpoint(base string) bool {
	u, e := url.Parse(base)
	if e != nil || u.Host == "" || u.User != nil || u.RawQuery != "" || u.Fragment != "" || u.Path != "" {
		return false
	}
	return u.Scheme == "https" || u.Scheme == "http" && (u.Hostname() == "127.0.0.1" || u.Hostname() == "::1" || u.Hostname() == "localhost")
}
func request(method, path string, data []byte, private bool, limit int) ([]byte, error) {
	token := ""
	if private {
		token = os.Getenv("PULSE_RESULTS_TOKEN")
		if len(token) < 32 {
			return nil, errors.New("missing private results token")
		}
	}
	return send(method, path, data, token, limit)
}
func send(method, path string, data []byte, token string, limit int) ([]byte, error) {
	base := serviceOrigin()
	req, e := http.NewRequest(method, base+path, bytes.NewReader(data))
	if e != nil {
		return nil, e
	}
	if token != "" {
		req.Header.Set("Authorization", "Bearer "+token)
		req.Header.Set("Content-Type", "application/json")
	}
	res, e := client.Do(req)
	if e != nil {
		return nil, e
	}
	defer res.Body.Close()
	if res.StatusCode/100 != 2 {
		return nil, fmt.Errorf("service returned %s", res.Status)
	}
	b, e := io.ReadAll(io.LimitReader(res.Body, int64(limit)+1))
	if len(b) > limit {
		return nil, errors.New("response exceeds size limit")
	}
	return b, e
}
func update(mode string) error {
	root := "/v1/updates/" + host + "/"
	data, e := request("GET", root+"manifest.json", nil, false, 4096)
	if e != nil {
		return e
	}
	var r Release
	if e = json.Unmarshal(data, &r); e != nil {
		return e
	}
	if e = r.verify(verifyKey()); e != nil {
		return e
	}
	if !newer(r.Version, version) {
		fmt.Println("No newer release")
		return nil
	}
	if mode == "check" {
		fmt.Println("Available:", r.Version)
		return nil
	}
	cache, e := os.UserCacheDir()
	if e != nil {
		return e
	}
	dir := filepath.Join(cache, "pulse-benchmark", "updates", r.Version)
	if e = os.MkdirAll(dir, 0700); e != nil {
		return e
	}
	path := filepath.Join(dir, artifacts[host])
	valid := func(b []byte) bool { return len(b) == r.Size && fmt.Sprintf("%x", sha256.Sum256(b)) == r.SHA }
	b, e := os.ReadFile(path)
	if e != nil || !valid(b) {
		b, e = request("GET", root+artifacts[host], nil, false, r.Size)
		if e != nil {
			return e
		}
		if !valid(b) {
			return errors.New("package hash mismatch")
		}
		f, e := os.CreateTemp(dir, ".download-")
		if e != nil {
			return e
		}
		defer os.Remove(f.Name())
		_, e = f.Write(b)
		closeErr := f.Close()
		if e != nil {
			return e
		}
		if closeErr != nil {
			return closeErr
		}
		if e = os.Rename(f.Name(), path); e != nil {
			return e
		}
	}
	fmt.Println("Verified update:", path)
	if mode == "offer" {
		fmt.Print("Start this verified update instead of the bundled app? [y/N] ")
		var answer string
		if _, err := fmt.Scanln(&answer); err != nil || !strings.EqualFold(answer, "y") {
			return nil
		}
		if err := exec.Command(path).Start(); err != nil {
			return err
		}
		os.Exit(10) // tells Pulse-online.cmd the updated app was launched
	}
	if mode == "install" {
		if runtime.GOOS == "windows" {
			return exec.Command(path).Start()
		}
		return exec.Command("xdg-open", path).Start()
	}
	return nil
}

var tests = []string{"Single thread", "Multi-thread", "Integer mix", "Shader compute", "Read", "Write", "Copy", "Latency", "Sequential read", "Sequential write", "4 KiB read", "4 KiB write"}

func report(src io.Reader) ([]byte, error) {
	reader := csv.NewReader(io.LimitReader(src, 100001))
	head, e := reader.Read()
	if e != nil || strings.TrimPrefix(strings.Join(head, ","), "\ufeff") != "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume" {
		return nil, errors.New("expected a Pulse suite CSV")
	}
	profile := ""
	var vals [12]*float64
	var seen [12]bool
	anyValue := false
	for {
		row, e := reader.Read()
		if e == io.EOF {
			break
		}
		if e != nil || len(row) != 14 {
			return nil, errors.New("malformed report")
		}
		if profile == "" {
			profile = row[10]
		}
		if row[10] != profile || (profile != "Extended" && profile != "Quick") {
			return nil, errors.New("invalid profile")
		}
		index := -1
		for i, t := range tests {
			if t == row[2] {
				index = i
			}
		}
		if index < 0 || seen[index] {
			return nil, errors.New("invalid test")
		}
		seen[index] = true
		if row[8] == "Unavailable" {
			continue
		}
		v, e := strconv.ParseFloat(row[4], 64)
		if e != nil || row[8] != "OK" || math.IsNaN(v) || v <= 0 || v > 1e15 {
			return nil, errors.New("invalid measurement")
		}
		vals[index] = &v
		anyValue = true
	}
	if !anyValue {
		return nil, errors.New("no measurements")
	}
	return json.Marshal(map[string]any{"version": version, "platform": host, "profile": profile, "values": vals})
}
func run(args []string) error {
	if len(args) > 0 {
		cmd := args[0]
		if cmd == "history" && len(args) <= 2 {
			return listHistory(args[1:])
		}
		if cmd == "autosave" && len(args) == 2 {
			return auto(args[1])
		}
		if (cmd == "store" || cmd == "recall" || cmd == "erase-cloud") && len(args) == 2 {
			return vaultCommand(cmd, args[1])
		}
		if cmd == "sync" && len(args) == 2 {
			return syncDir(args[1])
		}
		if cmd == "board" && len(args) == 3 {
			return board(args[1], args[2])
		}
		if cmd == "share" || cmd == "hide" || cmd == "forget" {
			return sharing(args)
		}
		if len(args) == 1 && (cmd == "health" || cmd == "health-window" && showMessage != nil) {
			msg, err := health()
			if cmd == "health-window" {
				if err != nil {
					msg = err.Error()
				}
				showMessage("Drive health", msg)
				return nil
			}
			if err == nil {
				fmt.Println(msg)
			}
			return err
		}
		if cmd == "keygen" && len(args) == 2 {
			return keygen(args[1])
		}
		if cmd == "sign" && len(args) == 6 {
			return sign(args[1], args[2], args[3], args[4], args[5])
		}
		if len(args) == 1 && cmd == "offer" && runtime.GOOS == "windows" {
			return update(cmd)
		}
		if len(args) == 1 && (cmd == "check" || cmd == "update" || cmd == "install") {
			return update(cmd)
		}
		method, path := "", "/v1/results"
		var payload []byte
		if len(args) == 1 && cmd == "list" {
			method = "GET"
		}
		if len(args) == 2 && cmd == "delete" && regexp.MustCompile("^[0-9a-f-]{36}$").MatchString(args[1]) {
			method = "DELETE"
			path += "/" + args[1]
		}
		if len(args) == 2 && (cmd == "upload" || cmd == "preview") {
			f, e := os.Open(args[1])
			if e != nil {
				return e
			}
			defer f.Close()
			payload, e = report(f)
			if e != nil {
				return e
			}
			if cmd == "preview" {
				fmt.Println(string(payload))
				return nil
			}
			method = "POST"
		}
		if method != "" {
			b, e := request(method, path, payload, true, 256000)
			if e == nil {
				fmt.Println(string(b))
			}
			return e
		}
	}
	return errors.New("usage: pulse-cloud autosave on|off|status | recall suite|orbit|stress | erase-cloud suite|orbit|stress | sync DIR | history [ID] | share ID TEST MODEL | board TEST PROFILE | hide ID | forget ID | health | check | update | install | preview CSV | upload CSV | list | delete ID | keygen SEED | sign SEED PLATFORM VERSION FILE PUBLIC_DIR")
}
func main() {
	if err := run(os.Args[1:]); err != nil {
		fmt.Fprintln(os.Stderr, err)
		os.Exit(1)
	}
}
