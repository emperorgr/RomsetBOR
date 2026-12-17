# OpenBOR v3.0 Build 4432 (DCurrent/openbor tag v4432, 2017-03-31), extra engine
E4432 := $(CORE_DIR)/engines/4432

ENGINE_4432_NAME  := v3.0 Build 4432
ENGINE_4432_FLAGS := -fno-common \
	-I$(E4432)/libretro \
	-I$(E4432) \
	-I$(E4432)/source \
	-I$(E4432)/source/adpcmlib \
	-I$(E4432)/source/gamelib \
	-I$(E4432)/source/preprocessorlib \
	-I$(E4432)/source/ramlib \
	-I$(E4432)/source/randlib \
	-I$(E4432)/source/scriptlib \
	-I$(E4432)/source/pnglib \
	-I$(E4432)/source/webmlib

ENGINE_4432_SOURCES := \
	$(E4432)/openbor.c \
	$(E4432)/openborscript.c \
	$(E4432)/source/adpcmlib/adpcm.c \
	$(E4432)/source/gamelib/draw.c \
	$(E4432)/source/gamelib/draw16.c \
	$(E4432)/source/gamelib/draw32.c \
	$(E4432)/source/gamelib/font.c \
	$(E4432)/source/gamelib/translation.c \
	$(E4432)/source/gamelib/anigif.c \
	$(E4432)/source/gamelib/bitmap.c \
	$(E4432)/source/gamelib/screen.c \
	$(E4432)/source/gamelib/screen16.c \
	$(E4432)/source/gamelib/screen32.c \
	$(E4432)/source/gamelib/loadimg.c \
	$(E4432)/source/gamelib/palette.c \
	$(E4432)/source/gamelib/packfile.c \
	$(E4432)/source/gamelib/filecache.c \
	$(E4432)/source/gamelib/pixelformat.c \
	$(E4432)/source/gamelib/soundmix.c \
	$(E4432)/source/gamelib/spriteq.c \
	$(E4432)/source/gamelib/sprite.c \
	$(E4432)/source/gamelib/spritex8p16.c \
	$(E4432)/source/gamelib/spritex8p32.c \
	$(E4432)/source/gamelib/models.c \
	$(E4432)/source/gamelib/transform.c \
	$(E4432)/source/scriptlib/StackedSymbolTable.c \
	$(E4432)/source/scriptlib/ScriptVariant.c \
	$(E4432)/source/scriptlib/SymbolTable.c \
	$(E4432)/source/scriptlib/Instruction.c \
	$(E4432)/source/scriptlib/Interpreter.c \
	$(E4432)/source/scriptlib/ImportCache.c \
	$(E4432)/source/scriptlib/ParserSet.c \
	$(E4432)/source/scriptlib/Parser.c \
	$(E4432)/source/scriptlib/Lexer.c \
	$(E4432)/source/scriptlib/Stack.c \
	$(E4432)/source/scriptlib/List.c \
	$(E4432)/source/preprocessorlib/pp_lexer.c \
	$(E4432)/source/preprocessorlib/pp_parser.c \
	$(E4432)/source/preprocessorlib/pp_expr.c \
	$(E4432)/source/ramlib/ram.c \
	$(E4432)/source/randlib/rand32.c \
	$(E4432)/source/pnglib/pngdec.c \
	$(E4432)/source/pnglib/savepng.c \
	$(E4432)/source/stringptr.c \
	$(E4432)/source/utils.c \
	$(E4432)/source/stristr.c \
	$(E4432)/source/omath.c \
	$(E4432)/source/gamelib/commands.c \
	$(E4432)/libretro/glue.c \
	$(E4432)/libretro/video.c \
	$(E4432)/libretro/control.c \
	$(E4432)/libretro/sblaster.c \
	$(E4432)/libretro/timer.c
