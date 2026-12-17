# OpenBOR v3.0 Build 4696 (DCurrent/openbor tag v4696, 2018-02-24), extra engine
E4696 := $(CORE_DIR)/engines/4696

ENGINE_4696_NAME  := v3.0 Build 4696
ENGINE_4696_FLAGS := -fno-common \
	-I$(E4696)/libretro \
	-I$(E4696) \
	-I$(E4696)/source \
	-I$(E4696)/source/adpcmlib \
	-I$(E4696)/source/gamelib \
	-I$(E4696)/source/preprocessorlib \
	-I$(E4696)/source/ramlib \
	-I$(E4696)/source/randlib \
	-I$(E4696)/source/scriptlib \
	-I$(E4696)/source/openborscript \
	-I$(E4696)/source/pnglib \
	-I$(E4696)/source/webmlib

ENGINE_4696_SOURCES := \
	$(E4696)/openbor.c \
	$(E4696)/openborscript.c \
	$(E4696)/source/adpcmlib/adpcm.c \
	$(E4696)/source/gamelib/draw.c \
	$(E4696)/source/gamelib/draw16.c \
	$(E4696)/source/gamelib/draw32.c \
	$(E4696)/source/gamelib/font.c \
	$(E4696)/source/gamelib/translation.c \
	$(E4696)/source/gamelib/anigif.c \
	$(E4696)/source/gamelib/bitmap.c \
	$(E4696)/source/gamelib/screen.c \
	$(E4696)/source/gamelib/screen16.c \
	$(E4696)/source/gamelib/screen32.c \
	$(E4696)/source/gamelib/loadimg.c \
	$(E4696)/source/gamelib/palette.c \
	$(E4696)/source/gamelib/packfile.c \
	$(E4696)/source/gamelib/filecache.c \
	$(E4696)/source/gamelib/pixelformat.c \
	$(E4696)/source/gamelib/soundmix.c \
	$(E4696)/source/gamelib/spriteq.c \
	$(E4696)/source/gamelib/sprite.c \
	$(E4696)/source/gamelib/spritex8p16.c \
	$(E4696)/source/gamelib/spritex8p32.c \
	$(E4696)/source/gamelib/models.c \
	$(E4696)/source/gamelib/transform.c \
	$(E4696)/source/scriptlib/StackedSymbolTable.c \
	$(E4696)/source/scriptlib/ScriptVariant.c \
	$(E4696)/source/scriptlib/SymbolTable.c \
	$(E4696)/source/scriptlib/Instruction.c \
	$(E4696)/source/scriptlib/Interpreter.c \
	$(E4696)/source/scriptlib/ImportCache.c \
	$(E4696)/source/scriptlib/ParserSet.c \
	$(E4696)/source/scriptlib/Parser.c \
	$(E4696)/source/scriptlib/Lexer.c \
	$(E4696)/source/scriptlib/Stack.c \
	$(E4696)/source/scriptlib/List.c \
	$(E4696)/source/preprocessorlib/pp_lexer.c \
	$(E4696)/source/preprocessorlib/pp_parser.c \
	$(E4696)/source/preprocessorlib/pp_expr.c \
	$(E4696)/source/openborscript/animation.c \
	$(E4696)/source/openborscript/collision_attack.c \
	$(E4696)/source/openborscript/collision_body.c \
	$(E4696)/source/openborscript/index.c \
	$(E4696)/source/openborscript/layer.c \
	$(E4696)/source/openborscript/level.c \
	$(E4696)/source/openborscript/math.c \
	$(E4696)/source/openborscript/string.c \
	$(E4696)/source/ramlib/ram.c \
	$(E4696)/source/randlib/rand32.c \
	$(E4696)/source/pnglib/pngdec.c \
	$(E4696)/source/pnglib/savepng.c \
	$(E4696)/source/stringptr.c \
	$(E4696)/source/utils.c \
	$(E4696)/source/stristr.c \
	$(E4696)/source/omath.c \
	$(E4696)/source/gamelib/commands.c \
	$(E4696)/source/openborscript/constant.c \
	$(E4696)/libretro/glue.c \
	$(E4696)/libretro/video.c \
	$(E4696)/libretro/control.c \
	$(E4696)/libretro/sblaster.c \
	$(E4696)/libretro/timer.c
