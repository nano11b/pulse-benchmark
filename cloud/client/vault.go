package main

import (
	"crypto/aes"
	"crypto/cipher"
	"crypto/hmac"
	"crypto/rand"
	"crypto/sha256"
	"encoding/base64"
	"encoding/binary"
	"encoding/hex"
	"encoding/json"
	"errors"
	"fmt"
	"io"
	"os"
	"path/filepath"
	"runtime"
	"strings"
)

// The only persistent client state for results is consent and a device secret.
// Service tokens are distinct from encryption keys and scoped to this origin.
func configDir() (string, error) {
	d, e := os.UserConfigDir()
	if e != nil {
		return "", e
	}
	return filepath.Join(d, "PulseBenchmark"), nil
}
func consent() bool {
	d, e := configDir()
	if e != nil {
		return false
	}
	b, e := os.ReadFile(filepath.Join(d, "autosave"))
	return e == nil && string(b) == "enabled"
}
func deviceKey(create bool) ([]byte, error) {
	d, e := configDir()
	if e != nil {
		return nil, e
	}
	path := filepath.Join(d, "device.key")
	key, e := os.ReadFile(path)
	if os.IsNotExist(e) && create {
		if e = os.MkdirAll(d, 0700); e != nil {
			return nil, e
		}
		key = make([]byte, 32)
		if _, e = rand.Read(key); e != nil {
			return nil, e
		}
		out, e := protect(key)
		if e != nil {
			return nil, e
		}
		f, e := os.OpenFile(path, os.O_WRONLY|os.O_CREATE|os.O_EXCL, 0600)
		if e != nil {
			return nil, e
		}
		_, e = f.Write(out)
		end := f.Close()
		if e != nil {
			return nil, e
		}
		if end != nil {
			return nil, end
		}
		return key, nil
	}
	if e != nil {
		return nil, e
	}
	key, e = unprotect(key)
	if e != nil || len(key) != 32 {
		return nil, errors.New("device key unavailable")
	}
	return key, nil
}
func auto(mode string) error {
	d, err := configDir()
	if err != nil {
		return err
	}
	path := filepath.Join(d, "autosave")
	switch mode {
	case "on":
		if _, err = deviceKey(true); err != nil {
			return err
		}
		return os.WriteFile(path, []byte("enabled"), 0600)
	case "off":
		if err = os.Remove(path); err != nil && !os.IsNotExist(err) {
			return err
		}
		return nil
	case "status":
		if consent() {
			fmt.Print("on")
		} else {
			fmt.Print("off")
		}
		return nil
	}
	return errors.New("use autosave on, off or status")
}

type envelope struct {
	Item   string `json:"item"`
	Sealed string `json:"sealed"`
}
type vaultClient struct {
	token    string
	box      cipher.AEAD
	identity []byte
}

func openVault(key []byte) (vaultClient, error) {
	derive := func(s string) []byte {
		h := hmac.New(sha256.New, key)
		h.Write([]byte("Pulse v3/" + serviceOrigin() + "/" + s))
		return h.Sum(nil)
	}
	block, e := aes.NewCipher(derive("encryption"))
	if e != nil {
		return vaultClient{}, e
	}
	box, e := cipher.NewGCM(block)
	return vaultClient{"device_" + hex.EncodeToString(derive("access")), box, derive("identity")}, e
}
func (v vaultClient) seal(kind string, data []byte) (envelope, error) {
	nonce := make([]byte, v.box.NonceSize())
	if _, e := rand.Read(nonce); e != nil {
		return envelope{}, e
	}
	h := hmac.New(sha256.New, v.identity)
	h.Write([]byte(kind))
	h.Write(data)
	id := hex.EncodeToString(h.Sum(nil))
	blob := v.box.Seal(nonce, nonce, data, []byte(kind+id))
	return envelope{id, base64.RawURLEncoding.EncodeToString(blob)}, nil
}
func (v vaultClient) decode(kind string, r envelope) ([]byte, error) {
	blob, e := base64.RawURLEncoding.DecodeString(r.Sealed)
	n := v.box.NonceSize()
	if e != nil || len(blob) < n+v.box.Overhead() || !runID.MatchString(r.Item) {
		return nil, errors.New("invalid sealed result")
	}
	return v.box.Open(nil, blob[:n], blob[n:], []byte(kind+r.Item))
}
func (v vaultClient) store(kind string, data []byte) error {
	if len(data) == 0 || len(data) > 6000 {
		return errors.New("empty or oversized result")
	}
	r, e := v.seal(kind, data)
	if e != nil {
		return e
	}
	payload, _ := json.Marshal(r)
	resp, e := send("POST", "/v3/vault/"+kind, payload, v.token, 512)
	if e != nil {
		return e
	}
	var ack struct{ Saved string }
	if json.Unmarshal(resp, &ack) != nil || ack.Saved != r.Item {
		return errors.New("Cloudflare did not confirm the save")
	}
	return nil
}
func (v vaultClient) fetch(kind string) ([][]byte, error) {
	raw, e := send("GET", "/v3/vault/"+kind, nil, v.token, 180000)
	if e != nil {
		return nil, e
	}
	var rows []envelope
	if json.Unmarshal(raw, &rows) != nil || len(rows) > 20 {
		return nil, errors.New("invalid cloud history")
	}
	var items [][]byte
	for _, row := range rows {
		data, e := v.decode(kind, row)
		if e != nil {
			return nil, e
		}
		items = append(items, data)
	}
	return items, nil
}
func vaultCommand(cmd, kind string) error {
	v4 := kind == "suite4"
	if v4 {
		kind = "suite"
	}
	if kind != "suite" && kind != "orbit" && kind != "stress" {
		return errors.New("choose suite, orbit or stress")
	}
	if !consent() {
		return errors.New("Cloudflare auto-save is off")
	}
	key, e := deviceKey(false)
	if e != nil {
		return e
	}
	// Isolate versioned records so older Pulse binaries can still read their history.
	if v4 {
		h := hmac.New(sha256.New, key)
		h.Write([]byte("Pulse 4 Windows suite"))
		key = h.Sum(nil)
	}
	v, e := openVault(key)
	if e != nil {
		return e
	}
	switch cmd {
	case "store":
		data, e := io.ReadAll(io.LimitReader(os.Stdin, 6001))
		if e != nil {
			return e
		}
		if v4 {
			if len(data) < 5 || string(data[:4]) != "PLS4" {
				return errors.New("invalid result")
			}
		} else if kind == "suite" && runtime.GOOS == "windows" {
			if len(data) != 864 {
				return errors.New("invalid suite")
			}
		} else if !json.Valid(data) {
			return errors.New("invalid measurement")
		}
		return v.store(kind, data)
	case "erase-cloud":
		_, e = send("DELETE", "/v3/vault/"+kind, nil, v.token, 1024)
		return e
	case "recall":
		rows, e := v.fetch(kind)
		if e != nil {
			return e
		}
		if v4 {
			return writeSuiteFrames(os.Stdout, rows)
		}
		if kind == "suite" && runtime.GOOS == "windows" {
			for _, data := range rows {
				if len(data) != 864 {
					return errors.New("invalid history")
				}
				if _, err := os.Stdout.Write(data); err != nil {
					return err
				}
			}
			return nil
		}
		var jsonRows []string
		for _, data := range rows {
			if !json.Valid(data) {
				return errors.New("invalid result")
			}
			jsonRows = append(jsonRows, string(data))
		}
		fmt.Println("[" + strings.Join(jsonRows, ",") + "]")
		return nil
	}
	return errors.New("unsupported action")
}

func writeSuiteFrames(out io.Writer, rows [][]byte) error {
	for _, r := range rows {
		if len(r) < 5 || len(r) > 6000 || string(r[:4]) != "PLS4" {
			return errors.New("invalid suite frame")
		}
		if err := binary.Write(out, binary.LittleEndian, uint32(len(r)-4)); err != nil {
			return err
		}
		if _, err := out.Write(r[4:]); err != nil {
			return err
		}
	}
	return nil
}
