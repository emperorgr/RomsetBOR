# OpenBOR v3.0 Build 4456 (DCurrent/openbor tag v4456, 2017-04-18), extra engine
E4456 := $(CORE_DIR)/engines/4456

ENGINE_4456_NAME  := v3.0 Build 4456
ENGINE_4456_FLAGS := -fno-common \
	-I$(E4456)/libretro \
	-I$(E4456) \
	-I$(E4456)/source \
	-I$(E4456)/source/adpcmlib \
	-I$(E4456)/source/gamelib \
	-I$(E4456)/source/preprocessorlib \
	-I$(E4456)/source/ramlib \
	-I$(E4456)/source/randlib \
	-I$(E4456)/source/scriptlib \
	-I$(E4456)/source/pnglib \
	-I$(E4456)/source/webmlib

ENGINE_4456_SOURCES := \
	$(E4456)/openbor.c \
	$(E4456)/openborscript.c \
	$(E4456)/source/adpcmlib/adpcm.c \
	$(E4456)/source/gamelib/draw.c \
	$(E4456)/source/gamelib/draw16.c \
	$(E4456)/source/gamelib/draw32.c \
	$(E4456)/source/gamelib/font.c \
	$(E4456)/source/gamelib/translation.c \
	$(E4456)/source/gamelib/anigif.c \
	$(E4456)/source/gamelib/bitmap.c \
	$(E4456)/source/gamelib/screen.c \
	$(E4456)/source/gamelib/screen16.c \
	$(E4456)/source/gamelib/screen32.c \
	$(E4456)/source/gamelib/loadimg.c \
	$(E4456)/source/gamelib/palette.c \
	$(E4456)/source/gamelib/packfile.c \
	$(E4456)/source/gamelib/filecache.c \
	$(E4456)/source/gamelib/pixelformat.c \
	$(E4456)/source/gamelib/soundmix.c \
	$(E4456)/source/gamelib/spriteq.c \
	$(E4456)/source/gamelib/sprite.c \
	$(E4456)/source/gamelib/spritex8p16.c \
	$(E4456)/source/gamelib/spritex8p32.c \
	$(E4456)/source/gamelib/models.c \
	$(E4456)/source/gamelib/transform.c \
	$(E4456)/source/scriptlib/StackedSymbolTable.c \
	$(E4456)/source/scriptlib/ScriptVariant.c \
	$(E4456)/source/scriptlib/SymbolTable.c \
	$(E4456)/source/scriptlib/Instruction.c \
	$(E4456)/source/scriptlib/Interpreter.c \
	$(E4456)/source/scriptlib/ImportCache.c \
	$(E4456)/source/scriptlib/ParserSet.c \
	$(E4456)/source/scriptlib/Parser.c \
	$(E4456)/source/scriptlib/Lexer.c \
	$(E4456)/source/scriptlib/Stack.c \
	$(E4456)/source/scriptlib/List.c \
	$(E4456)/source/preprocessorlib/pp_lexer.c \
	$(E4456)/source/preprocessorlib/pp_parser.c \
	$(E4456)/source/preprocessorlib/pp_expr.c \
	$(E4456)/source/ramlib/ram.c \
	$(E4456)/source/randlib/rand32.c \
	$(E4456)/source/pnglib/pngdec.c \
	$(E4456)/source/pnglib/savepng.c \
	$(E4456)/source/stringptr.c \
	$(E4456)/source/utils.c \
	$(E4456)/source/stristr.c \
	$(E4456)/source/omath.c \
	$(E4456)/source/gamelib/commands.c \
	$(E4456)/libretro/glue.c \
	$(E4456)/libretro/video.c \
	$(E4456)/libretro/control.c \
	$(E4456)/libretro/sblaster.c \
	$(E4456)/libretro/timer.c
