.PHONY: build
build:
	@rm -rf bin
	@mkdir bin
	@CGO_ENABLED=0 go build -o bin/CoopCompanion.exe -ldflags "-s -w" -trimpath -buildmode=exe -tags=windows main.go
