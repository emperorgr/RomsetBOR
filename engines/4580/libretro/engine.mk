# OpenBOR v3.0 Build 4580 (DCurrent/openbor tag v4580, 2017-12-31), extra engine
E4580 := $(CORE_DIR)/engines/4580

ENGINE_4580_NAME  := v3.0 Build 4580
ENGINE_4580_FLAGS := -fno-common \
	-I$(E4580)/libretro \
	-I$(E4580) \
	-I$(E4580)/source \
	-I$(E4580)/source/adpcmlib \
	-I$(E4580)/source/gamelib \
	-I$(E4580)/source/preprocessorlib \
	-I$(E4580)/source/ramlib \
	-I$(E4580)/source/randlib \
	-I$(E4580)/source/scriptlib \
	-I$(E4580)/source/openborscript \
	-I$(E4580)/source/pnglib \
	-I$(E4580)/source/webmlib

ENGINE_4580_SOURCES := \
	$(E4580)/openbor.c \
	$(E4580)/openborscript.c \
	$(E4580)/source/adpcmlib/adpcm.c \
	$(E4580)/source/gamelib/draw.c \
	$(E4580)/source/gamelib/draw16.c \
	$(E4580)/source/gamelib/draw32.c \
	$(E4580)/source/gamelib/font.c \
	$(E4580)/source/gamelib/translation.c \
	$(E4580)/source/gamelib/anigif.c \
	$(E4580)/source/gamelib/bitmap.c \
	$(E4580)/source/gamelib/screen.c \
	$(E4580)/source/gamelib/screen16.c \
	$(E4580)/source/gamelib/screen32.c \
	$(E4580)/source/gamelib/loadimg.c \
	$(E4580)/source/gamelib/palette.c \
	$(E4580)/source/gamelib/packfile.c \
	$(E4580)/source/gamelib/filecache.c \
	$(E4580)/source/gamelib/pixelformat.c \
	$(E4580)/source/gamelib/soundmix.c \
	$(E4580)/source/gamelib/spriteq.c \
	$(E4580)/source/gamelib/sprite.c \
	$(E4580)/source/gamelib/spritex8p16.c \
	$(E4580)/source/gamelib/spritex8p32.c \
	$(E4580)/source/gamelib/models.c \
	$(E4580)/source/gamelib/transform.c \
	$(E4580)/source/scriptlib/StackedSymbolTable.c \
	$(E4580)/source/scriptlib/ScriptVariant.c \
	$(E4580)/source/scriptlib/SymbolTable.c \
	$(E4580)/source/scriptlib/Instruction.c \
	$(E4580)/source/scriptlib/Interpreter.c \
	$(E4580)/source/scriptlib/ImportCache.c \
	$(E4580)/source/scriptlib/ParserSet.c \
	$(E4580)/source/scriptlib/Parser.c \
	$(E4580)/source/scriptlib/Lexer.c \
	$(E4580)/source/scriptlib/Stack.c \
	$(E4580)/source/scriptlib/List.c \
	$(E4580)/source/preprocessorlib/pp_lexer.c \
	$(E4580)/source/preprocessorlib/pp_parser.c \
	$(E4580)/source/preprocessorlib/pp_expr.c \
	$(E4580)/source/openborscript/animation.c \
	$(E4580)/source/openborscript/collision_attack.c \
	$(E4580)/source/openborscript/collision_body.c \
	$(E4580)/source/openborscript/index.c \
	$(E4580)/source/openborscript/layer.c \
	$(E4580)/source/openborscript/level.c \
	$(E4580)/source/openborscript/math.c \
	$(E4580)/source/openborscript/string.c \
	$(E4580)/source/ramlib/ram.c \
	$(E4580)/source/randlib/rand32.c \
	$(E4580)/source/pnglib/pngdec.c \
	$(E4580)/source/pnglib/savepng.c \
	$(E4580)/source/stringptr.c \
	$(E4580)/source/utils.c \
	$(E4580)/source/stristr.c \
	$(E4580)/source/omath.c \
	$(E4580)/source/gamelib/commands.c \
	$(E4580)/source/openborscript/constant.c \
	$(E4580)/libretro/glue.c \
	$(E4580)/libretro/video.c \
	$(E4580)/libretro/control.c \
	$(E4580)/libretro/sblaster.c \
	$(E4580)/libretro/timer.c
