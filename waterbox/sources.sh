#!/bin/sh
# The curated PPSSPP source set: what the Chimera core compiles of upstream, and
# nothing else. Both flavors of the build read it from here - the guest
# (core.wbx) and the native reference the equivalence gate compares against -
# so there is one answer to "which sources are this core", not two that drift.
#
# It is a script rather than a list because the set is described by SHAPE, not
# by enumeration: "all of Core except the websocket debugger", "the compute half
# of Common", "softgpu and what it uses". A pin bump that adds a file to Core
# should be picked up; a pin bump that adds a UI backend should not.
#
# Prints paths relative to the repository root, one per line.
#
# Usage: sources.sh [main|chdr|chdr-deps|lzmasdk|ffmpeg|vulkan|glslang|spirv-cross]
set -eu
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/.." && pwd)"
pp="extern/ppsspp"
cd "$root"

# find(1) with the exclusions spelled as a grep, so each one can carry its
# reason next to it rather than hiding in a filter-out chain.
core_srcs() {
	find "$pp/Core" \( -name '*.cpp' -o -name '*.c' \) | grep -v \
		-e "^$pp/Core/Debugger/WebSocket" \
		-e "^$pp/Core/RetroAchievements.cpp$" \
		-e "^$pp/Core/Util/PortManager.cpp$" \
		-e "^$pp/Core/MIPS/MIPSAsm.cpp$" \
		-e "^$pp/Core/WebServer.cpp$" \
		-e "^$pp/Core/EmuThread.cpp$" \
		-e "^$pp/Core/CmdLine.cpp$"
}

# Common: the compute/emu-support subset. No UI, no VR, no GPU backend
# runtimes, no platform text renderers.
common_srcs() {
	ls "$pp"/Common/*.cpp "$pp"/Common/*.c 2>/dev/null | grep -v -e "^$pp/Common/PathBrowser.cpp$"
	for d in Crypto Data File Input Log Math Serialize Thread; do
		find "$pp/Common/$d" \( -name '*.cpp' -o -name '*.c' \)
	done | grep -v -e "^$pp/Common/File/PathBrowser.cpp$"
	for f in \
		GPU/GPUBackendCommon.cpp GPU/Shader.cpp GPU/ShaderWriter.cpp GPU/thin3d.cpp \
		Net/HTTPClient.cpp Net/HTTPHeaders.cpp Net/HTTPRequest.cpp Net/HTTPServer.cpp \
		Net/NetBuffer.cpp Net/Resolve.cpp Net/Sinks.cpp Net/URL.cpp \
		System/Display.cpp System/OSD.cpp System/Request.cpp \
		Render/TextureAtlas.cpp Render/DrawBuffer.cpp Render/DropShadow.cpp Render/Text/draw_text.cpp
	do
		echo "$pp/Common/$f"
	done
}

# GPU: softgpu and the shared machinery it uses.
gpu_srcs() {
	ls "$pp"/GPU/*.cpp 2>/dev/null
	find "$pp/GPU/Common" "$pp/GPU/Software" "$pp/GPU/Debugger" \( -name '*.cpp' -o -name '*.c' \)
}

# ext: the small self-contained vendored libraries the above reference.
ext_srcs() {
	ls "$pp"/ext/zlib/*.c
	ls "$pp"/ext/libpng17/*.c | grep -v -e "^$pp/ext/libpng17/pngtest.c$"
	ls "$pp"/ext/at3_standalone/*.cpp
	ls "$pp"/ext/libkirk/*.c
	echo "$pp/ext/sfmt19937/SFMT.c"
	echo "$pp/ext/cityhash/city.cpp"
	echo "$pp/ext/xxhash.c"
	echo "$pp/ext/gason/gason.cpp"
	echo "$pp/ext/jpge/jpgd.cpp"
	echo "$pp/ext/jpge/jpge.cpp"
	ls "$pp"/ext/udis86/*.c
	echo "$pp/ext/disarm.cpp"
	echo "$pp/ext/riscv-disas.cpp"
	echo "$pp/ext/loongarch-disasm.cpp"
	ls "$pp"/ext/snappy/*.cpp
	find "$pp/ext/zstd/lib/common" "$pp/ext/zstd/lib/compress" "$pp/ext/zstd/lib/decompress" -name '*.c'
	echo "$pp/ext/cpu_features/src/impl_x86_linux_or_android.c"
	echo "$pp/ext/cpu_features/src/filesystem.c"
	echo "$pp/ext/cpu_features/src/stack_line_reader.c"
	echo "$pp/ext/cpu_features/src/string_view.c"
	# lua: the library, not its three command-line front ends
	ls "$pp"/ext/lua/*.c | grep -v -e "^$pp/ext/lua/lua.c$" -e "^$pp/ext/lua/luac.c$" -e "^$pp/ext/lua/onelua.c$"
	echo "$pp/ext/aemu_postoffice/client/postoffice.c"
	echo "$pp/ext/aemu_postoffice/client/postoffice_mem_stdc.c"
	echo "$pp/ext/aemu_postoffice/client/mutex_impl_cpp.cpp"
	echo "$pp/ext/aemu_postoffice/client/delay_impl_cpp.cpp"
	echo "$pp/ext/aemu_postoffice/client/log_impl_ppsspp.cpp"
	echo "$pp/ext/aemu_postoffice/client/sock_impl_linux.c"
	echo "$pp/ext/aemu_postoffice/client/list.c"
	echo "$pp/ext/aemu_postoffice/client/enet.c"
	echo "$pp/ext/aemu_postoffice/adhocctl/client/adhocctl.c"
	echo "$pp/ext/aemu_postoffice/adhocctl/client/adhocctl_mem.c"
	# the relay server's semaphore, which its class holds; the server itself
	# is a stub (waterbox/stubs/PostofficeServer.cpp)
	echo "$pp/ext/aemu_postoffice/server_cpp/semaphore.cpp"
	# libdeflate's compressor alone, for writing CSO files, as upstream builds it
	echo "$pp/ext/libdeflate/lib/deflate_compress.c"
	echo "$pp/ext/libdeflate/lib/utils.c"
	echo "$pp/ext/xbrz/xbrz.cpp"
	echo "$pp/ext/basis_universal/basisu_transcoder.cpp"
	# libzip: POSIX only - no Windows crypto, no winzip AES, no UWP randomness
	ls "$pp"/ext/libzip/*.c | grep -v \
		-e "^$pp/ext/libzip/zip_random_uwp.c$" \
		-e "^$pp/ext/libzip/zip_random_win32.c$" \
		-e "^$pp/ext/libzip/zip_source_file_win32" \
		-e "^$pp/ext/libzip/zip_source_winzip_aes" \
		-e "^$pp/ext/libzip/zip_winzip_aes.c$" \
		-e "^$pp/ext/libzip/zip_crypto"
}

# libchdr and the 7z sdk each bundle an LZMA; upstream keeps them apart as two
# static libraries and so do we (same-named symbols resolve from whichever
# archive the linker meets first, matching the CMake build). Upstream's own
# build of libchdr (ext/libchdr-build) takes the LZMA decoder alone from its
# deps, uses PPSSPP's zlib and zstd, and the dr_flac backend.
chdr_srcs() {
	echo "$pp/ext/libchdr/deps/lzma-26.02/src/LzmaDec.c"
	ls "$pp"/ext/libchdr/src/*.c
}

lzmasdk_srcs() {
	for f in 7zArcIn.c 7zBuf.c 7zCrc.c 7zCrcOpt.c 7zDec.c 7zFile.c 7zStream.c Bcj2.c Bra.c Bra86.c Delta.c Lzma2Dec.c LzmaDec.c; do
		echo "$pp/ext/lzma-sdk/$f"
	done
}

# FFmpeg, as upstream vendors it in ext/ffmpeg: the files its build list
# (ext/ffmpeg-build/sources.mk) names, less the threading ones. This core
# builds FFmpeg without threads (waterbox/ffmpeg-config/config.h), so that
# decoding never depends on how many processors the host has.
ffmpeg_srcs() {
	grep -o -E 'lib[a-z]+/[A-Za-z0-9_/]+\.c' "$pp/ext/ffmpeg-build/sources.mk" | grep -v \
		-e "^libavcodec/pthread" \
		-e "^libavcodec/frame_thread_encoder.c$" \
		| sed "s|^|$pp/ext/ffmpeg/|"
}

# The Vulkan renderer (chimera issue 248), compiled for the guest only: the
# reference flavour has no Chimera to hand it a Vulkan device. PPSSPP's Vulkan
# backend and the layer under it, the memory allocator, and the translator its
# post-processing shaders go through.
vulkan_srcs() {
	# (not the debug overlay: it draws through the UI, which this core has none of)
	ls "$pp"/GPU/Vulkan/*.cpp "$pp"/Common/GPU/Vulkan/*.cpp | grep -v -e "/DebugVisVulkan.cpp$"
	echo "$pp/Common/GPU/ShaderTranslation.cpp"
	echo "$pp/ext/vma/vk_mem_alloc.cpp"
}

# glslang, which turns the GLSL PPSSPP writes into SPIR-V: the front end and
# the SPIR-V writer, without the optimiser (SPIRV-Tools) and without HLSL.
glslang_srcs() {
	g="$pp/ext/glslang"
	find "$g/glslang/MachineIndependent" "$g/glslang/GenericCodeGen" -name '*.cpp'
	echo "$g/glslang/OSDependent/Unix/ossource.cpp"
	echo "$g/OGLCompilersDLL/InitializeDll.cpp"
	find "$g/SPIRV" -maxdepth 1 -name '*.cpp' | grep -v -e "/SpvTools.cpp$"
}

# SPIRV-Cross, which ShaderTranslation.cpp reads a compiled shader back with.
spirvcross_srcs() {
	for f in spirv_cross spirv_cross_util spirv_cfg spirv_cross_parsed_ir spirv_parser spirv_glsl; do
		echo "$pp/ext/SPIRV-Cross/$f.cpp"
	done
}

case "${1:-main}" in
	vulkan) vulkan_srcs | sort ;;
	glslang) glslang_srcs | sort ;;
	spirv-cross) spirvcross_srcs | sort ;;
	main)
		{ core_srcs; common_srcs; gpu_srcs; ext_srcs; ls waterbox/stubs/*.cpp; } | sort
		;;
	# the lzma the libchdr deps carry, which upstream compiles with the
	# __SWITCH__ workaround; kept apart because only these files get it
	chdr-deps) chdr_srcs | grep '/deps/' | sort ;;
	chdr) chdr_srcs | grep -v '/deps/' | sort ;;
	lzmasdk) lzmasdk_srcs | sort ;;
	ffmpeg) ffmpeg_srcs | sort ;;
	*) echo "usage: sources.sh [main|chdr|chdr-deps|lzmasdk|ffmpeg|vulkan|glslang|spirv-cross]" >&2; exit 2 ;;
esac
