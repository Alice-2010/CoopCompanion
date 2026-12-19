.PHONY: build
build: clean
	@mkdir bin
	@CGO_ENABLED=0 go build -o bin/CoopCompanion.exe -ldflags "-s -w" -trimpath -buildmode=exe main.go


.PHONY: clean
clean:
	@rm -rf bin
