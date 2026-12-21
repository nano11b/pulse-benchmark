package main

import (
	"encoding/json"
	"errors"
	"fmt"
	"math"
	"os"
	"path/filepath"
	"regexp"
	"sort"
	"strconv"
	"strings"
	"time"
)

type syncedRun struct {
	Summary
	Recorded string `json:"recorded"`
	ID       string `json:"id,omitempty"`
}

var runID = regexp.MustCompile("^[a-f0-9]{64}$")

func history() ([]syncedRun, error) {
	rows := []syncedRun{}
	after := ""
	for {
		b, e := request("GET", "/v2/history?after="+after, nil, true, 256000)
		if e != nil {
			return nil, e
		}
		var page []syncedRun
		if err := json.Unmarshal(b, &page); err != nil {
			return nil, err
		}
		for _, r := range page {
			if !runID.MatchString(r.ID) || r.ID <= after {
				return nil, errors.New("invalid history cursor")
			}
			after = r.ID
			rows = append(rows, r)
		}
		if len(page) < 100 {
			break
		}
	}
	sort.SliceStable(rows, func(i, j int) bool { return rows[i].Recorded > rows[j].Recorded })
	return rows, nil
}

// Only explicit CSV inputs are pushed. A pull never sends cached data back.
func syncDir(dir string) error {
	entries, err := os.ReadDir(dir)
	if err != nil {
		return err
	}
	var inputs []syncedRun
	for _, file := range entries {
		if !file.Type().IsRegular() || !strings.EqualFold(filepath.Ext(file.Name()), ".csv") {
			continue
		}
		r, err := readSuite(filepath.Join(dir, file.Name()))
		if err != nil {
			return fmt.Errorf("%s: %w", file.Name(), err)
		}
		stamp := strings.Replace(r.date, "   ", "T", 1)
		if _, err := time.Parse("2006-01-02T15:04:05", stamp); err != nil {
			return fmt.Errorf("invalid Pulse timestamp in %s", file.Name())
		}
		inputs = append(inputs, syncedRun{r.Summary, stamp, ""})
	}
	msg, err := exchange(dir, inputs)
	if err == nil {
		fmt.Println(msg)
	}
	return err
}

func listHistory(ids []string) error {
	rows, err := history()
	if err != nil {
		return err
	}
	for _, row := range rows {
		if len(ids) > 0 && ids[0] != row.ID {
			continue
		}
		fmt.Println(row.Recorded, row.Profile, row.Platform, row.ID)
		if len(ids) > 0 {
			for i, v := range row.Values {
				if v != nil {
					fmt.Printf("%2d   %-20s %12.5f %s\n", i+1, tests[i], *v, units[i])
				}
			}
			return nil
		}
	}
	if len(ids) > 0 {
		return errors.New("unknown history ID")
	}
	return nil
}
func exchange(dir string, inputs []syncedRun) (string, error) {
	for _, r := range inputs {
		r.Platform, r.Version = host, version
		if _, err := time.Parse("2006-01-02T15:04:05", r.Recorded); err != nil || (r.Profile != "Quick" && r.Profile != "Extended") {
			return "", errors.New("invalid history entry")
		}
		measured := false
		for i, v := range r.Values {
			if v != nil {
				rounded := math.Round(*v*1e5) / 1e5
				if rounded <= 0 {
					r.Values[i] = nil
					continue
				}
				r.Values[i] = &rounded
				measured = true
			}
		}
		if !measured {
			continue
		}
		payload, err := json.Marshal(r)
		if err != nil {
			return "", err
		}
		if _, err = request("POST", "/v2/history", payload, true, 1024); err != nil {
			return "", err
		}
	}
	rows, err := history()
	if err != nil {
		return "", err
	}
	data, err := json.MarshalIndent(rows, "", "  ")
	if err != nil {
		return "", err
	}
	temp, err := os.CreateTemp(dir, ".pulse-history-*")
	if err != nil {
		return "", err
	}
	defer os.Remove(temp.Name())
	_, err = temp.Write(data)
	closeErr := temp.Close()
	if err != nil {
		return "", err
	}
	if closeErr != nil {
		return "", closeErr
	}
	path := filepath.Join(dir, "pulse-history.json")
	if err = os.Rename(temp.Name(), path); err != nil {
		return "", err
	}
	return fmt.Sprintf("%d private summaries saved in %s", len(rows), path), nil
}

func number(s string) (int, error) {
	n, e := strconv.Atoi(s)
	if e != nil || n < 1 || n > 12 {
		return 0, errors.New("choose test number 1–12 in Results order")
	}
	return n, nil
}
func board(test, profile string) error {
	n, err := number(test)
	if err != nil {
		return err
	}
	if profile != "Quick" && profile != "Extended" {
		return errors.New("choose Quick or Extended")
	}
	path := fmt.Sprintf("/v2/board?test=%d&profile=%s&platform=%s&version=%s", n, profile, host, version)
	b, err := request("GET", path, nil, true, 64000)
	if err != nil {
		return err
	}
	var rows []struct {
		Model string
		Value float64
		Mine  int
	}
	if err = json.Unmarshal(b, &rows); err != nil {
		return err
	}
	fmt.Printf("%s (%s)  /  %s  /  %s  /  %s  /  self-reported\n", tests[n-1], units[n-1], profile, host, version)
	if len(rows) == 0 {
		fmt.Println("No shared measurements yet.")
		return nil
	}
	best := rows[0].Value
	rank := 0
	for i, r := range rows {
		if i == 0 || r.Value != rows[i-1].Value {
			rank = i + 1
		}
		ratio := r.Value / best
		if n == 8 {
			ratio = best / r.Value
		}
		own := ""
		if r.Mine == 1 {
			own = "  (yours)"
		}
		fmt.Printf("%3d  %-32s  %12.4f   %5.1f%% of leader%s\n", rank, r.Model, r.Value, 100*ratio, own)
	}
	return nil
}
func sharing(args []string) error {
	if len(args) < 2 || !runID.MatchString(args[1]) {
		return errors.New("provide a 64-character run ID from sync")
	}
	path := "/v2/history/" + args[1]
	method := "DELETE"
	var payload []byte
	switch {
	case args[0] == "forget" && len(args) == 2:
	case args[0] == "hide" && len(args) == 2:
		path += "/share"
	case args[0] == "share" && len(args) == 4:
		n, err := number(args[2])
		if err != nil {
			return err
		}
		path += "/share"
		method = "POST"
		payload, _ = json.Marshal(map[string]any{"test": n, "model": args[3]})
	default:
		return errors.New("use share ID TEST MODEL | hide ID | forget ID")
	}
	b, err := request(method, path, payload, true, 2048)
	if err == nil {
		fmt.Println(string(b))
	}
	return err
}
