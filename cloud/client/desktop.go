package main

import (
	"encoding/binary"
	"encoding/json"
	"errors"
	"math"
	"os"
	"path/filepath"
	"runtime"
	"sort"
	"strings"
	"unicode/utf16"
)

// Decode only the timestamp, profile and measurements. Device names, paths,
// full history records and pass samples must never reach the HTTP client.
func windowsHistory(data []byte) ([]syncedRun, error) {
	const size = 864 // x64 Entry from Pulse.cpp
	if len(data)%size != 0 || len(data) > 20*size {
		return nil, errors.New("invalid Windows history")
	}
	var runs []syncedRun
	le := binary.LittleEndian
	for len(data) > 0 {
		var stamp []uint16
		for i := 0; i < 120; i += 2 {
			v := le.Uint16(data[i:])
			if v == 0 {
				break
			}
			stamp = append(stamp, v)
		}
		r := syncedRun{Recorded: strings.Replace(string(utf16.Decode(stamp)), "   ", "T", 1)}
		switch le.Uint32(data[764:]) {
		case 1:
			r.Profile = "Quick"
		case 3:
			r.Profile = "Extended"
		default:
			return nil, errors.New("invalid history profile")
		}
		for i := range r.Values {
			v := math.Float64frombits(le.Uint64(data[768+8*i:]))
			if v > 0 && v <= 1e15 {
				r.Values[i] = &v
			}
		}
		runs = append(runs, r)
		data = data[size:]
	}
	return runs, nil
}
func linuxHistory(data []byte) ([]syncedRun, error) {
	var state struct {
		Runs []struct {
			Date, Profile string
			Samples       [][]*float64
			Stopped       bool
		}
	}
	if err := json.Unmarshal(data, &state); err != nil {
		return nil, err
	}
	var runs []syncedRun
	for _, row := range state.Runs {
		if row.Stopped {
			continue
		}
		r := syncedRun{Recorded: row.Date}
		r.Profile = row.Profile
		count := 1
		if row.Profile == "Extended" {
			count = 3
		}
		for i, samples := range row.Samples {
			if i >= 12 || len(samples) != count {
				continue
			}
			var vals []float64
			for _, v := range samples {
				if v != nil && *v > 0 && *v <= 1e15 {
					vals = append(vals, *v)
				}
			}
			if len(vals) == count {
				sort.Float64s(vals)
				r.Values[i] = &vals[count/2]
			}
		}
		runs = append(runs, r)
	}
	return runs, nil
}
func syncDesktop() (string, error) {
	dir := os.Getenv("XDG_STATE_HOME")
	if dir == "" {
		home, err := os.UserHomeDir()
		if err != nil {
			return "", err
		}
		dir = filepath.Join(home, ".local", "state")
	}
	dir = filepath.Join(dir, "pulse-benchmark")
	file, decode := "history.json", linuxHistory
	if runtime.GOOS == "windows" {
		dir = filepath.Join(os.Getenv("LOCALAPPDATA"), "PulseBench")
		file, decode = "runs21.dat", windowsHistory
	}
	if !filepath.IsAbs(dir) {
		return "", errors.New("unknown history directory")
	}
	if err := os.MkdirAll(dir, 0700); err != nil {
		return "", err
	}
	data, err := os.ReadFile(filepath.Join(dir, file))
	var runs []syncedRun
	if err == nil {
		runs, err = decode(data)
		if err != nil {
			return "", err
		}
	} else if !os.IsNotExist(err) {
		return "", err
	}
	return exchange(dir, runs)
}
