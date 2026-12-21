package main

import (
	"crypto/ed25519"
	"crypto/rand"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"math"
	"net/http"
	"net/http/httptest"
	"os"
	"path/filepath"
	"strings"
	"testing"
)

func TestVersionOrigin(t *testing.T) {
	if !newer("3.10.0", "3.9.0") || newer("3.1.0", "3.1.0") || newer("../app", "1.0.0") {
		t.Fatal("version ordering")
	}
	for _, url := range []string{"http://example.com", "http://127.0.0.1@evil.example", "https://a/b", "file:///tmp"} {
		if endpoint(url) {
			t.Fatal(url)
		}
	}
}
func TestSignature(t *testing.T) {
	pub, k, _ := ed25519.GenerateKey(rand.Reader)
	r := Release{host, "3.2.0", "abcd", 32, ""}
	r.Signature = hex.EncodeToString(ed25519.Sign(k, r.signed()))
	key := hex.EncodeToString(pub)
	if r.verify(key) != nil {
		t.Fatal("valid manifest rejected")
	}
	r.Version = "9.0.0"
	if r.verify(key) == nil {
		t.Fatal("modified version accepted")
	}
}
func TestPrivateFields(t *testing.T) {
	input := "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume\nPRIVATE,Processor,Single thread,M iter/s,5,5,,,OK,4,Quick,PRIVATE,PRIVATE,PRIVATE\n"
	b, e := report(strings.NewReader(input))
	if e != nil || strings.Contains(string(b), "PRIVATE") {
		t.Fatal("metadata was exposed or parsing failed")
	}
}
func TestUpdate(t *testing.T) {
	dir := t.TempDir()
	t.Setenv("XDG_CACHE_HOME", dir)
	t.Setenv("PULSE_RESULTS_TOKEN", strings.Repeat("X", 32))
	pub, priv, _ := ed25519.GenerateKey(rand.Reader)
	t.Setenv("PULSE_UPDATE_KEY", hex.EncodeToString(pub))
	seed := filepath.Join(dir, "key")
	src := filepath.Join(dir, "fixture")
	os.WriteFile(seed, priv.Seed(), 0600)
	os.WriteFile(src, []byte("fixture"), 0600)
	if err := sign(seed, host, "3.2.1", src, dir); err != nil {
		t.Fatal(err)
	}
	fs := http.FileServer(http.Dir(dir))
	server := httptest.NewServer(http.HandlerFunc(func(w http.ResponseWriter, r *http.Request) {
		if r.Header.Get("Authorization") != "" {
			t.Error("token leaked to update endpoint")
		}
		fs.ServeHTTP(w, r)
	}))
	defer server.Close()
	t.Setenv("PULSE_URL", server.URL)
	path := filepath.Join(dir, "v1", "updates", host, artifacts[host])
	os.WriteFile(path, []byte("changed"), 0600)
	if update("update") == nil {
		t.Fatal("tampered payload accepted")
	}
	os.WriteFile(path, []byte("fixture"), 0600)
	if e := update("update"); e != nil {
		t.Fatal(e)
	}
	data, _ := os.ReadFile(filepath.Join(dir, "v1", "updates", host, "manifest.json"))
	var r Release
	if json.Unmarshal(data, &r) != nil || r.Version != "3.2.1" {
		t.Fatal("release metadata")
	}
}

func TestHealth(t *testing.T) {
	raw := []byte(`{"model_name":"SSD","serial_number":"private","smart_status":{"passed":true},"nvme_smart_health_information_log":{"media_errors":0,"percentage_used":7,"critical_warning":0},"temperature":{"current":38},"power_on_time":{"hours":310}}`)
	summary := describe("/dev/nvme0", raw, 0)
	for _, s := range []string{"Passed", "38 C", "310 h", "7%", "Media errors 0"} {
		if !strings.Contains(summary, s) {
			t.Fatal(summary)
		}
	}
	if strings.Contains(summary, "private") || !strings.Contains(describe("SSD", raw, 8), "FAILED") || !strings.Contains(describe("SSD", raw, 2), "unavailable") {
		t.Fatal(summary)
	}
	ata := describe("SATA", []byte(`{"ata_smart_attributes":{"table":[{"id":197,"raw":{"value":3}}]}}`), 0)
	if !strings.Contains(ata, "Pending 3") || !strings.Contains(ata, "Unknown") {
		t.Fatal(ata)
	}
}
func TestPDF(t *testing.T) {
	dir := t.TempDir()
	src, dst := filepath.Join(dir, "sample.csv"), filepath.Join(dir, "sample.pdf")
	csv := "Date,Group,Test,Unit,Median,Pass 1,Pass 2,Pass 3,Status,Workers,Profile,CPU,GPU,Volume\n2026-10-15T08:05:05,Processor,Single thread,M iter/s,5,5,,,OK,4,Quick,CPU (Test),GPU,PRIVATE_VOLUME\n"
	if err := os.WriteFile(src, []byte(csv), 0600); err != nil {
		t.Fatal(err)
	}
	if err := pdf(src, dst); err != nil {
		t.Fatal(err)
	}
	buf, err := os.ReadFile(dst)
	if err != nil || !strings.HasPrefix(string(buf), "%PDF-") || !strings.Contains(string(buf), `CPU \(Test\)`) || strings.Contains(string(buf), "PRIVATE_VOLUME") {
		t.Fatal("bad PDF")
	}
	if pdf(src, src) == nil {
		t.Fatal("overwriting source")
	}
}

func TestNativeHistories(t *testing.T) {
	b := make([]byte, 864)
	for i, ch := range "2026-03-12   08:05:05" {
		b[2*i] = byte(ch)
	}
	copy(b[120:], "PRIVATE_CPU")
	binary.LittleEndian.PutUint32(b[764:], 3)
	binary.LittleEndian.PutUint64(b[768:], math.Float64bits(7))
	win, err := windowsHistory(b)
	if err != nil || len(win) != 1 {
		t.Fatal(err)
	}
	linux, err := linuxHistory([]byte(`{"runs":[{"date":"2026-03-12T08:05:05","profile":"Extended","system":{"cpu":"PRIVATE_CPU"},"samples":[[6,8,7],[null,1,2]]}]}`))
	if err != nil || len(linux) != 1 {
		t.Fatal(err)
	}
	one, _ := json.Marshal(win)
	two, _ := json.Marshal(linux)
	if string(one) != string(two) || strings.Contains(string(one), "PRIVATE") || *win[0].Values[0] != 7 || win[0].Values[1] != nil {
		t.Fatalf("%s %s", one, two)
	}
	if _, err := windowsHistory(b[:860]); err == nil {
		t.Fatal("truncated record accepted")
	}
}
