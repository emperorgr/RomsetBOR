# OpenBOR v3.0 Build 4742 (DCurrent/openbor tag v4742, 2018-03-17), extra engine
E4742 := $(CORE_DIR)/engines/4742

ENGINE_4742_NAME  := v3.0 Build 4742
ENGINE_4742_FLAGS := -fno-common \
	-I$(E4742)/libretro \
	-I$(E4742) \
	-I$(E4742)/source \
	-I$(E4742)/source/adpcmlib \
	-I$(E4742)/source/gamelib \
	-I$(E4742)/source/preprocessorlib \
	-I$(E4742)/source/ramlib \
	-I$(E4742)/source/randlib \
	-I$(E4742)/source/scriptlib \
	-I$(E4742)/source/openborscript \
	-I$(E4742)/source/pnglib \
	-I$(E4742)/source/webmlib

ENGINE_4742_SOURCES := \
	$(E4742)/openbor.c \
	$(E4742)/openborscript.c \
	$(E4742)/source/adpcmlib/adpcm.c \
	$(E4742)/source/gamelib/draw.c \
	$(E4742)/source/gamelib/draw16.c \
	$(E4742)/source/gamelib/draw32.c \
	$(E4742)/source/gamelib/font.c \
	$(E4742)/source/gamelib/translation.c \
	$(E4742)/source/gamelib/anigif.c \
	$(E4742)/source/gamelib/bitmap.c \
	$(E4742)/source/gamelib/screen.c \
	$(E4742)/source/gamelib/screen16.c \
	$(E4742)/source/gamelib/screen32.c \
	$(E4742)/source/gamelib/loadimg.c \
	$(E4742)/source/gamelib/palette.c \
	$(E4742)/source/gamelib/packfile.c \
	$(E4742)/source/gamelib/filecache.c \
	$(E4742)/source/gamelib/pixelformat.c \
	$(E4742)/source/gamelib/soundmix.c \
	$(E4742)/source/gamelib/spriteq.c \
	$(E4742)/source/gamelib/sprite.c \
	$(E4742)/source/gamelib/spritex8p16.c \
	$(E4742)/source/gamelib/spritex8p32.c \
	$(E4742)/source/gamelib/models.c \
	$(E4742)/source/gamelib/transform.c \
	$(E4742)/source/scriptlib/StackedSymbolTable.c \
	$(E4742)/source/scriptlib/ScriptVariant.c \
	$(E4742)/source/scriptlib/SymbolTable.c \
	$(E4742)/source/scriptlib/Instruction.c \
	$(E4742)/source/scriptlib/Interpreter.c \
	$(E4742)/source/scriptlib/ImportCache.c \
	$(E4742)/source/scriptlib/ParserSet.c \
	$(E4742)/source/scriptlib/Parser.c \
	$(E4742)/source/scriptlib/Lexer.c \
	$(E4742)/source/scriptlib/Stack.c \
	$(E4742)/source/scriptlib/List.c \
	$(E4742)/source/preprocessorlib/pp_lexer.c \
	$(E4742)/source/preprocessorlib/pp_parser.c \
	$(E4742)/source/preprocessorlib/pp_expr.c \
	$(E4742)/source/openborscript/animation.c \
	$(E4742)/source/openborscript/collision_attack.c \
	$(E4742)/source/openborscript/collision_body.c \
	$(E4742)/source/openborscript/index.c \
	$(E4742)/source/openborscript/layer.c \
	$(E4742)/source/openborscript/level.c \
	$(E4742)/source/openborscript/math.c \
	$(E4742)/source/openborscript/string.c \
	$(E4742)/source/ramlib/ram.c \
	$(E4742)/source/randlib/rand32.c \
	$(E4742)/source/pnglib/pngdec.c \
	$(E4742)/source/pnglib/savepng.c \
	$(E4742)/source/stringptr.c \
	$(E4742)/source/utils.c \
	$(E4742)/source/stristr.c \
	$(E4742)/source/omath.c \
	$(E4742)/source/gamelib/commands.c \
	$(E4742)/source/openborscript/constant.c \
	$(E4742)/libretro/glue.c \
	$(E4742)/libretro/video.c \
	$(E4742)/libretro/control.c \
	$(E4742)/libretro/sblaster.c \
	$(E4742)/libretro/timer.c
