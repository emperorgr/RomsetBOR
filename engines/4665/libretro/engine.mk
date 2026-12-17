# OpenBOR v3.0 Build 4665 (DCurrent/openbor tag v4665, 2018-02-05), extra engine
E4665 := $(CORE_DIR)/engines/4665

ENGINE_4665_NAME  := v3.0 Build 4665
ENGINE_4665_FLAGS := -fno-common \
	-I$(E4665)/libretro \
	-I$(E4665) \
	-I$(E4665)/source \
	-I$(E4665)/source/adpcmlib \
	-I$(E4665)/source/gamelib \
	-I$(E4665)/source/preprocessorlib \
	-I$(E4665)/source/ramlib \
	-I$(E4665)/source/randlib \
	-I$(E4665)/source/scriptlib \
	-I$(E4665)/source/openborscript \
	-I$(E4665)/source/pnglib \
	-I$(E4665)/source/webmlib

ENGINE_4665_SOURCES := \
	$(E4665)/openbor.c \
	$(E4665)/openborscript.c \
	$(E4665)/source/adpcmlib/adpcm.c \
	$(E4665)/source/gamelib/draw.c \
	$(E4665)/source/gamelib/draw16.c \
	$(E4665)/source/gamelib/draw32.c \
	$(E4665)/source/gamelib/font.c \
	$(E4665)/source/gamelib/translation.c \
	$(E4665)/source/gamelib/anigif.c \
	$(E4665)/source/gamelib/bitmap.c \
	$(E4665)/source/gamelib/screen.c \
	$(E4665)/source/gamelib/screen16.c \
	$(E4665)/source/gamelib/screen32.c \
	$(E4665)/source/gamelib/loadimg.c \
	$(E4665)/source/gamelib/palette.c \
	$(E4665)/source/gamelib/packfile.c \
	$(E4665)/source/gamelib/filecache.c \
	$(E4665)/source/gamelib/pixelformat.c \
	$(E4665)/source/gamelib/soundmix.c \
	$(E4665)/source/gamelib/spriteq.c \
	$(E4665)/source/gamelib/sprite.c \
	$(E4665)/source/gamelib/spritex8p16.c \
	$(E4665)/source/gamelib/spritex8p32.c \
	$(E4665)/source/gamelib/models.c \
	$(E4665)/source/gamelib/transform.c \
	$(E4665)/source/scriptlib/StackedSymbolTable.c \
	$(E4665)/source/scriptlib/ScriptVariant.c \
	$(E4665)/source/scriptlib/SymbolTable.c \
	$(E4665)/source/scriptlib/Instruction.c \
	$(E4665)/source/scriptlib/Interpreter.c \
	$(E4665)/source/scriptlib/ImportCache.c \
	$(E4665)/source/scriptlib/ParserSet.c \
	$(E4665)/source/scriptlib/Parser.c \
	$(E4665)/source/scriptlib/Lexer.c \
	$(E4665)/source/scriptlib/Stack.c \
	$(E4665)/source/scriptlib/List.c \
	$(E4665)/source/preprocessorlib/pp_lexer.c \
	$(E4665)/source/preprocessorlib/pp_parser.c \
	$(E4665)/source/preprocessorlib/pp_expr.c \
	$(E4665)/source/openborscript/animation.c \
	$(E4665)/source/openborscript/collision_attack.c \
	$(E4665)/source/openborscript/collision_body.c \
	$(E4665)/source/openborscript/index.c \
	$(E4665)/source/openborscript/layer.c \
	$(E4665)/source/openborscript/level.c \
	$(E4665)/source/openborscript/math.c \
	$(E4665)/source/openborscript/string.c \
	$(E4665)/source/ramlib/ram.c \
	$(E4665)/source/randlib/rand32.c \
	$(E4665)/source/pnglib/pngdec.c \
	$(E4665)/source/pnglib/savepng.c \
	$(E4665)/source/stringptr.c \
	$(E4665)/source/utils.c \
	$(E4665)/source/stristr.c \
	$(E4665)/source/omath.c \
	$(E4665)/source/gamelib/commands.c \
	$(E4665)/source/openborscript/constant.c \
	$(E4665)/libretro/glue.c \
	$(E4665)/libretro/video.c \
	$(E4665)/libretro/control.c \
	$(E4665)/libretro/sblaster.c \
	$(E4665)/libretro/timer.c
