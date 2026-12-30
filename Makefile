# OpenBOR multi-engine libretro core
#
#   make                       build for the host (Linux/BSD, macOS, Windows/MinGW)
#   make ENGINES="6391 7555"   choose the engine versions to include
#   make ENGINES_EXTRA="4456 7142"  add extra engines (tools/engines_extra.txt;
#                              ENGINES_EXTRA=all: every one); manual choice only
#   make platform=win          cross/MinGW build
#   make platform=android      Android arm64-v8a libretro core build (NDK clang:
#                              CC=<ndk>/aarch64-linux-android26-clang etc.)
#   make DEBUG=1               unoptimised build with symbols
#   make SYSTEM_ZLIB=1 SYSTEM_LIBPNG=1 SYSTEM_VORBIS=1
#                              link against system libraries instead of deps/
#   make standalone            the same engines as a program with an SDL2
#                              host (no frontend needed): romsetbor / romsetbor.exe,
#                              engine chosen with --engine (standalone/main.c);
#                              SDL2_CONFIG=<path to sdl2-config> for another SDL2
#                              (Windows: linked statically, one .exe); accepts
#                              .pak, unpacked folders and single-game .zip

CORE_DIR := .
.DEFAULT_GOAL := all
TARGET_NAME ?= romsetbor

ifeq ($(platform),)
   platform = unix
   ifeq ($(shell uname -s),)
      platform = win
   else ifneq ($(findstring MINGW,$(shell uname -s)),)
      platform = win
   else ifneq ($(findstring MSYS,$(shell uname -s)),)
      platform = win
   else ifneq ($(findstring Darwin,$(shell uname -s)),)
      platform = osx
   endif
endif

GIT_VERSION := $(shell git rev-parse --short HEAD 2>/dev/null)
ifneq ($(GIT_VERSION),)
   DEFINES += -DGIT_VERSION=\"\ $(GIT_VERSION)\"
endif

CC ?= gcc
# windres: derived from CC (x86_64-w64-mingw32-gcc[-posix|-win32] -> ...-windres,
# plain gcc -> windres); pass WINDRES=... to override.
WINDRES_GUESS := $(patsubst %gcc-posix,%windres,$(patsubst %gcc-win32,%windres,$(patsubst %gcc,%windres,$(CC))))
ifeq ($(WINDRES_GUESS),$(CC))
   WINDRES_GUESS := windres
endif
# use the prefixed tool only when it exists (MSYS2 often ships only windres)
WINDRES ?= $(shell if command -v $(WINDRES_GUESS) >/dev/null 2>&1; then echo $(WINDRES_GUESS); else echo windres; fi)
OBJCOPY ?= objcopy
OBJDUMP ?= objdump
LIBS := -lm
SYM_PREFIX :=
STANDALONE_LDFLAGS :=

# A libretro save state holds addresses inside the core, so the core is linked
# for a fixed address (Windows x64 and Linux x86_64). The full core gets its
# own. A core that is moved anyway refuses older states instead of using them.
FB_CORE_BASE := 0x2B0000000000
ifneq ($(findstring full,$(TARGET_NAME)),)
   FB_CORE_BASE := 0x2B4000000000
endif
FB_X86_64 := $(findstring x86_64,$(shell $(CC) -dumpmachine))
ifneq ($(FB_X86_64),)
   ifneq ($(filter unix win,$(platform)),)
      DEFINES += -DFB_CORE_BASE=$(FB_CORE_BASE)ULL
   endif
endif

ifeq ($(platform), unix)
   TARGET  := $(TARGET_NAME)_libretro.so
   fpic    := -fPIC
   SHARED  := -shared -Wl,--version-script=$(CORE_DIR)/link.T -Wl,--no-undefined
   ifneq ($(FB_X86_64),)
      SHARED += -Wl,-Ttext-segment=$(FB_CORE_BASE)
   endif
   DEFINES += -DLINUX -DFB_STATE_REGIONS
   FB_WRAP_LDFLAGS := -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup
else ifeq ($(platform), osx)
   TARGET  := $(TARGET_NAME)_libretro.dylib
   fpic    := -fPIC
   # Same packed-pointer alignment issue as the standalone executable below:
   # arm64 Mach-O linkers reject 4-byte-aligned relocated pointers when chained
   # fixups are enabled, so use classic rebase/bind fixups for the dylib too.
   SHARED  := -dynamiclib -Wl,-no_fixup_chains
   DEFINES += -DLINUX -DDARWIN
   SYM_PREFIX := _
   # Legacy OpenBOR headers use #pragma pack(4), placing some relocated
   # pointers on 4-byte boundaries. Modern arm64 Mach-O linkers reject those
   # when chained fixups are enabled, so use classic rebase/bind fixups for
   # the macOS standalone executable.
   STANDALONE_LDFLAGS += -Wl,-no_fixup_chains
   ifneq ($(arch),)
      CFLAGS  += -arch $(arch)
      LDFLAGS += -arch $(arch)
   endif
else ifeq ($(platform), win)
   TARGET  := $(TARGET_NAME)_libretro.dll
   SHARED  := -shared -static -static-libgcc -Wl,--version-script=$(CORE_DIR)/link.T -Wl,--no-undefined
   ifneq ($(FB_X86_64),)
      SHARED += -Wl,--image-base=$(FB_CORE_BASE),--disable-dynamicbase,--disable-high-entropy-va
   endif
   # Windows 7 and newer (libvpx's threads need Vista; older MinGW
   # toolchains default to XP)
   DEFINES += -DWIN -D_WIN32_WINNT=0x0601 -DFB_STATE_REGIONS
   LIBS    += -lpsapi
   FB_WRAP_LDFLAGS := -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup,--wrap=_strdup
   STANDALONE_LDFLAGS += -Wl,--disable-dynamicbase,--disable-high-entropy-va
   # libretro DLL only: RetroArch passes UTF-8 paths (common/fb_utf8_wrap.c)
   FB_UTF8_WRAPPED := fopen open mkdir rmdir unlink remove rename stat _stat64 stat64 stat64i32 __imp__fullpath \
      getenv opendir readdir closedir __imp__mkdir __imp__rmdir __imp__unlink \
      __imp__stat64 __imp_CreateDirectoryA __imp_GetFileAttributesExA \
      __imp_MoveFileExA __imp_GetModuleFileNameA __imp_GetFinalPathNameByHandleA
   FB_UTF8_LDFLAGS := $(foreach s,$(FB_UTF8_WRAPPED),-Wl,--wrap=$(s))
else ifeq ($(platform), android)
   # RetroArch Android loads <core>_libretro_android.so. Built with the NDK
   # clang wrapper (for example aarch64-linux-android26-clang) and llvm-objcopy.
   TARGET  := $(TARGET_NAME)_libretro_android.so
   fpic    := -fPIC
   # 16 KiB page alignment for Android 15+ arm64 devices.
   SHARED  := -shared -Wl,--version-script=$(CORE_DIR)/link.T -Wl,--no-undefined -Wl,-z,max-page-size=16384
   DEFINES += -DLINUX -DFB_STATE_REGIONS
   FB_WRAP_LDFLAGS := -Wl,--wrap=malloc,--wrap=calloc,--wrap=realloc,--wrap=free,--wrap=strdup
else
   $(error Unsupported platform '$(platform)')
endif

include Makefile.common

ifeq ($(platform), osx)
   # macOS has no <malloc.h>; the shim maps it to <stdlib.h> and provides a
   # zeroed mallinfo() for the engines' memory-usage log lines.
   INCFLAGS += -I$(CORE_DIR)/compat/macos
   # Engine sources call strcasecmp/strncasecmp via stricmp macros; make sure
   # the declarations from <strings.h> are always visible to clang.
   CFLAGS += -include strings.h
endif

# WebM playback (engine 8025_webm) decodes in threads (Win32 threads on Windows)
ifneq ($(filter 8025_webm,$(ENGINES_BUILT)),)
   # bionic (Android) has pthread in libc and no separate -lpthread library.
   ifneq ($(filter unix osx,$(platform)),)
      LIBS += -lpthread
   endif
endif

ifeq ($(SYSTEM_ZLIB), 1)
   LIBS += -lz
endif
ifeq ($(SYSTEM_LIBPNG), 1)
   LIBS += -lpng
endif
ifeq ($(SYSTEM_VORBIS), 1)
   LIBS += -lvorbisfile -lvorbis -logg
endif

# the bundled libpng is built without its SIMD files (NEON is on by default on ARM)
DEFINES += -D__LIBRETRO__ -DPNG_NO_CONFIG_H -DPNG_ARM_NEON_OPT=0 -DPNG_MIPS_MSA_OPT=0 -DPNG_POWERPC_VSX_OPT=0

ifeq ($(DEBUG), 1)
   CFLAGS += -O0 -g -DDEBUG
else
   CFLAGS += -O2 -DNDEBUG
endif

# -MMD -MP: header dependencies (obj/**/*.d)
CFLAGS += -MMD -MP
CFLAGS += -std=gnu99 -fsigned-char -fno-strict-aliasing -fno-common -Wall \
          -Wno-unused-variable -Wno-unused-but-set-variable -Wno-unused-function \
          $(fpic) $(DEFINES) $(INCFLAGS)
# The bundled upstream OpenBOR engine sources (2003-2024) and the bundled
# third-party deps carry many legacy -Wall diagnostics (fixed-size strncpy/
# strncat/snprintf idioms, K&R-era casts and unused comma expressions). They
# are imported engines, so keep -Wall for host code and silence only those
# legacy categories so the release build logs are warning-free. The engine
# 7530 warnings and all common/standalone warnings are fixed at the source.
CFLAGS += -Wno-stringop-truncation -Wno-stringop-overflow \
          -Wno-format-truncation -Wno-format-overflow \
          -Wno-misleading-indentation -Wno-pointer-to-int-cast \
          -Wno-address -Wno-multistatement-macros -Wno-memset-elt-size \
          -Wno-maybe-uninitialized -Wno-tautological-compare \
          -Wno-enum-int-mismatch -Wno-unused-value

# Objects go to obj/<platform>/; each engine has its own subdirectory, as
# the same sources can be compiled for two engines (8025 and 8025_webm).
OBJDIR := obj/$(platform)$(if $(filter 1,$(DEBUG)),-debug)

# The shared objects (libretro.c's engine table) depend on the set of engines,
# so each set gets its own directory: std (main engines only) or x<hash> (with
# extras); the engines' own objects are the same in every set and are shared.
ENGINES_EXTRA_SET := $(sort $(ENGINES_EXTRA))
ifeq ($(ENGINES_EXTRA_SET),)
   ENGINE_SET := std
else
   ENGINE_SET := x$(shell echo '$(ENGINES_EXTRA_SET)' | md5sum | cut -c1-8)
   ifeq ($(ENGINES_EXTRA_SET),$(sort $(ENGINES_EXTRA_LIST)))
      DEFINES += -DOB_BUILD_FLAVOR=\"\ full\"
   else
      DEFINES += -DOB_BUILD_FLAVOR=\"\ extra\"
   endif
endif
# The set's objects (libretro.c's engine table, the save-state base in
# FB_CORE_BASE, the standalone host) also depend on the main engine list and
# the platform, which are not in the name above: hash them into the directory
# too, so a change of TARGET_NAME or ENGINES never reuses stale objects.
# (The engines' own objects use none of these macros and stay shared.)
ENGINE_SET := $(ENGINE_SET)-$(shell echo '$(platform) $(FB_CORE_BASE) $(sort $(ENGINES_BUILT))' | md5sum | cut -c1-8)

OBJECTS := $(patsubst %.c,$(OBJDIR)/$(ENGINE_SET)/%.o,$(SOURCES_C))

# ---------------------------------------------------------------------------
# Each engine version is compiled with its own include paths, partially
# linked into one object and every global symbol except its ob_engine_<ver>
# accessor is made local, so several engines can coexist in the core.
# Only engines with save-state glue get per-engine .data/.bss output sections
# (PE has a 96-section limit; the full build has 43 engines).
# ---------------------------------------------------------------------------
FB_STATE_ENGINES := 3711 4153 6330 6330_lns 6391 7555 7735 8025 8025_webm
# Extra builds with save states. Their .data/.bss are found between two marker
# objects instead (common/fb_state_mark.c): no more sections are needed.
FB_STATE_EXTRA_ENGINES := 4432 4453 4456 4574 4580 4583 4596 4624 4626 4642 4665 4682 4696 4742 4750 4905 5134 6119 6175 6187 6196 6212 6223 6238 6258 6271 6276 6291 6297 6315 6325 6384 6385 7142 7530
# GNU ld's -d forces common symbols into .bss; lld (Android NDK) has no
# equivalent flag for partial links and does not need it.
PARTIAL_LD_FLAGS := -Wl,-d
ifeq ($(platform), android)
   PARTIAL_LD_FLAGS :=
endif
define ENGINE_RULES
ENGINE_$(1)_OBJECTS := $$(patsubst %.c,$(OBJDIR)/engine_$(1)/%.o,$$(ENGINE_$(1)_SOURCES))
ENGINE_OBJECTS += $(OBJDIR)/engines/ob_engine_$(1).o
CFLAGS += -DHAVE_ENGINE_$(1)

$$(ENGINE_$(1)_OBJECTS): $(OBJDIR)/engine_$(1)/%.o: %.c
	@mkdir -p $$(dir $$@)
	$$(CC) $$(CFLAGS) $$(ENGINE_$(1)_FLAGS) $(if $(filter $(1),$(FB_STATE_ENGINES) $(FB_STATE_EXTRA_ENGINES)),-fno-stack-protector) -DLIBRETRO -DOB_ENGINE_ID=$(1) -DOB_ENGINE_NUM=$$(firstword $$(subst _, ,$(1))) '-DOB_ENGINE_NAME="$$(ENGINE_$(1)_NAME)"' -c -o $$@ $$<

ifneq ($(filter $(1),$(FB_STATE_EXTRA_ENGINES)),)
ENGINE_$(1)_LINK := $(OBJDIR)/engine_$(1)/fb_state_begin.o $$(ENGINE_$(1)_OBJECTS) $(OBJDIR)/engine_$(1)/fb_state_end.o

$(OBJDIR)/engine_$(1)/fb_state_begin.o: $(CORE_DIR)/common/fb_state_mark.c
	@mkdir -p $$(dir $$@)
	$$(CC) $$(CFLAGS) -fno-common -c -o $$@ $$<

$(OBJDIR)/engine_$(1)/fb_state_end.o: $(CORE_DIR)/common/fb_state_mark.c
	@mkdir -p $$(dir $$@)
	$$(CC) $$(CFLAGS) -fno-common -DFB_STATE_MARK_END -c -o $$@ $$<
else
ENGINE_$(1)_LINK := $$(ENGINE_$(1)_OBJECTS)
endif

$(OBJDIR)/engines/ob_engine_$(1).o: $$(ENGINE_$(1)_LINK)
	@mkdir -p $$(dir $$@)
ifeq ($(platform), osx)
	ld -r $(LDFLAGS) -exported_symbol $(SYM_PREFIX)ob_engine_$(1) -o $$@ $$^
else
	$$(CC) $(fpic) -nostdlib -r $(PARTIAL_LD_FLAGS) -o $$@.tmp $$^
	sh $(CORE_DIR)/tools/refptr-opts.sh $$@.tmp $(1) "$(OBJDUMP)" > $$@.refptr.opts
	$$(OBJCOPY) --keep-global-symbol=$(SYM_PREFIX)ob_engine_$(1) \
		$(if $(filter $(1),$(FB_STATE_ENGINES)),--rename-section .data=obdata_$(1) --rename-section .bss=obbss_$(1)) \
		@$$@.refptr.opts $$@.tmp $$@
	rm -f $$@.tmp $$@.refptr.opts
endif
endef

ENGINE_OBJECTS :=
$(foreach e,$(ENGINES_BUILT),$(eval $(call ENGINE_RULES,$(e))))

all: $(TARGET)

ifeq ($(platform), win)
   FB_UTF8_OBJECT := $(OBJDIR)/$(ENGINE_SET)/$(CORE_DIR)/common/fb_utf8_wrap.o
endif

$(TARGET): $(OBJECTS) $(ENGINE_OBJECTS) $(FB_UTF8_OBJECT)
	$(CC) $(fpic) $(SHARED) $(LDFLAGS) $(FB_WRAP_LDFLAGS) $(FB_UTF8_LDFLAGS) -o $@ $(OBJECTS) $(ENGINE_OBJECTS) $(FB_UTF8_OBJECT) $(LIBS)

$(OBJDIR)/$(ENGINE_SET)/%.o: %.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c -o $@ $<

-include $(OBJECTS:.o=.d) $(foreach e,$(ENGINES_BUILT),$(ENGINE_$(e)_OBJECTS:.o=.d))

# ---------------------------------------------------------------------------
# Standalone program: the core's objects + the SDL2 host (standalone/main.c)
# ---------------------------------------------------------------------------
SDL2_CONFIG ?= sdl2-config
ifeq ($(platform), win)
   STANDALONE   := $(TARGET_NAME).exe
   # application manifest (UTF-8 active code page) for the standalone exe and
   # the updater; not linked into the libretro DLL
   MANIFEST_RES := $(OBJDIR)/$(ENGINE_SET)/standalone/romsetbor_manifest.o
   # one .exe: SDL2 and the C runtime linked in; Windows GUI subsystem (no
   # console window).  main.c attaches to the parent terminal for CLI output
   # when stdout/stderr are not already redirected.
   # (clock_gettime: winpthreads)
   # -lopengl32: gl_video.c (listed here, not in LIBS, so a LIBS given on the
   # command line does not drop it; a repeated -lopengl32 is harmless)
   SDL_LIBS      = $(shell $(SDL2_CONFIG) --static-libs) -static -mwindows -lpthread -lwinhttp -lopengl32
   UPDATER       := romsetbor-updater.exe
else
   STANDALONE   := $(TARGET_NAME)
   SDL_LIBS      = $(shell $(SDL2_CONFIG) --libs)
   # Self-update is Windows-only; no updater helper is built on Linux/macOS.
   UPDATER       :=
   ifeq ($(platform), unix)
      SDL_LIBS += -lGL -ldl
   endif
   ifeq ($(platform), osx)
      # Homebrew's sdl2-compat may not provide a usable sdl2-config at the
      # expected path. Fall back to pkg-config or the Homebrew prefix so the
      # macOS link still gets -lSDL2. Linux/Windows behaviour is unchanged.
      SDL2_BREW_PREFIX := $(shell brew --prefix sdl2 2>/dev/null || brew --prefix 2>/dev/null)
      SDL_LIBS := $(shell $(SDL2_CONFIG) --libs 2>/dev/null)
      ifeq ($(strip $(SDL_LIBS)),)
         SDL_LIBS := $(shell pkg-config --libs sdl2 2>/dev/null)
      endif
      ifeq ($(strip $(SDL_LIBS)),)
         SDL_LIBS := -L$(SDL2_BREW_PREFIX)/lib -lSDL2
      endif
      SDL_LIBS += -framework OpenGL
   endif
endif
SDL_CFLAGS = $(shell $(SDL2_CONFIG) --cflags)
ifeq ($(platform), osx)
   SDL_CFLAGS := $(shell $(SDL2_CONFIG) --cflags 2>/dev/null)
   ifeq ($(strip $(SDL_CFLAGS)),)
      SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null)
   endif
   ifeq ($(strip $(SDL_CFLAGS)),)
      SDL_CFLAGS := -I$(SDL2_BREW_PREFIX)/include/SDL2 -D_THREAD_SAFE
   endif
endif

STANDALONE_OBJECTS := \
	$(OBJDIR)/$(ENGINE_SET)/standalone/main.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/input.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/overlay.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/menu_theme.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/gc_db.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/gl_video.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/image_io.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/capture.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/gameplay_test.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/video_record.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/asset_extract.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/detect_build.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/gameinfo_extract.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/gameinfo_ocr.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/gameinfo_reviewed.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/reviewed_names_table.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/self_update.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/save_prompt.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/hotkeys.o \
	$(OBJDIR)/$(ENGINE_SET)/standalone/stb_impl.o
UPDATER_OBJ := $(OBJDIR)/$(ENGINE_SET)/standalone/updater.o
$(OBJDIR)/$(ENGINE_SET)/standalone/%.o: standalone/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) $(SDL_CFLAGS) -c -o $@ $<

standalone: $(STANDALONE) $(UPDATER)

$(STANDALONE): $(OBJECTS) $(ENGINE_OBJECTS) $(STANDALONE_OBJECTS) $(MANIFEST_RES)
	$(CC) $(LDFLAGS) $(STANDALONE_LDFLAGS) $(FB_WRAP_LDFLAGS) -o $@ $(STANDALONE_OBJECTS) $(MANIFEST_RES) $(OBJECTS) $(ENGINE_OBJECTS) $(SDL_LIBS) $(LIBS)

ifeq ($(platform), win)
# The updater has its own main() and no SDL: keep -Dmain=SDL_main away.
$(UPDATER_OBJ): SDL_CFLAGS :=

$(UPDATER): $(UPDATER_OBJ) $(MANIFEST_RES)
	$(CC) $(LDFLAGS) -o $@ $(UPDATER_OBJ) $(MANIFEST_RES) -static -mconsole

$(MANIFEST_RES): standalone/romsetbor.rc standalone/romsetbor.manifest
	@mkdir -p $(dir $@)
	$(WINDRES) -I standalone -i standalone/romsetbor.rc -O coff -o $@
endif

-include $(STANDALONE_OBJECTS:.o=.d) $(UPDATER_OBJ:.o=.d)

clean:
	rm -rf $(OBJDIR) $(TARGET) $(STANDALONE) $(UPDATER)

.PHONY: all clean standalone
