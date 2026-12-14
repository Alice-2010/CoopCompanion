# Recursively find C++ sources without relying on platform-specific shell commands.
rwildcard = $(foreach path,$(wildcard $(1)*),$(call rwildcard,$(path)/,$(2)) $(filter $(subst *,%,$(2)),$(path)))
build_files := $(call rwildcard,./src,*.cpp)
# Do not link d3d9.lib: this DLL *is* the d3d9 proxy and must load System32\d3d9.dll at runtime.
link_libs = bcrypt.lib ws2_32.lib resource.res

.PHONY: build
build:
	@rm -rf bin
	@mkdir bin
	@rc resource.rc
	@cl /O2 /Iinclude /Iinclude\\libs\\imgui /Iinclude\\memory /Fd:bin\\d3d9.pdb /Fe:bin\\d3d9.dll /Fo:bin\\ /std:c++20 $(build_files) /LD /link /DEF:d3d9.def /MAP:bin\\d3d9.map /DEBUG $(link_libs)
