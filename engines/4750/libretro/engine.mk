# OpenBOR v3.0 Build 4750 (DCurrent/openbor tag v4750, 2018-03-24), extra engine
E4750 := $(CORE_DIR)/engines/4750

ENGINE_4750_NAME  := v3.0 Build 4750
ENGINE_4750_FLAGS := -fno-common \
	-I$(E4750)/libretro \
	-I$(E4750) \
	-I$(E4750)/source \
	-I$(E4750)/source/adpcmlib \
	-I$(E4750)/source/gamelib \
	-I$(E4750)/source/preprocessorlib \
	-I$(E4750)/source/ramlib \
	-I$(E4750)/source/randlib \
	-I$(E4750)/source/scriptlib \
	-I$(E4750)/source/openborscript \
	-I$(E4750)/source/pnglib \
	-I$(E4750)/source/webmlib

ENGINE_4750_SOURCES := \
	$(E4750)/openbor.c \
	$(E4750)/openborscript.c \
	$(E4750)/source/adpcmlib/adpcm.c \
	$(E4750)/source/gamelib/draw.c \
	$(E4750)/source/gamelib/draw16.c \
	$(E4750)/source/gamelib/draw32.c \
	$(E4750)/source/gamelib/font.c \
	$(E4750)/source/gamelib/translation.c \
	$(E4750)/source/gamelib/anigif.c \
	$(E4750)/source/gamelib/bitmap.c \
	$(E4750)/source/gamelib/screen.c \
	$(E4750)/source/gamelib/screen16.c \
	$(E4750)/source/gamelib/screen32.c \
	$(E4750)/source/gamelib/loadimg.c \
	$(E4750)/source/gamelib/palette.c \
	$(E4750)/source/gamelib/packfile.c \
	$(E4750)/source/gamelib/filecache.c \
	$(E4750)/source/gamelib/pixelformat.c \
	$(E4750)/source/gamelib/soundmix.c \
	$(E4750)/source/gamelib/spriteq.c \
	$(E4750)/source/gamelib/sprite.c \
	$(E4750)/source/gamelib/spritex8p16.c \
	$(E4750)/source/gamelib/spritex8p32.c \
	$(E4750)/source/gamelib/models.c \
	$(E4750)/source/gamelib/transform.c \
	$(E4750)/source/scriptlib/StackedSymbolTable.c \
	$(E4750)/source/scriptlib/ScriptVariant.c \
	$(E4750)/source/scriptlib/SymbolTable.c \
	$(E4750)/source/scriptlib/Instruction.c \
	$(E4750)/source/scriptlib/Interpreter.c \
	$(E4750)/source/scriptlib/ImportCache.c \
	$(E4750)/source/scriptlib/ParserSet.c \
	$(E4750)/source/scriptlib/Parser.c \
	$(E4750)/source/scriptlib/Lexer.c \
	$(E4750)/source/scriptlib/Stack.c \
	$(E4750)/source/scriptlib/List.c \
	$(E4750)/source/preprocessorlib/pp_lexer.c \
	$(E4750)/source/preprocessorlib/pp_parser.c \
	$(E4750)/source/preprocessorlib/pp_expr.c \
	$(E4750)/source/openborscript/animation.c \
	$(E4750)/source/openborscript/collision_attack.c \
	$(E4750)/source/openborscript/collision_body.c \
	$(E4750)/source/openborscript/index.c \
	$(E4750)/source/openborscript/layer.c \
	$(E4750)/source/openborscript/level.c \
	$(E4750)/source/openborscript/math.c \
	$(E4750)/source/openborscript/string.c \
	$(E4750)/source/ramlib/ram.c \
	$(E4750)/source/randlib/rand32.c \
	$(E4750)/source/pnglib/pngdec.c \
	$(E4750)/source/pnglib/savepng.c \
	$(E4750)/source/stringptr.c \
	$(E4750)/source/utils.c \
	$(E4750)/source/stristr.c \
	$(E4750)/source/omath.c \
	$(E4750)/source/gamelib/commands.c \
	$(E4750)/source/openborscript/constant.c \
	$(E4750)/libretro/glue.c \
	$(E4750)/libretro/video.c \
	$(E4750)/libretro/control.c \
	$(E4750)/libretro/sblaster.c \
	$(E4750)/libretro/timer.c
