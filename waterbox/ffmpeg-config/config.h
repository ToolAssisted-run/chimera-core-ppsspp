/* chimera: FFmpeg's build configuration for this core. It is upstream's own
 * (PPSSPP keeps it by hand in ext/ffmpeg-build/config.h, in place of the one
 * FFmpeg's configure would write) with threads and run-time CPU detection
 * turned off, as this core built FFmpeg before upstream vendored it
 * (--disable-pthreads, --disable-runtime-cpudetect). PPSSPP asks the video
 * decoder for as many threads as the computer has processors; without
 * threads, decoding is the same work in the same order on every computer and
 * in both flavours of this core. Found ahead of upstream's file because
 * meson.build puts this folder first on FFmpeg's include path. */
#ifndef CHIMERA_FFMPEG_CONFIG_H
#define CHIMERA_FFMPEG_CONFIG_H

#include "../../extern/ppsspp/ext/ffmpeg-build/config.h"

#undef HAVE_THREADS
#define HAVE_THREADS 0
#undef HAVE_PTHREADS
#define HAVE_PTHREADS 0
#undef HAVE_W32THREADS
#define HAVE_W32THREADS 0
#undef CONFIG_FRAME_THREAD_ENCODER
#define CONFIG_FRAME_THREAD_ENCODER 0
#undef CONFIG_RUNTIME_CPUDETECT
#define CONFIG_RUNTIME_CPUDETECT 0

#endif
