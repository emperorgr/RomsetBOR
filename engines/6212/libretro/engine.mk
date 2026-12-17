# OpenBOR v3.0 Build 6212 (DCurrent/openbor tag v6212, 2018-06-19), extra engine
E6212 := $(CORE_DIR)/engines/6212

ENGINE_6212_NAME  := v3.0 Build 6212
ENGINE_6212_FLAGS := -fno-common \
	-I$(E6212)/libretro \
	-I$(E6212) \
	-I$(E6212)/source \
	-I$(E6212)/source/adpcmlib \
	-I$(E6212)/source/gamelib \
	-I$(E6212)/source/preprocessorlib \
	-I$(E6212)/source/ramlib \
	-I$(E6212)/source/randlib \
	-I$(E6212)/source/scriptlib \
	-I$(E6212)/source/openborscript \
	-I$(E6212)/source/pnglib \
	-I$(E6212)/source/webmlib

ENGINE_6212_SOURCES := \
	$(E6212)/openbor.c \
	$(E6212)/openborscript.c \
	$(E6212)/source/adpcmlib/adpcm.c \
	$(E6212)/source/gamelib/draw.c \
	$(E6212)/source/gamelib/draw16.c \
	$(E6212)/source/gamelib/draw32.c \
	$(E6212)/source/gamelib/font.c \
	$(E6212)/source/gamelib/translation.c \
	$(E6212)/source/gamelib/anigif.c \
	$(E6212)/source/gamelib/bitmap.c \
	$(E6212)/source/gamelib/screen.c \
	$(E6212)/source/gamelib/screen16.c \
	$(E6212)/source/gamelib/screen32.c \
	$(E6212)/source/gamelib/loadimg.c \
	$(E6212)/source/gamelib/palette.c \
	$(E6212)/source/gamelib/packfile.c \
	$(E6212)/source/gamelib/filecache.c \
	$(E6212)/source/gamelib/pixelformat.c \
	$(E6212)/source/gamelib/soundmix.c \
	$(E6212)/source/gamelib/spriteq.c \
	$(E6212)/source/gamelib/sprite.c \
	$(E6212)/source/gamelib/spritex8p16.c \
	$(E6212)/source/gamelib/spritex8p32.c \
	$(E6212)/source/gamelib/models.c \
	$(E6212)/source/gamelib/transform.c \
	$(E6212)/source/scriptlib/StackedSymbolTable.c \
	$(E6212)/source/scriptlib/ScriptVariant.c \
	$(E6212)/source/scriptlib/SymbolTable.c \
	$(E6212)/source/scriptlib/Instruction.c \
	$(E6212)/source/scriptlib/Interpreter.c \
	$(E6212)/source/scriptlib/ImportCache.c \
	$(E6212)/source/scriptlib/ParserSet.c \
	$(E6212)/source/scriptlib/Parser.c \
	$(E6212)/source/scriptlib/Lexer.c \
	$(E6212)/source/scriptlib/Stack.c \
	$(E6212)/source/scriptlib/List.c \
	$(E6212)/source/preprocessorlib/pp_lexer.c \
	$(E6212)/source/preprocessorlib/pp_parser.c \
	$(E6212)/source/preprocessorlib/pp_expr.c \
	$(E6212)/source/openborscript/animation.c \
	$(E6212)/source/openborscript/axis.c \
	$(E6212)/source/openborscript/binding.c \
	$(E6212)/source/openborscript/collision_attack.c \
	$(E6212)/source/openborscript/collision_body.c \
	$(E6212)/source/openborscript/energy_status.c \
	$(E6212)/source/openborscript/entity.c \
	$(E6212)/source/openborscript/index.c \
	$(E6212)/source/openborscript/layer.c \
	$(E6212)/source/openborscript/level.c \
	$(E6212)/source/openborscript/math.c \
	$(E6212)/source/openborscript/string.c \
	$(E6212)/source/ramlib/ram.c \
	$(E6212)/source/randlib/rand32.c \
	$(E6212)/source/pnglib/pngdec.c \
	$(E6212)/source/pnglib/savepng.c \
	$(E6212)/source/stringptr.c \
	$(E6212)/source/utils.c \
	$(E6212)/source/stristr.c \
	$(E6212)/source/omath.c \
	$(E6212)/source/gamelib/commands.c \
	$(E6212)/source/openborscript/constant.c \
	$(E6212)/libretro/glue.c \
	$(E6212)/libretro/video.c \
	$(E6212)/libretro/control.c \
	$(E6212)/libretro/sblaster.c \
	$(E6212)/libretro/timer.c
