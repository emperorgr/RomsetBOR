# OpenBOR v3.0 Build 4905 (DCurrent/openbor tag v4905, 2018-04-04), extra engine
E4905 := $(CORE_DIR)/engines/4905

ENGINE_4905_NAME  := v3.0 Build 4905
ENGINE_4905_FLAGS := -fno-common \
	-I$(E4905)/libretro \
	-I$(E4905) \
	-I$(E4905)/source \
	-I$(E4905)/source/adpcmlib \
	-I$(E4905)/source/gamelib \
	-I$(E4905)/source/preprocessorlib \
	-I$(E4905)/source/ramlib \
	-I$(E4905)/source/randlib \
	-I$(E4905)/source/scriptlib \
	-I$(E4905)/source/openborscript \
	-I$(E4905)/source/pnglib \
	-I$(E4905)/source/webmlib

ENGINE_4905_SOURCES := \
	$(E4905)/openbor.c \
	$(E4905)/openborscript.c \
	$(E4905)/source/adpcmlib/adpcm.c \
	$(E4905)/source/gamelib/draw.c \
	$(E4905)/source/gamelib/draw16.c \
	$(E4905)/source/gamelib/draw32.c \
	$(E4905)/source/gamelib/font.c \
	$(E4905)/source/gamelib/translation.c \
	$(E4905)/source/gamelib/anigif.c \
	$(E4905)/source/gamelib/bitmap.c \
	$(E4905)/source/gamelib/screen.c \
	$(E4905)/source/gamelib/screen16.c \
	$(E4905)/source/gamelib/screen32.c \
	$(E4905)/source/gamelib/loadimg.c \
	$(E4905)/source/gamelib/palette.c \
	$(E4905)/source/gamelib/packfile.c \
	$(E4905)/source/gamelib/filecache.c \
	$(E4905)/source/gamelib/pixelformat.c \
	$(E4905)/source/gamelib/soundmix.c \
	$(E4905)/source/gamelib/spriteq.c \
	$(E4905)/source/gamelib/sprite.c \
	$(E4905)/source/gamelib/spritex8p16.c \
	$(E4905)/source/gamelib/spritex8p32.c \
	$(E4905)/source/gamelib/models.c \
	$(E4905)/source/gamelib/transform.c \
	$(E4905)/source/scriptlib/StackedSymbolTable.c \
	$(E4905)/source/scriptlib/ScriptVariant.c \
	$(E4905)/source/scriptlib/SymbolTable.c \
	$(E4905)/source/scriptlib/Instruction.c \
	$(E4905)/source/scriptlib/Interpreter.c \
	$(E4905)/source/scriptlib/ImportCache.c \
	$(E4905)/source/scriptlib/ParserSet.c \
	$(E4905)/source/scriptlib/Parser.c \
	$(E4905)/source/scriptlib/Lexer.c \
	$(E4905)/source/scriptlib/Stack.c \
	$(E4905)/source/scriptlib/List.c \
	$(E4905)/source/preprocessorlib/pp_lexer.c \
	$(E4905)/source/preprocessorlib/pp_parser.c \
	$(E4905)/source/preprocessorlib/pp_expr.c \
	$(E4905)/source/openborscript/animation.c \
	$(E4905)/source/openborscript/binding.c \
	$(E4905)/source/openborscript/collision_attack.c \
	$(E4905)/source/openborscript/collision_body.c \
	$(E4905)/source/openborscript/index.c \
	$(E4905)/source/openborscript/layer.c \
	$(E4905)/source/openborscript/level.c \
	$(E4905)/source/openborscript/math.c \
	$(E4905)/source/openborscript/string.c \
	$(E4905)/source/ramlib/ram.c \
	$(E4905)/source/randlib/rand32.c \
	$(E4905)/source/pnglib/pngdec.c \
	$(E4905)/source/pnglib/savepng.c \
	$(E4905)/source/stringptr.c \
	$(E4905)/source/utils.c \
	$(E4905)/source/stristr.c \
	$(E4905)/source/omath.c \
	$(E4905)/source/gamelib/commands.c \
	$(E4905)/source/openborscript/constant.c \
	$(E4905)/libretro/glue.c \
	$(E4905)/libretro/video.c \
	$(E4905)/libretro/control.c \
	$(E4905)/libretro/sblaster.c \
	$(E4905)/libretro/timer.c
