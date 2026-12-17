# OpenBOR v3.0 Build 4682 (DCurrent/openbor tag v4682, 2018-02-16), extra engine
E4682 := $(CORE_DIR)/engines/4682

ENGINE_4682_NAME  := v3.0 Build 4682
ENGINE_4682_FLAGS := -fno-common \
	-I$(E4682)/libretro \
	-I$(E4682) \
	-I$(E4682)/source \
	-I$(E4682)/source/adpcmlib \
	-I$(E4682)/source/gamelib \
	-I$(E4682)/source/preprocessorlib \
	-I$(E4682)/source/ramlib \
	-I$(E4682)/source/randlib \
	-I$(E4682)/source/scriptlib \
	-I$(E4682)/source/openborscript \
	-I$(E4682)/source/pnglib \
	-I$(E4682)/source/webmlib

ENGINE_4682_SOURCES := \
	$(E4682)/openbor.c \
	$(E4682)/openborscript.c \
	$(E4682)/source/adpcmlib/adpcm.c \
	$(E4682)/source/gamelib/draw.c \
	$(E4682)/source/gamelib/draw16.c \
	$(E4682)/source/gamelib/draw32.c \
	$(E4682)/source/gamelib/font.c \
	$(E4682)/source/gamelib/translation.c \
	$(E4682)/source/gamelib/anigif.c \
	$(E4682)/source/gamelib/bitmap.c \
	$(E4682)/source/gamelib/screen.c \
	$(E4682)/source/gamelib/screen16.c \
	$(E4682)/source/gamelib/screen32.c \
	$(E4682)/source/gamelib/loadimg.c \
	$(E4682)/source/gamelib/palette.c \
	$(E4682)/source/gamelib/packfile.c \
	$(E4682)/source/gamelib/filecache.c \
	$(E4682)/source/gamelib/pixelformat.c \
	$(E4682)/source/gamelib/soundmix.c \
	$(E4682)/source/gamelib/spriteq.c \
	$(E4682)/source/gamelib/sprite.c \
	$(E4682)/source/gamelib/spritex8p16.c \
	$(E4682)/source/gamelib/spritex8p32.c \
	$(E4682)/source/gamelib/models.c \
	$(E4682)/source/gamelib/transform.c \
	$(E4682)/source/scriptlib/StackedSymbolTable.c \
	$(E4682)/source/scriptlib/ScriptVariant.c \
	$(E4682)/source/scriptlib/SymbolTable.c \
	$(E4682)/source/scriptlib/Instruction.c \
	$(E4682)/source/scriptlib/Interpreter.c \
	$(E4682)/source/scriptlib/ImportCache.c \
	$(E4682)/source/scriptlib/ParserSet.c \
	$(E4682)/source/scriptlib/Parser.c \
	$(E4682)/source/scriptlib/Lexer.c \
	$(E4682)/source/scriptlib/Stack.c \
	$(E4682)/source/scriptlib/List.c \
	$(E4682)/source/preprocessorlib/pp_lexer.c \
	$(E4682)/source/preprocessorlib/pp_parser.c \
	$(E4682)/source/preprocessorlib/pp_expr.c \
	$(E4682)/source/openborscript/animation.c \
	$(E4682)/source/openborscript/collision_attack.c \
	$(E4682)/source/openborscript/collision_body.c \
	$(E4682)/source/openborscript/index.c \
	$(E4682)/source/openborscript/layer.c \
	$(E4682)/source/openborscript/level.c \
	$(E4682)/source/openborscript/math.c \
	$(E4682)/source/openborscript/string.c \
	$(E4682)/source/ramlib/ram.c \
	$(E4682)/source/randlib/rand32.c \
	$(E4682)/source/pnglib/pngdec.c \
	$(E4682)/source/pnglib/savepng.c \
	$(E4682)/source/stringptr.c \
	$(E4682)/source/utils.c \
	$(E4682)/source/stristr.c \
	$(E4682)/source/omath.c \
	$(E4682)/source/gamelib/commands.c \
	$(E4682)/source/openborscript/constant.c \
	$(E4682)/libretro/glue.c \
	$(E4682)/libretro/video.c \
	$(E4682)/libretro/control.c \
	$(E4682)/libretro/sblaster.c \
	$(E4682)/libretro/timer.c
