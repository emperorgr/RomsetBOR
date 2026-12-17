# OpenBOR v3.0 Build 4574 (DCurrent/openbor tag v4574, 2017-12-31), extra engine
E4574 := $(CORE_DIR)/engines/4574

ENGINE_4574_NAME  := v3.0 Build 4574
ENGINE_4574_FLAGS := -fno-common \
	-I$(E4574)/libretro \
	-I$(E4574) \
	-I$(E4574)/source \
	-I$(E4574)/source/adpcmlib \
	-I$(E4574)/source/gamelib \
	-I$(E4574)/source/preprocessorlib \
	-I$(E4574)/source/ramlib \
	-I$(E4574)/source/randlib \
	-I$(E4574)/source/scriptlib \
	-I$(E4574)/source/openborscript \
	-I$(E4574)/source/pnglib \
	-I$(E4574)/source/webmlib

ENGINE_4574_SOURCES := \
	$(E4574)/openbor.c \
	$(E4574)/openborscript.c \
	$(E4574)/source/adpcmlib/adpcm.c \
	$(E4574)/source/gamelib/draw.c \
	$(E4574)/source/gamelib/draw16.c \
	$(E4574)/source/gamelib/draw32.c \
	$(E4574)/source/gamelib/font.c \
	$(E4574)/source/gamelib/translation.c \
	$(E4574)/source/gamelib/anigif.c \
	$(E4574)/source/gamelib/bitmap.c \
	$(E4574)/source/gamelib/screen.c \
	$(E4574)/source/gamelib/screen16.c \
	$(E4574)/source/gamelib/screen32.c \
	$(E4574)/source/gamelib/loadimg.c \
	$(E4574)/source/gamelib/palette.c \
	$(E4574)/source/gamelib/packfile.c \
	$(E4574)/source/gamelib/filecache.c \
	$(E4574)/source/gamelib/pixelformat.c \
	$(E4574)/source/gamelib/soundmix.c \
	$(E4574)/source/gamelib/spriteq.c \
	$(E4574)/source/gamelib/sprite.c \
	$(E4574)/source/gamelib/spritex8p16.c \
	$(E4574)/source/gamelib/spritex8p32.c \
	$(E4574)/source/gamelib/models.c \
	$(E4574)/source/gamelib/transform.c \
	$(E4574)/source/scriptlib/StackedSymbolTable.c \
	$(E4574)/source/scriptlib/ScriptVariant.c \
	$(E4574)/source/scriptlib/SymbolTable.c \
	$(E4574)/source/scriptlib/Instruction.c \
	$(E4574)/source/scriptlib/Interpreter.c \
	$(E4574)/source/scriptlib/ImportCache.c \
	$(E4574)/source/scriptlib/ParserSet.c \
	$(E4574)/source/scriptlib/Parser.c \
	$(E4574)/source/scriptlib/Lexer.c \
	$(E4574)/source/scriptlib/Stack.c \
	$(E4574)/source/scriptlib/List.c \
	$(E4574)/source/preprocessorlib/pp_lexer.c \
	$(E4574)/source/preprocessorlib/pp_parser.c \
	$(E4574)/source/preprocessorlib/pp_expr.c \
	$(E4574)/source/openborscript/animation.c \
	$(E4574)/source/openborscript/collision_attack.c \
	$(E4574)/source/openborscript/collision_body.c \
	$(E4574)/source/openborscript/index.c \
	$(E4574)/source/openborscript/layer.c \
	$(E4574)/source/openborscript/level.c \
	$(E4574)/source/openborscript/math.c \
	$(E4574)/source/openborscript/string.c \
	$(E4574)/source/ramlib/ram.c \
	$(E4574)/source/randlib/rand32.c \
	$(E4574)/source/pnglib/pngdec.c \
	$(E4574)/source/pnglib/savepng.c \
	$(E4574)/source/stringptr.c \
	$(E4574)/source/utils.c \
	$(E4574)/source/stristr.c \
	$(E4574)/source/omath.c \
	$(E4574)/source/gamelib/commands.c \
	$(E4574)/source/openborscript/constant.c \
	$(E4574)/libretro/glue.c \
	$(E4574)/libretro/video.c \
	$(E4574)/libretro/control.c \
	$(E4574)/libretro/sblaster.c \
	$(E4574)/libretro/timer.c
