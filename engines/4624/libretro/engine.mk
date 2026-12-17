# OpenBOR v3.0 Build 4624 (DCurrent/openbor tag v4624, 2018-01-09), extra engine
E4624 := $(CORE_DIR)/engines/4624

ENGINE_4624_NAME  := v3.0 Build 4624
ENGINE_4624_FLAGS := -fno-common \
	-I$(E4624)/libretro \
	-I$(E4624) \
	-I$(E4624)/source \
	-I$(E4624)/source/adpcmlib \
	-I$(E4624)/source/gamelib \
	-I$(E4624)/source/preprocessorlib \
	-I$(E4624)/source/ramlib \
	-I$(E4624)/source/randlib \
	-I$(E4624)/source/scriptlib \
	-I$(E4624)/source/openborscript \
	-I$(E4624)/source/pnglib \
	-I$(E4624)/source/webmlib

ENGINE_4624_SOURCES := \
	$(E4624)/openbor.c \
	$(E4624)/openborscript.c \
	$(E4624)/source/adpcmlib/adpcm.c \
	$(E4624)/source/gamelib/draw.c \
	$(E4624)/source/gamelib/draw16.c \
	$(E4624)/source/gamelib/draw32.c \
	$(E4624)/source/gamelib/font.c \
	$(E4624)/source/gamelib/translation.c \
	$(E4624)/source/gamelib/anigif.c \
	$(E4624)/source/gamelib/bitmap.c \
	$(E4624)/source/gamelib/screen.c \
	$(E4624)/source/gamelib/screen16.c \
	$(E4624)/source/gamelib/screen32.c \
	$(E4624)/source/gamelib/loadimg.c \
	$(E4624)/source/gamelib/palette.c \
	$(E4624)/source/gamelib/packfile.c \
	$(E4624)/source/gamelib/filecache.c \
	$(E4624)/source/gamelib/pixelformat.c \
	$(E4624)/source/gamelib/soundmix.c \
	$(E4624)/source/gamelib/spriteq.c \
	$(E4624)/source/gamelib/sprite.c \
	$(E4624)/source/gamelib/spritex8p16.c \
	$(E4624)/source/gamelib/spritex8p32.c \
	$(E4624)/source/gamelib/models.c \
	$(E4624)/source/gamelib/transform.c \
	$(E4624)/source/scriptlib/StackedSymbolTable.c \
	$(E4624)/source/scriptlib/ScriptVariant.c \
	$(E4624)/source/scriptlib/SymbolTable.c \
	$(E4624)/source/scriptlib/Instruction.c \
	$(E4624)/source/scriptlib/Interpreter.c \
	$(E4624)/source/scriptlib/ImportCache.c \
	$(E4624)/source/scriptlib/ParserSet.c \
	$(E4624)/source/scriptlib/Parser.c \
	$(E4624)/source/scriptlib/Lexer.c \
	$(E4624)/source/scriptlib/Stack.c \
	$(E4624)/source/scriptlib/List.c \
	$(E4624)/source/preprocessorlib/pp_lexer.c \
	$(E4624)/source/preprocessorlib/pp_parser.c \
	$(E4624)/source/preprocessorlib/pp_expr.c \
	$(E4624)/source/openborscript/animation.c \
	$(E4624)/source/openborscript/collision_attack.c \
	$(E4624)/source/openborscript/collision_body.c \
	$(E4624)/source/openborscript/index.c \
	$(E4624)/source/openborscript/layer.c \
	$(E4624)/source/openborscript/level.c \
	$(E4624)/source/openborscript/math.c \
	$(E4624)/source/openborscript/string.c \
	$(E4624)/source/ramlib/ram.c \
	$(E4624)/source/randlib/rand32.c \
	$(E4624)/source/pnglib/pngdec.c \
	$(E4624)/source/pnglib/savepng.c \
	$(E4624)/source/stringptr.c \
	$(E4624)/source/utils.c \
	$(E4624)/source/stristr.c \
	$(E4624)/source/omath.c \
	$(E4624)/source/gamelib/commands.c \
	$(E4624)/source/openborscript/constant.c \
	$(E4624)/libretro/glue.c \
	$(E4624)/libretro/video.c \
	$(E4624)/libretro/control.c \
	$(E4624)/libretro/sblaster.c \
	$(E4624)/libretro/timer.c
