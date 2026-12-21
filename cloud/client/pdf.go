package main

import (
	"bytes"
	"encoding/csv"
	"encoding/json"
	"errors"
	"fmt"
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

// PDF text is restricted to printable ASCII for the built-in Helvetica fonts.
func literal(s string, max int) string {
	s = strings.Map(func(r rune) rune {
		if r < 32 || r > 126 {
			return '?'
		}
		return r
	}, s)
	if len(s) > max {
		s = s[:max-3] + "..."
	}
	return strings.NewReplacer("\\", "\\\\", "(", "\\(", ")", "\\)").Replace(s)
}
func renderPDF(r localRun) []byte {
	var content, out bytes.Buffer
	ink, dim, green := "0.065 0.13 0.16", "0.29 0.36 0.39", "0.02 0.40 0.31"
	rect := func(x, y, w, h int, c string) { fmt.Fprintf(&content, "%s rg %d %d %d %d re f\n", c, x, y, w, h) }
	line := func(x, y, size int, font, color, text string) {
		fmt.Fprintf(&content, "BT /%s %d Tf %s rg %d %d Td (%s) Tj ET\n", font, size, color, x, y, text)
	}
	rect(0, 716, 612, 76, ink)
	line(36, 747, 25, "B", "0.75 0.98 0.45", "Pulse")
	line(119, 748, 17, "B", "1 1 1", "Benchmark report")
	line(478, 749, 11, "B", "0.75 0.98 0.45", r.Profile+"   /   "+r.Version)
	line(36, 688, 12, "B", ink, literal(r.date, 30)+"    /    "+r.Platform)
	for i, name := range []string{r.cpu, r.gpu} {
		line(36, 661-i*20, 10, "B", green, []string{"CPU", "GPU"}[i])
		line(78, 661-i*20, 10, "R", ink, literal(name, 80))
	}
	rect(36, 593, 540, 28, "0.88 0.95 0.92")
	for i, s := range []string{"TEST", "PASS READINGS", "MEDIAN", "UNIT"} {
		line([]int{46, 181, 408, 506}[i], 603, 9, "B", green, s)
	}
	y := 567
	for i, test := range tests {
		if name := map[int]string{0: "PROCESSOR", 3: "GRAPHICS", 4: "MEMORY", 8: "STORAGE"}[i]; name != "" {
			line(46, y, 10, "B", green, name)
			y -= 23
		}
		rect(36, y-8, 540, 1, "0.87 0.90 0.91")
		line(46, y, 10, "R", ink, test)
		v := "-"
		if r.Values[i] != nil {
			v = fmt.Sprintf("%.7g", *r.Values[i])
		}
		line(181, y, 9, "R", dim, literal(r.samples[i], 43))
		line(408, y, 10, "B", ink, v)
		line(506, y, 9, "R", dim, units[i])
		y -= 28
	}
	line(36, 86, 10, "B", ink, "Lower memory latency is better. Higher values are better for the other tests.")
	line(36, 66, 10, "R", dim, "A dash indicates no measurement. Compare the same platform and profile.")
	line(36, 34, 9, "B", green, "PULSE    /    LOCAL REPORT")
	line(549, 34, 9, "R", dim, "1 / 1")
	objects := []string{
		"<< /Type /Catalog /Pages 2 0 R >>",
		"<< /Type /Pages /Kids [3 0 R] /Count 1 >>",
		"<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] /Resources << /Font << /R 4 0 R /B 5 0 R >> >> /Contents 6 0 R >>",
		"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>",
		"<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>",
		fmt.Sprintf("<< /Length %d >>\nstream\n%sendstream", content.Len(), content.String()),
	}
	out.WriteString("%PDF-1.4\n")
	offsets := []int{}
	for i, obj := range objects {
		offsets = append(offsets, out.Len())
		fmt.Fprintf(&out, "%d 0 obj\n%s\nendobj\n", i+1, obj)
	}
	xref := out.Len()
	fmt.Fprintf(&out, "xref\n0 %d\n0000000000 65535 f \n", len(objects)+1)
	for _, off := range offsets {
		fmt.Fprintf(&out, "%010d 00000 n \n", off)
	}
	fmt.Fprintf(&out, "trailer\n<< /Size %d /Root 1 0 R >>\nstartxref\n%d\n%%%%EOF\n", len(objects)+1, xref)
	return out.Bytes()
}
func pdf(src, dst string) error {
	if !strings.HasSuffix(strings.ToLower(dst), ".pdf") {
		return errors.New("choose an output ending in .pdf")
	}
	r, err := readSuite(src)
	if err != nil {
		return err
	}
	return os.WriteFile(dst, renderPDF(r), 0600)
}
