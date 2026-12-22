@echo off
setlocal
pushd "%~dp0" || exit /b 1
if not exist build mkdir build
set CGO_ENABLED=0
set GOOS=windows
set GOARCH=amd64
set GOAMD64=v1
go -C cloud\client build -buildvcs=false -trimpath -ldflags="-s -w -X main.version=4.0.0" -o ..\..\build\pulse-cloud.exe . || goto fail
zig rc /:no-preprocess Cloud.rc build\Cloud.res || goto fail
zig c++ @scripts/windows.rsp || goto fail
popd
exit /b 0
:fail
popd
exit /b 1
