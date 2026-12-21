CXX ?= g++
CXXFLAGS ?= -O2 -Wall -Wextra
PYTHON ?= /usr/bin/python3
.PHONY: all test deb clean
all: linux/libpulsebench.so
linux/libpulsebench.so: linux/engine.cpp linux/Orbit.h Kernels.h
	$(CXX) $(CXXFLAGS) -std=c++17 -ffp-contract=off -pthread -fPIC -shared -Wl,-z,relro,-z,now -o $@ $< -l:libepoxy.so.0
test: all
	$(PYTHON) -m unittest discover -s tests -v
deb: all
	sh linux/package.sh
clean:
	rm -f linux/libpulsebench.so
	rm -rf build/deb

build/pulse-cloud: $(wildcard cloud/client/*.go) cloud/client/go.mod
	mkdir -p build
	cd cloud/client && CGO_ENABLED=0 go build -trimpath -ldflags="-s -w" -o ../../build/pulse-cloud .
deb: build/pulse-cloud

# Test-only binary accepts loopback overrides. Never package this helper.
build/pulse-cloud-test: $(wildcard cloud/client/*.go) cloud/client/go.mod
	mkdir -p build
	cd cloud/client && CGO_ENABLED=0 go build -trimpath -ldflags="-s -w -X main.development=yes" -o ../../build/pulse-cloud-test .
