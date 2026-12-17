# OpenBOR v3.0 Build 4626 (DCurrent/openbor tag v4626, 2018-01-21), extra engine
E4626 := $(CORE_DIR)/engines/4626

ENGINE_4626_NAME  := v3.0 Build 4626
ENGINE_4626_FLAGS := -fno-common \
	-I$(E4626)/libretro \
	-I$(E4626) \
	-I$(E4626)/source \
	-I$(E4626)/source/adpcmlib \
	-I$(E4626)/source/gamelib \
	-I$(E4626)/source/preprocessorlib \
	-I$(E4626)/source/ramlib \
	-I$(E4626)/source/randlib \
	-I$(E4626)/source/scriptlib \
	-I$(E4626)/source/openborscript \
	-I$(E4626)/source/pnglib \
	-I$(E4626)/source/webmlib

ENGINE_4626_SOURCES := \
	$(E4626)/openbor.c \
	$(E4626)/openborscript.c \
	$(E4626)/source/adpcmlib/adpcm.c \
	$(E4626)/source/gamelib/draw.c \
	$(E4626)/source/gamelib/draw16.c \
	$(E4626)/source/gamelib/draw32.c \
	$(E4626)/source/gamelib/font.c \
	$(E4626)/source/gamelib/translation.c \
	$(E4626)/source/gamelib/anigif.c \
	$(E4626)/source/gamelib/bitmap.c \
	$(E4626)/source/gamelib/screen.c \
	$(E4626)/source/gamelib/screen16.c \
	$(E4626)/source/gamelib/screen32.c \
	$(E4626)/source/gamelib/loadimg.c \
	$(E4626)/source/gamelib/palette.c \
	$(E4626)/source/gamelib/packfile.c \
	$(E4626)/source/gamelib/filecache.c \
	$(E4626)/source/gamelib/pixelformat.c \
	$(E4626)/source/gamelib/soundmix.c \
	$(E4626)/source/gamelib/spriteq.c \
	$(E4626)/source/gamelib/sprite.c \
	$(E4626)/source/gamelib/spritex8p16.c \
	$(E4626)/source/gamelib/spritex8p32.c \
	$(E4626)/source/gamelib/models.c \
	$(E4626)/source/gamelib/transform.c \
	$(E4626)/source/scriptlib/StackedSymbolTable.c \
	$(E4626)/source/scriptlib/ScriptVariant.c \
	$(E4626)/source/scriptlib/SymbolTable.c \
	$(E4626)/source/scriptlib/Instruction.c \
	$(E4626)/source/scriptlib/Interpreter.c \
	$(E4626)/source/scriptlib/ImportCache.c \
	$(E4626)/source/scriptlib/ParserSet.c \
	$(E4626)/source/scriptlib/Parser.c \
	$(E4626)/source/scriptlib/Lexer.c \
	$(E4626)/source/scriptlib/Stack.c \
	$(E4626)/source/scriptlib/List.c \
	$(E4626)/source/preprocessorlib/pp_lexer.c \
	$(E4626)/source/preprocessorlib/pp_parser.c \
	$(E4626)/source/preprocessorlib/pp_expr.c \
	$(E4626)/source/openborscript/animation.c \
	$(E4626)/source/openborscript/collision_attack.c \
	$(E4626)/source/openborscript/collision_body.c \
	$(E4626)/source/openborscript/index.c \
	$(E4626)/source/openborscript/layer.c \
	$(E4626)/source/openborscript/level.c \
	$(E4626)/source/openborscript/math.c \
	$(E4626)/source/openborscript/string.c \
	$(E4626)/source/ramlib/ram.c \
	$(E4626)/source/randlib/rand32.c \
	$(E4626)/source/pnglib/pngdec.c \
	$(E4626)/source/pnglib/savepng.c \
	$(E4626)/source/stringptr.c \
	$(E4626)/source/utils.c \
	$(E4626)/source/stristr.c \
	$(E4626)/source/omath.c \
	$(E4626)/source/gamelib/commands.c \
	$(E4626)/source/openborscript/constant.c \
	$(E4626)/libretro/glue.c \
	$(E4626)/libretro/video.c \
	$(E4626)/libretro/control.c \
	$(E4626)/libretro/sblaster.c \
	$(E4626)/libretro/timer.c
