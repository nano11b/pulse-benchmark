package main

import (
	"errors"
	"runtime"
	"syscall"
	"unsafe"
)

type blob struct {
	size uint32
	data *byte
}

func dpapi(op string, b []byte) ([]byte, error) {
	if len(b) == 0 {
		return nil, errors.New("empty key")
	}
	in := blob{uint32(len(b)), &b[0]}
	var out blob
	ok, _, err := syscall.NewLazyDLL("crypt32.dll").NewProc(op).Call(uintptr(unsafe.Pointer(&in)), 0, 0, 0, 0, 1, uintptr(unsafe.Pointer(&out)))
	runtime.KeepAlive(b)
	if ok == 0 {
		return nil, err
	}
	defer syscall.LocalFree(syscall.Handle(uintptr(unsafe.Pointer(out.data))))
	return append([]byte(nil), unsafe.Slice(out.data, out.size)...), nil
}
func protect(b []byte) ([]byte, error)   { return dpapi("CryptProtectData", b) }
func unprotect(b []byte) ([]byte, error) { return dpapi("CryptUnprotectData", b) }
