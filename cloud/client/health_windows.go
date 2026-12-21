package main

import (
	"syscall"
	"unsafe"
)

func init() {
	showMessage = func(subject, message string) {
		title, _ := syscall.UTF16PtrFromString("Pulse   /   " + subject)
		text, _ := syscall.UTF16PtrFromString(message)
		syscall.NewLazyDLL("user32.dll").NewProc("MessageBoxW").Call(0, uintptr(unsafe.Pointer(text)), uintptr(unsafe.Pointer(title)), 0x40)
	}
}
