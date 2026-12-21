package main

import (
	"crypto/ed25519"
	"crypto/rand"
	"encoding/hex"
	"encoding/json"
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
	if err := sign(seed, host, "3.1.1", src, dir); err != nil {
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
	if json.Unmarshal(data, &r) != nil || r.Version != "3.1.1" {
		t.Fatal("release metadata")
	}
}
