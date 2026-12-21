package main

import (
	"context"
	"encoding/json"
	"errors"
	"fmt"
	"os"
	"os/exec"
	"path/filepath"
	"runtime"
	"strings"
	"time"
)

type smartData struct {
	Model       string                 `json:"model_name"`
	Status      struct{ Passed *bool } `json:"smart_status"`
	Temperature struct{ Current *int }
	Power       struct{ Hours *int } `json:"power_on_time"`
	NVMe        struct {
		Used    *int `json:"percentage_used"`
		Media   *int `json:"media_errors"`
		Warning *int `json:"critical_warning"`
	} `json:"nvme_smart_health_information_log"`
	ATA struct {
		Table []struct {
			ID  int
			Raw struct{ Value *int }
		}
	} `json:"ata_smart_attributes"`
}

func describe(name string, raw []byte, code int) string {
	var d smartData
	if code < 0 || code&3 != 0 || json.Unmarshal(raw, &d) != nil {
		return name + "   /   SMART unavailable. Check device access."
	}
	state := "Unknown"
	if d.Status.Passed != nil {
		if *d.Status.Passed {
			state = "Passed"
		} else {
			state = "FAILED"
		}
	}
	review := code&0xf4 != 0 || (d.NVMe.Warning != nil && *d.NVMe.Warning != 0) ||
		(d.NVMe.Media != nil && *d.NVMe.Media > 0) || (d.NVMe.Used != nil && *d.NVMe.Used >= 100)
	if code&8 != 0 {
		state = "FAILED"
	} else if state != "FAILED" && review {
		state = "Review SMART log"
	}
	parts := []string{}
	add := func(label string, v *int, unit string) {
		if v != nil {
			parts = append(parts, fmt.Sprintf("%s %d%s", label, *v, unit))
		}
	}
	add("Temp", d.Temperature.Current, " C")
	add("On", d.Power.Hours, " h")
	add("Endurance used", d.NVMe.Used, "%")
	add("Media errors", d.NVMe.Media, "")
	add("Warning flags", d.NVMe.Warning, "")
	for _, a := range d.ATA.Table {
		if label := map[int]string{5: "Reallocated", 197: "Pending", 198: "Uncorrectable"}[a.ID]; label != "" {
			add(label, a.Raw.Value, "")
			if a.Raw.Value != nil && *a.Raw.Value > 0 && state == "Passed" {
				state = "Review SMART log"
			}
		}
	}
	return strings.TrimSpace(name+"   "+d.Model) + "   /   " + state + "\n" + strings.Join(parts, "   |   ")
}
func health() (string, error) {
	tool, err := exec.LookPath("smartctl")
	if err != nil {
		candidates := []string{"/usr/sbin/smartctl"}
		if runtime.GOOS == "windows" {
			candidates = []string{filepath.Join(os.Getenv("ProgramFiles"), "smartmontools", "bin", "smartctl.exe")}
		}
		for _, p := range candidates {
			if filepath.IsAbs(p) {
				if _, e := os.Stat(p); e == nil {
					tool = p
					err = nil
					break
				}
			}
		}
		if err != nil {
			return "", errors.New("Install smartmontools to read SMART health. Pulse never requests elevated privileges.")
		}
	}
	ctx, cancel := context.WithTimeout(context.Background(), 30*time.Second)
	defer cancel()
	run := func(args ...string) ([]byte, int) {
		c := exec.CommandContext(ctx, tool, args...)
		c.Env = []string{}
		for _, v := range os.Environ() {
			if !strings.HasPrefix(strings.ToUpper(v), "PULSE_") {
				c.Env = append(c.Env, v)
			}
		}
		raw, _ := c.Output()
		return raw, c.ProcessState.ExitCode()
	}
	raw, _ := run("--scan-open", "-j")
	var scan struct{ Devices []struct{ Name, Type string } }
	if json.Unmarshal(raw, &scan) != nil || len(scan.Devices) == 0 {
		return "", errors.New("No readable SMART devices. Check smartctl permissions and drive support.")
	}
	lines := []string{}
	for _, d := range scan.Devices {
		if ctx.Err() != nil {
			lines = append(lines, "Scan timed out")
			break
		}
		if d.Name == "" || strings.HasPrefix(d.Name, "-") || d.Type == "" {
			continue
		}
		data, code := run("-j", "-a", "-d", d.Type, d.Name)
		lines = append(lines, describe(d.Name, data, code))
	}
	if len(lines) == 0 {
		return "", errors.New("No supported SMART devices")
	}
	return strings.Join(lines, "\n\n"), nil
}

var showMessage func(string, string)
