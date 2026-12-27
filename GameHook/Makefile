# Recursively find C++ sources without relying on platform-specific shell commands.
rwildcard = $(foreach path,$(wildcard $(1)*),$(call rwildcard,$(path)/,$(2)) $(filter $(subst *,%,$(2)),$(path)))
build_files := $(call rwildcard,./src,*.cpp) \
	./libs/imgui/imgui.cpp \
	./libs/imgui/imgui_draw.cpp \
	./libs/imgui/imgui_tables.cpp \
	./libs/imgui/imgui_widgets.cpp \
	./libs/imgui/backends/imgui_impl_dx9.cpp \
	./libs/imgui/backends/imgui_impl_win32.cpp \
	./libs/ViGEmClient/src/ViGEmClient.cpp \
# Do not link d3d9.lib: this DLL *is* the d3d9 proxy and must load System32\d3d9.dll at runtime.
link_libs = bcrypt.lib ws2_32.lib setupapi.lib XInput.lib resource.res

.PHONY: build
build: clean
	@mkdir bin
	@rc resource.rc
	@cl /O2 \
		/D_X86_ \
		/Iinclude \
		/Ilibs\\imgui \
		/Ilibs\\imgui\\backends \
		/Ilibs\\nlohmann\\json\\include \
		/Ilibs\\ViGEmClient\\src \
		/Ilibs\\ViGEmClient\\include \
		/Ilibs\\ViGEmClient\\include\\km \
		/Fd:bin\\d3d9.pdb \
		/Fe:bin\\d3d9.dll \
		/Fo:bin\\ \
		/std:c++20 \
		$(build_files) \
		/LD \
		/link /DEF:d3d9.def \
			/MAP:bin\\d3d9.map \
			/DEBUG \
			$(link_libs)


.PHONY: clean
clean:
	@rm -rf bin
	@rm -f resource.res
