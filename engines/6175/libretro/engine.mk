# OpenBOR v3.0 Build 6175 (DCurrent/openbor tag 6175, 2018-05-22), extra engine
E6175 := $(CORE_DIR)/engines/6175

ENGINE_6175_NAME  := v3.0 Build 6175
ENGINE_6175_FLAGS := -fno-common \
	-I$(E6175)/libretro \
	-I$(E6175) \
	-I$(E6175)/source \
	-I$(E6175)/source/adpcmlib \
	-I$(E6175)/source/gamelib \
	-I$(E6175)/source/preprocessorlib \
	-I$(E6175)/source/ramlib \
	-I$(E6175)/source/randlib \
	-I$(E6175)/source/scriptlib \
	-I$(E6175)/source/openborscript \
	-I$(E6175)/source/pnglib \
	-I$(E6175)/source/webmlib

ENGINE_6175_SOURCES := \
	$(E6175)/openbor.c \
	$(E6175)/openborscript.c \
	$(E6175)/source/adpcmlib/adpcm.c \
	$(E6175)/source/gamelib/draw.c \
	$(E6175)/source/gamelib/draw16.c \
	$(E6175)/source/gamelib/draw32.c \
	$(E6175)/source/gamelib/font.c \
	$(E6175)/source/gamelib/translation.c \
	$(E6175)/source/gamelib/anigif.c \
	$(E6175)/source/gamelib/bitmap.c \
	$(E6175)/source/gamelib/screen.c \
	$(E6175)/source/gamelib/screen16.c \
	$(E6175)/source/gamelib/screen32.c \
	$(E6175)/source/gamelib/loadimg.c \
	$(E6175)/source/gamelib/palette.c \
	$(E6175)/source/gamelib/packfile.c \
	$(E6175)/source/gamelib/filecache.c \
	$(E6175)/source/gamelib/pixelformat.c \
	$(E6175)/source/gamelib/soundmix.c \
	$(E6175)/source/gamelib/spriteq.c \
	$(E6175)/source/gamelib/sprite.c \
	$(E6175)/source/gamelib/spritex8p16.c \
	$(E6175)/source/gamelib/spritex8p32.c \
	$(E6175)/source/gamelib/models.c \
	$(E6175)/source/gamelib/transform.c \
	$(E6175)/source/scriptlib/StackedSymbolTable.c \
	$(E6175)/source/scriptlib/ScriptVariant.c \
	$(E6175)/source/scriptlib/SymbolTable.c \
	$(E6175)/source/scriptlib/Instruction.c \
	$(E6175)/source/scriptlib/Interpreter.c \
	$(E6175)/source/scriptlib/ImportCache.c \
	$(E6175)/source/scriptlib/ParserSet.c \
	$(E6175)/source/scriptlib/Parser.c \
	$(E6175)/source/scriptlib/Lexer.c \
	$(E6175)/source/scriptlib/Stack.c \
	$(E6175)/source/scriptlib/List.c \
	$(E6175)/source/preprocessorlib/pp_lexer.c \
	$(E6175)/source/preprocessorlib/pp_parser.c \
	$(E6175)/source/preprocessorlib/pp_expr.c \
	$(E6175)/source/openborscript/animation.c \
	$(E6175)/source/openborscript/axis.c \
	$(E6175)/source/openborscript/binding.c \
	$(E6175)/source/openborscript/collision_attack.c \
	$(E6175)/source/openborscript/collision_body.c \
	$(E6175)/source/openborscript/energy_status.c \
	$(E6175)/source/openborscript/entity.c \
	$(E6175)/source/openborscript/index.c \
	$(E6175)/source/openborscript/layer.c \
	$(E6175)/source/openborscript/level.c \
	$(E6175)/source/openborscript/math.c \
	$(E6175)/source/openborscript/string.c \
	$(E6175)/source/ramlib/ram.c \
	$(E6175)/source/randlib/rand32.c \
	$(E6175)/source/pnglib/pngdec.c \
	$(E6175)/source/pnglib/savepng.c \
	$(E6175)/source/stringptr.c \
	$(E6175)/source/utils.c \
	$(E6175)/source/stristr.c \
	$(E6175)/source/omath.c \
	$(E6175)/source/gamelib/commands.c \
	$(E6175)/source/openborscript/constant.c \
	$(E6175)/libretro/glue.c \
	$(E6175)/libretro/video.c \
	$(E6175)/libretro/control.c \
	$(E6175)/libretro/sblaster.c \
	$(E6175)/libretro/timer.c
