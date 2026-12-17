# OpenBOR v3.0 Build 4642 (DCurrent/openbor tag v4642, 2018-01-27), extra engine
E4642 := $(CORE_DIR)/engines/4642

ENGINE_4642_NAME  := v3.0 Build 4642
ENGINE_4642_FLAGS := -fno-common \
	-I$(E4642)/libretro \
	-I$(E4642) \
	-I$(E4642)/source \
	-I$(E4642)/source/adpcmlib \
	-I$(E4642)/source/gamelib \
	-I$(E4642)/source/preprocessorlib \
	-I$(E4642)/source/ramlib \
	-I$(E4642)/source/randlib \
	-I$(E4642)/source/scriptlib \
	-I$(E4642)/source/openborscript \
	-I$(E4642)/source/pnglib \
	-I$(E4642)/source/webmlib

ENGINE_4642_SOURCES := \
	$(E4642)/openbor.c \
	$(E4642)/openborscript.c \
	$(E4642)/source/adpcmlib/adpcm.c \
	$(E4642)/source/gamelib/draw.c \
	$(E4642)/source/gamelib/draw16.c \
	$(E4642)/source/gamelib/draw32.c \
	$(E4642)/source/gamelib/font.c \
	$(E4642)/source/gamelib/translation.c \
	$(E4642)/source/gamelib/anigif.c \
	$(E4642)/source/gamelib/bitmap.c \
	$(E4642)/source/gamelib/screen.c \
	$(E4642)/source/gamelib/screen16.c \
	$(E4642)/source/gamelib/screen32.c \
	$(E4642)/source/gamelib/loadimg.c \
	$(E4642)/source/gamelib/palette.c \
	$(E4642)/source/gamelib/packfile.c \
	$(E4642)/source/gamelib/filecache.c \
	$(E4642)/source/gamelib/pixelformat.c \
	$(E4642)/source/gamelib/soundmix.c \
	$(E4642)/source/gamelib/spriteq.c \
	$(E4642)/source/gamelib/sprite.c \
	$(E4642)/source/gamelib/spritex8p16.c \
	$(E4642)/source/gamelib/spritex8p32.c \
	$(E4642)/source/gamelib/models.c \
	$(E4642)/source/gamelib/transform.c \
	$(E4642)/source/scriptlib/StackedSymbolTable.c \
	$(E4642)/source/scriptlib/ScriptVariant.c \
	$(E4642)/source/scriptlib/SymbolTable.c \
	$(E4642)/source/scriptlib/Instruction.c \
	$(E4642)/source/scriptlib/Interpreter.c \
	$(E4642)/source/scriptlib/ImportCache.c \
	$(E4642)/source/scriptlib/ParserSet.c \
	$(E4642)/source/scriptlib/Parser.c \
	$(E4642)/source/scriptlib/Lexer.c \
	$(E4642)/source/scriptlib/Stack.c \
	$(E4642)/source/scriptlib/List.c \
	$(E4642)/source/preprocessorlib/pp_lexer.c \
	$(E4642)/source/preprocessorlib/pp_parser.c \
	$(E4642)/source/preprocessorlib/pp_expr.c \
	$(E4642)/source/openborscript/animation.c \
	$(E4642)/source/openborscript/collision_attack.c \
	$(E4642)/source/openborscript/collision_body.c \
	$(E4642)/source/openborscript/index.c \
	$(E4642)/source/openborscript/layer.c \
	$(E4642)/source/openborscript/level.c \
	$(E4642)/source/openborscript/math.c \
	$(E4642)/source/openborscript/string.c \
	$(E4642)/source/ramlib/ram.c \
	$(E4642)/source/randlib/rand32.c \
	$(E4642)/source/pnglib/pngdec.c \
	$(E4642)/source/pnglib/savepng.c \
	$(E4642)/source/stringptr.c \
	$(E4642)/source/utils.c \
	$(E4642)/source/stristr.c \
	$(E4642)/source/omath.c \
	$(E4642)/source/gamelib/commands.c \
	$(E4642)/source/openborscript/constant.c \
	$(E4642)/libretro/glue.c \
	$(E4642)/libretro/video.c \
	$(E4642)/libretro/control.c \
	$(E4642)/libretro/sblaster.c \
	$(E4642)/libretro/timer.c
