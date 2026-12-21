package main

import (
	"bytes"
	"encoding/csv"
	"encoding/json"
	"errors"
	"io"
	"os"
	"strings"
)

var units = []string{"M iter/s", "M iter/s", "M ops/s", "M vectors/s", "GB/s", "GB/s", "GB/s", "ns", "MB/s", "MB/s", "IOPS", "IOPS"}

type Summary struct {
	Platform string       `json:"platform"`
	Profile  string       `json:"profile"`
	Version  string       `json:"version"`
	Values   [12]*float64 `json:"values"`
}
type localRun struct {
	Summary
	date, cpu, gpu string
	samples        [12]string
}

func readSuite(path string) (r localRun, err error) {
	f, err := os.Open(path)
	if err != nil {
		return r, err
	}
	defer f.Close()
	raw, err := io.ReadAll(io.LimitReader(f, 100001))
	if err != nil || len(raw) > 100000 {
		return r, errors.New("cannot read suite (100 KB limit)")
	}
	data, err := report(bytes.NewReader(raw))
	if err != nil {
		return r, err
	}
	if err = json.Unmarshal(data, &r.Summary); err != nil {
		return r, err
	}
	rows, err := csv.NewReader(bytes.NewReader(raw)).ReadAll()
	if err != nil {
		return r, err
	}
	r.date, r.cpu, r.gpu = rows[1][0], rows[1][11], rows[1][12]
	for _, row := range rows[1:] {
		if row[0] != r.date || row[11] != r.cpu || row[12] != r.gpu {
			return r, errors.New("mixed suite records")
		}
		for i, test := range tests {
			if row[2] == test {
				if row[3] != units[i] {
					return r, errors.New("unexpected measurement unit")
				}
				if row[8] == "Unavailable" {
					r.samples[i] = "Unavailable"
				} else {
					var pass []string
					for _, v := range row[5:8] {
						if v != "" {
							pass = append(pass, v)
						}
					}
					r.samples[i] = strings.Join(pass, "    /    ")
				}
			}
		}
	}
	return r, nil
}
