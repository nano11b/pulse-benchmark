package main

import (
	"bytes"
	"testing"
)

func TestSuiteFrames(t *testing.T) {
	var b bytes.Buffer
	if writeSuiteFrames(&b, [][]byte{[]byte("PLS4abc"), []byte("PLS4de")}) != nil || b.String() != "\x03\x00\x00\x00abc\x02\x00\x00\x00de" {
		t.Fatal("framing")
	}
	for _, r := range []string{"", "PLS4", "test0", "PLS4" + string(make([]byte, 6000))} {
		if writeSuiteFrames(&b, [][]byte{[]byte(r)}) == nil {
			t.Fatal("invalid frame")
		}
	}
}
