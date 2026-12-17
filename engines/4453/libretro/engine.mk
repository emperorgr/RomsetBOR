# OpenBOR v3.0 Build 4453 (DCurrent/openbor tag v4453, 2017-04-08), extra engine
E4453 := $(CORE_DIR)/engines/4453

ENGINE_4453_NAME  := v3.0 Build 4453
ENGINE_4453_FLAGS := -fno-common \
	-I$(E4453)/libretro \
	-I$(E4453) \
	-I$(E4453)/source \
	-I$(E4453)/source/adpcmlib \
	-I$(E4453)/source/gamelib \
	-I$(E4453)/source/preprocessorlib \
	-I$(E4453)/source/ramlib \
	-I$(E4453)/source/randlib \
	-I$(E4453)/source/scriptlib \
	-I$(E4453)/source/pnglib \
	-I$(E4453)/source/webmlib

ENGINE_4453_SOURCES := \
	$(E4453)/openbor.c \
	$(E4453)/openborscript.c \
	$(E4453)/source/adpcmlib/adpcm.c \
	$(E4453)/source/gamelib/draw.c \
	$(E4453)/source/gamelib/draw16.c \
	$(E4453)/source/gamelib/draw32.c \
	$(E4453)/source/gamelib/font.c \
	$(E4453)/source/gamelib/translation.c \
	$(E4453)/source/gamelib/anigif.c \
	$(E4453)/source/gamelib/bitmap.c \
	$(E4453)/source/gamelib/screen.c \
	$(E4453)/source/gamelib/screen16.c \
	$(E4453)/source/gamelib/screen32.c \
	$(E4453)/source/gamelib/loadimg.c \
	$(E4453)/source/gamelib/palette.c \
	$(E4453)/source/gamelib/packfile.c \
	$(E4453)/source/gamelib/filecache.c \
	$(E4453)/source/gamelib/pixelformat.c \
	$(E4453)/source/gamelib/soundmix.c \
	$(E4453)/source/gamelib/spriteq.c \
	$(E4453)/source/gamelib/sprite.c \
	$(E4453)/source/gamelib/spritex8p16.c \
	$(E4453)/source/gamelib/spritex8p32.c \
	$(E4453)/source/gamelib/models.c \
	$(E4453)/source/gamelib/transform.c \
	$(E4453)/source/scriptlib/StackedSymbolTable.c \
	$(E4453)/source/scriptlib/ScriptVariant.c \
	$(E4453)/source/scriptlib/SymbolTable.c \
	$(E4453)/source/scriptlib/Instruction.c \
	$(E4453)/source/scriptlib/Interpreter.c \
	$(E4453)/source/scriptlib/ImportCache.c \
	$(E4453)/source/scriptlib/ParserSet.c \
	$(E4453)/source/scriptlib/Parser.c \
	$(E4453)/source/scriptlib/Lexer.c \
	$(E4453)/source/scriptlib/Stack.c \
	$(E4453)/source/scriptlib/List.c \
	$(E4453)/source/preprocessorlib/pp_lexer.c \
	$(E4453)/source/preprocessorlib/pp_parser.c \
	$(E4453)/source/preprocessorlib/pp_expr.c \
	$(E4453)/source/ramlib/ram.c \
	$(E4453)/source/randlib/rand32.c \
	$(E4453)/source/pnglib/pngdec.c \
	$(E4453)/source/pnglib/savepng.c \
	$(E4453)/source/stringptr.c \
	$(E4453)/source/utils.c \
	$(E4453)/source/stristr.c \
	$(E4453)/source/omath.c \
	$(E4453)/source/gamelib/commands.c \
	$(E4453)/libretro/glue.c \
	$(E4453)/libretro/video.c \
	$(E4453)/libretro/control.c \
	$(E4453)/libretro/sblaster.c \
	$(E4453)/libretro/timer.c
