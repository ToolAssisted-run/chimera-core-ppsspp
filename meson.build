# chimera-core-ppsspp: PPSSPP in miniBox's sandbox, as a Chimera core.
#
#   guest (core.wbx)   sh waterbox/setup-guest.sh
#                      ninja -C build/meson-guest core.wbx
#   native reference   meson setup build/meson-native
#                      ninja -C build/meson-native
#
# Both flavors compile the SAME curated source set (waterbox/sources.sh) with
# the SAME defines, and the equivalence gate compares them frame for frame.
# Softgpu and the IR interpreter only: no UI, no hardware GPU backend, no
# networking backend, no retro achievements, no shader translation.
project('chimera-core-ppsspp', 'c', 'cpp',
  default_options: ['c_std=gnu11', 'cpp_std=c++20',
                    'optimization=2', 'debug=false', 'warning_level=0'])

pp = 'extern/ppsspp'
pp_abs = meson.current_source_dir() / pp
py = find_program('python3')
sh = find_program('sh')

# the submodule pin is pristine upstream; overlay the chimera patch set
# (idempotent - see docs/PLAN.md)
run_command(files('waterbox/apply-patches.sh'), check: true)

# miniBox provides the guest kit headers for the guest and the host library the
# sandbox driver loads.
mb = get_option('minibox_dir')
if mb == ''
  mb_candidate = meson.current_source_dir() / '../chimera/extern/chimera-common-minibox'
  if import('fs').is_dir(mb_candidate)
    mb = mb_candidate
  else
    error('pass -Dminibox_dir=<miniBox checkout> (or keep one at ../chimera/extern/chimera-common-minibox)')
  endif
endif

defs = [
  '-DNDEBUG', '-DHEADLESS', '-DSOFTGPU_ONLY', '-DHTTPS_NOT_AVAILABLE',
  '-DMASKED_PSP_MEMORY', '-DNO_MMAP',
  '-DSTACK_LINE_READER_BUFFER_SIZE=1024', '-DSFMT_MEXP=19937',
  '-D_7ZIP_ST', '-DZ7_ST', '-DCHIMERA_WATERBOX', '-DZSTD_DISABLE_ASM=1',
  '-DUSE_FFMPEG=1',
  # upstream's profiler is compiled in by default since v2.0 and switched on at
  # run time; this core has no use for it (it keeps a record for each thread)
  '-DNO_PROFILER',
  '-Wno-deprecated-declarations',
]
# The Vulkan renderer is the guest's only (chimera issue 248): what it draws
# with is the Vulkan device Chimera hands the core, and the reference flavour
# has no Chimera.
if meson.is_cross_build()
  defs += ['-DCHIMERA_GUEST_VK']
endif
add_project_arguments(defs, language: ['c', 'cpp'])

inc = include_directories(
  pp, pp / 'Common', pp / 'ext', pp / 'ext/zlib',
  pp / 'ext/libpng17', pp / 'ext/zstd/lib', pp / 'ext/snappy',
  pp / 'ext/cpu_features/include', pp / 'ext/libchdr/include',
  pp / 'ext/libchdr/deps/lzma-26.02/include', pp / 'ext/rapidjson/include',
  pp / 'ext/libzip', pp / 'ext/lzma-sdk',
  pp / 'ext/glslang',   # as upstream's build has it: glslang's headers name each other from here
  pp / 'ext/ffmpeg',    # FFmpeg's public headers, which PPSSPP includes as "libavcodec/..."
  'waterbox',
)

# ---- the curated source set ------------------------------------------------
# One definition, in waterbox/sources.sh, read by both flavors. It is described
# by shape ("all of Core except the websocket debugger"), so a pin bump that
# adds an emulation file is picked up and one that adds a UI backend is not.
sources_sh = files('waterbox/sources.sh')
lister = run_command(sources_sh, 'main', check: true)
core_sources = files(lister.stdout().strip().split('\n'))
chdr_deps_sources = files(run_command(sources_sh, 'chdr-deps', check: true).stdout().strip().split('\n'))
chdr_sources = files(run_command(sources_sh, 'chdr', check: true).stdout().strip().split('\n'))
lzmasdk_sources = files(run_command(sources_sh, 'lzmasdk', check: true).stdout().strip().split('\n'))

# The build stamps upstream's version string in rather than letting PPSSPP go
# looking for a git tree at runtime.
git_version = configure_file(
  output: 'git-version.cpp',
  capture: true,
  command: [sh, '-c',
    'printf \'const char *PPSSPP_GIT_VERSION = "%s-chimera";\\nconst bool PPSSPP_GIT_VERSION_NO_UPDATE = true;\\n\' "$(git -C ' + pp_abs + ' describe --tags --always 2>/dev/null || echo unknown)"'])

# PPSSPP reads its atlas, fonts and shaders from disk; a sandboxed core has no
# disk, so they are assembled into the binary as one blob plus a table.
assets = custom_target('assets',
  output: ['assets.s', 'assets-table.inc'],
  input: files('waterbox/build-assets.py'),
  command: [py, '@INPUT@', '--embed', pp_abs / 'assets', '@OUTDIR@'])

# memory-assets.cpp includes the generated table; this is what makes meson
# generate it first.
assets_table = declare_dependency(sources: [assets[1]])

# ---- ffmpeg ----------------------------------------------------------------
# The part of FFmpeg 3.0.2 PPSSPP uses, which upstream carries in ext/ffmpeg
# and builds with no configure step: a hand-kept config.h and a list of files
# (ext/ffmpeg-build). Decoders only, no assembly, no architecture-specific
# code. This core's config.h (waterbox/ffmpeg-config) is upstream's with
# threads and run-time CPU detection off, so what FFmpeg computes is a
# function of its input and not of the host. It is first on the include path,
# ahead of upstream's, which it includes.
ffmpeg_lib = static_library('ffmpeg',
  files(run_command(sources_sh, 'ffmpeg', check: true).stdout().strip().split('\n')),
  include_directories: include_directories('waterbox/ffmpeg-config', pp / 'ext/ffmpeg-build', pp / 'ext/ffmpeg'),
  c_args: ['-DHAVE_AV_CONFIG_H', '-D_ISOC99_SOURCE', '-D_FILE_OFFSET_BITS=64', '-D_LARGEFILE_SOURCE',
           '-w', '-Werror=implicit-function-declaration'])

# ---- the vendored archives -------------------------------------------------
# libchdr and the 7z sdk each bundle an LZMA. Upstream keeps them in separate
# archives so the duplicate symbols resolve from whichever the linker meets
# first, and the link order below preserves that.
chdr_deps_lib = static_library('chdr-deps', chdr_deps_sources, include_directories: inc)
# as upstream's ext/libchdr-build: PPSSPP's own zlib and zstd, not the copies libchdr bundles
chdr_lib = static_library('chdr', chdr_sources, include_directories: inc,
  c_args: ['-DCHDR_SYSTEM_ZLIB', '-DCHDR_SYSTEM_ZSTD'])

# ---- the Vulkan renderer's libraries (guest only) ---------------------------
# glslang compiles the GLSL PPSSPP writes into SPIR-V, SPIRV-Cross reads a
# compiled shader back, and the guest half of miniBox's Vulkan bridge is a
# wrapper per Vulkan command that hands the call to the frontend - generated
# from the SHARED list in miniBox, so an opcode means here what it means there.
vk_sources = []
vk_libs = []
if meson.is_cross_build()
  vk_sources = files(run_command(sources_sh, 'vulkan', check: true).stdout().strip().split('\n'))
  # "-Dthread_local=": glslang keeps its allocator per thread. The guest has
  # one thread that compiles shaders, so the variables are ordinary ones.
  vk_libs += static_library('glslang',
    files(run_command(sources_sh, 'glslang', check: true).stdout().strip().split('\n')),
    include_directories: include_directories(pp / 'ext/glslang', pp / 'ext/glslang-build', pp / 'ext'),
    cpp_args: ['-DENABLE_OPT=0', '-Dthread_local=', '-w'])
  vk_libs += static_library('spirv-cross',
    files(run_command(sources_sh, 'spirv-cross', check: true).stdout().strip().split('\n')),
    cpp_args: ['-DSPIRV_CROSS_EXCEPTIONS_TO_ASSERTIONS', '-w'])
  vk_mb = meson.get_external_property('minibox_dir')
  vk_bridge = custom_target('vk-bridge',
    output: ['vk-bridge-guest.c', 'vk-bridge-ops.h', 'vk-bridge-host.inc'],
    command: [py, vk_mb / 'source/vk/gen-vk-bridge.py',
      vk_mb / 'extern/vulkan-headers/registry/vk.xml',
      vk_mb / 'source/vk/vk-entry-points.txt', '@OUTDIR@'],
    # made again when miniBox changes any of them: a header left from an
    # older generator does not compile against the newer vk-host.c
    depend_files: files(vk_mb / 'source/vk/gen-vk-bridge.py',
      vk_mb / 'extern/vulkan-headers/registry/vk.xml', vk_mb / 'source/vk/vk-entry-points.txt'))
  vk_libs += static_library('vk-bridge-guest', [files(vk_mb / 'source/vk/vk-guest.c'), vk_bridge[0], vk_bridge[1]],
    c_args: ['-I' + vk_mb / 'source/vk', '-I' + vk_mb / 'extern/vulkan-headers/include', '-I' + meson.current_build_dir()])
endif
lzmasdk_lib = static_library('lzmasdk', lzmasdk_sources, include_directories: inc)

driver_sources = files(
  'waterbox/psp-driver.cpp',
  'waterbox/memory-assets.cpp',
  'waterbox/ram-filesystem.cpp',
)

if meson.is_cross_build()
  # ---- the guest: core.wbx --------------------------------------------------
  # miniBox's musl + libstdc++ toolchain arrives through the cross file
  # (waterbox/setup-guest.sh). Two things here are PPSSPP's own:
  # -z stack-size, because musl takes the default THREAD stack size from
  # PT_GNU_STACK and its 128KB overflows under PPSSPP's loader (glibc gives
  # 8MB); and the guest syscall stubs, which stand in for what a sandbox has
  # no kernel to provide.
  mbdir = meson.get_external_property('minibox_dir')
  mbuild = meson.get_external_property('minibox_build')
  sr = meson.get_external_property('guest_sysroot')

  executable('core',
    core_sources + vk_sources + driver_sources + [assets[0], git_version] + files(
      'waterbox/waterbox.cpp',
      'waterbox/vk-shim.cpp',
      'waterbox/guest-stubs/guest-syscalls.cpp'),
    name_suffix: 'wbx',
    include_directories: inc,
    dependencies: [assets_table],
    link_with: [chdr_deps_lib, chdr_lib, lzmasdk_lib, ffmpeg_lib] + vk_libs,
    link_args: [
      '-static', '-no-pie',
      '-Wl,--eh-frame-hdr', '-Wl,-O2', '-Wl,--no-relax',
      '-Wl,-z,stack-size=8388608',
      '-T', mbdir / 'source/guest/linkscript.T',
      '-Wl,-u,pthread_once', '-Wl,-u,pthread_cond_wait',
      '-Wl,-u,pthread_cond_broadcast', '-Wl,-u,pthread_key_create',
      mbuild / 'source/guest/cxxglue.c.o',
      mbuild / 'source/guest/emulibc.c.o',
      '-L' + sr / 'lib', '-lstdc++', '-lgcc', '-lgcc_eh', '-lc'])
else
  # ---- the native reference and the sandbox driver --------------------------
  # musl's libm, shadowing glibc's: the guest computes with musl's math, and the
  # reference must compute with the SAME math or the float decode paths diverge.
  # (That was a real gate failure, not a precaution - see docs/PLAN.md.)
  message('building musl\'s libm for the reference if it is not already built...')
  run_command(files('waterbox/build-muslmath.sh'), '-m', mb, check: true)
  muslmath = meson.current_source_dir() / 'waterbox/obj-native/libmuslmath.a'

  threads = dependency('threads')
  dl = meson.get_compiler('c').find_library('dl', required: false)
  rt = meson.get_compiler('c').find_library('rt', required: false)

  executable('run-native',
    core_sources + driver_sources + [assets[0], git_version] + files('waterbox/run-native.cpp'),
    include_directories: inc,
    dependencies: [assets_table, threads, dl, rt],
    link_with: [chdr_deps_lib, chdr_lib, lzmasdk_lib, ffmpeg_lib],
    link_args: [muslmath])

  # The host library lives in whichever miniBox build dir was configured. The
  # C flavor (meson-linux) and the C++ flavor (meson-cpp) both build it, and
  # this core only ever needs the C++ one, so accept either rather than force a
  # second miniBox build just to get libminiboxhost.so.
  fs = import('fs')
  mbhost = ''
  foreach candidate : ['build/meson-linux', 'build/meson-cpp']
    if mbhost == '' and fs.exists(mb / candidate / 'source/host/libminiboxhost.so')
      mbhost = mb / candidate / 'source/host'
    endif
  endforeach
  if mbhost == ''
    error('no libminiboxhost.so under ' + mb + '/build/{meson-linux,meson-cpp}; build miniBox first')
  endif
  # run-wbx carries the host half of miniBox's Vulkan bridge, generated from
  # the list the guest's wrappers are generated from, and hands it to the core
  # when CHIMERA_GPU asks. Vulkan is looked for when a run starts: nothing is
  # needed to build this, and a computer without a driver runs the rest.
  vk_bridge_host = custom_target('vk-bridge',
    output: ['vk-bridge-guest.c', 'vk-bridge-ops.h', 'vk-bridge-host.inc'],
    command: [py, mb / 'source/vk/gen-vk-bridge.py',
      mb / 'extern/vulkan-headers/registry/vk.xml',
      mb / 'source/vk/vk-entry-points.txt', '@OUTDIR@'],
    depend_files: files(mb / 'source/vk/gen-vk-bridge.py',
      mb / 'extern/vulkan-headers/registry/vk.xml', mb / 'source/vk/vk-entry-points.txt'))
  executable('run-wbx', files('waterbox/run-wbx.c', mb / 'source/vk/vk-host.c') + [vk_bridge_host[1], vk_bridge_host[2]],
    c_args: ['-I' + mb / 'source/host', '-DCHIMERA_VK_BRIDGE', '-I' + mb / 'source/vk',
      '-I' + mb / 'extern/vulkan-headers/include', '-I' + meson.current_build_dir()],
    dependencies: [dl],
    link_args: [mbhost / 'libminiboxhost.so', '-Wl,-rpath,' + mbhost])
endif
