# OpenBOR v3.0 Build 4596 (DCurrent/openbor tag v4596, 2018-01-07), extra engine
E4596 := $(CORE_DIR)/engines/4596

ENGINE_4596_NAME  := v3.0 Build 4596
ENGINE_4596_FLAGS := -fno-common \
	-I$(E4596)/libretro \
	-I$(E4596) \
	-I$(E4596)/source \
	-I$(E4596)/source/adpcmlib \
	-I$(E4596)/source/gamelib \
	-I$(E4596)/source/preprocessorlib \
	-I$(E4596)/source/ramlib \
	-I$(E4596)/source/randlib \
	-I$(E4596)/source/scriptlib \
	-I$(E4596)/source/openborscript \
	-I$(E4596)/source/pnglib \
	-I$(E4596)/source/webmlib

ENGINE_4596_SOURCES := \
	$(E4596)/openbor.c \
	$(E4596)/openborscript.c \
	$(E4596)/source/adpcmlib/adpcm.c \
	$(E4596)/source/gamelib/draw.c \
	$(E4596)/source/gamelib/draw16.c \
	$(E4596)/source/gamelib/draw32.c \
	$(E4596)/source/gamelib/font.c \
	$(E4596)/source/gamelib/translation.c \
	$(E4596)/source/gamelib/anigif.c \
	$(E4596)/source/gamelib/bitmap.c \
	$(E4596)/source/gamelib/screen.c \
	$(E4596)/source/gamelib/screen16.c \
	$(E4596)/source/gamelib/screen32.c \
	$(E4596)/source/gamelib/loadimg.c \
	$(E4596)/source/gamelib/palette.c \
	$(E4596)/source/gamelib/packfile.c \
	$(E4596)/source/gamelib/filecache.c \
	$(E4596)/source/gamelib/pixelformat.c \
	$(E4596)/source/gamelib/soundmix.c \
	$(E4596)/source/gamelib/spriteq.c \
	$(E4596)/source/gamelib/sprite.c \
	$(E4596)/source/gamelib/spritex8p16.c \
	$(E4596)/source/gamelib/spritex8p32.c \
	$(E4596)/source/gamelib/models.c \
	$(E4596)/source/gamelib/transform.c \
	$(E4596)/source/scriptlib/StackedSymbolTable.c \
	$(E4596)/source/scriptlib/ScriptVariant.c \
	$(E4596)/source/scriptlib/SymbolTable.c \
	$(E4596)/source/scriptlib/Instruction.c \
	$(E4596)/source/scriptlib/Interpreter.c \
	$(E4596)/source/scriptlib/ImportCache.c \
	$(E4596)/source/scriptlib/ParserSet.c \
	$(E4596)/source/scriptlib/Parser.c \
	$(E4596)/source/scriptlib/Lexer.c \
	$(E4596)/source/scriptlib/Stack.c \
	$(E4596)/source/scriptlib/List.c \
	$(E4596)/source/preprocessorlib/pp_lexer.c \
	$(E4596)/source/preprocessorlib/pp_parser.c \
	$(E4596)/source/preprocessorlib/pp_expr.c \
	$(E4596)/source/openborscript/animation.c \
	$(E4596)/source/openborscript/collision_attack.c \
	$(E4596)/source/openborscript/collision_body.c \
	$(E4596)/source/openborscript/index.c \
	$(E4596)/source/openborscript/layer.c \
	$(E4596)/source/openborscript/level.c \
	$(E4596)/source/openborscript/math.c \
	$(E4596)/source/openborscript/string.c \
	$(E4596)/source/ramlib/ram.c \
	$(E4596)/source/randlib/rand32.c \
	$(E4596)/source/pnglib/pngdec.c \
	$(E4596)/source/pnglib/savepng.c \
	$(E4596)/source/stringptr.c \
	$(E4596)/source/utils.c \
	$(E4596)/source/stristr.c \
	$(E4596)/source/omath.c \
	$(E4596)/source/gamelib/commands.c \
	$(E4596)/source/openborscript/constant.c \
	$(E4596)/libretro/glue.c \
	$(E4596)/libretro/video.c \
	$(E4596)/libretro/control.c \
	$(E4596)/libretro/sblaster.c \
	$(E4596)/libretro/timer.c
