# OpenBOR v3.0 Build 6258 (DCurrent/openbor tag v6258, 2018-07-05), extra engine
E6258 := $(CORE_DIR)/engines/6258

ENGINE_6258_NAME  := v3.0 Build 6258
ENGINE_6258_FLAGS := -fno-common \
	-I$(E6258)/libretro \
	-I$(E6258) \
	-I$(E6258)/source \
	-I$(E6258)/source/adpcmlib \
	-I$(E6258)/source/gamelib \
	-I$(E6258)/source/preprocessorlib \
	-I$(E6258)/source/ramlib \
	-I$(E6258)/source/randlib \
	-I$(E6258)/source/scriptlib \
	-I$(E6258)/source/openborscript \
	-I$(E6258)/source/pnglib \
	-I$(E6258)/source/webmlib

ENGINE_6258_SOURCES := \
	$(E6258)/openbor.c \
	$(E6258)/openborscript.c \
	$(E6258)/source/adpcmlib/adpcm.c \
	$(E6258)/source/gamelib/draw.c \
	$(E6258)/source/gamelib/draw16.c \
	$(E6258)/source/gamelib/draw32.c \
	$(E6258)/source/gamelib/font.c \
	$(E6258)/source/gamelib/translation.c \
	$(E6258)/source/gamelib/anigif.c \
	$(E6258)/source/gamelib/bitmap.c \
	$(E6258)/source/gamelib/screen.c \
	$(E6258)/source/gamelib/screen16.c \
	$(E6258)/source/gamelib/screen32.c \
	$(E6258)/source/gamelib/loadimg.c \
	$(E6258)/source/gamelib/palette.c \
	$(E6258)/source/gamelib/packfile.c \
	$(E6258)/source/gamelib/filecache.c \
	$(E6258)/source/gamelib/pixelformat.c \
	$(E6258)/source/gamelib/soundmix.c \
	$(E6258)/source/gamelib/spriteq.c \
	$(E6258)/source/gamelib/sprite.c \
	$(E6258)/source/gamelib/spritex8p16.c \
	$(E6258)/source/gamelib/spritex8p32.c \
	$(E6258)/source/gamelib/models.c \
	$(E6258)/source/gamelib/transform.c \
	$(E6258)/source/scriptlib/StackedSymbolTable.c \
	$(E6258)/source/scriptlib/ScriptVariant.c \
	$(E6258)/source/scriptlib/SymbolTable.c \
	$(E6258)/source/scriptlib/Instruction.c \
	$(E6258)/source/scriptlib/Interpreter.c \
	$(E6258)/source/scriptlib/ImportCache.c \
	$(E6258)/source/scriptlib/ParserSet.c \
	$(E6258)/source/scriptlib/Parser.c \
	$(E6258)/source/scriptlib/Lexer.c \
	$(E6258)/source/scriptlib/Stack.c \
	$(E6258)/source/scriptlib/List.c \
	$(E6258)/source/preprocessorlib/pp_lexer.c \
	$(E6258)/source/preprocessorlib/pp_parser.c \
	$(E6258)/source/preprocessorlib/pp_expr.c \
	$(E6258)/source/openborscript/animation.c \
	$(E6258)/source/openborscript/axis.c \
	$(E6258)/source/openborscript/binding.c \
	$(E6258)/source/openborscript/collision_attack.c \
	$(E6258)/source/openborscript/collision_body.c \
	$(E6258)/source/openborscript/energy_status.c \
	$(E6258)/source/openborscript/entity.c \
	$(E6258)/source/openborscript/index.c \
	$(E6258)/source/openborscript/layer.c \
	$(E6258)/source/openborscript/level.c \
	$(E6258)/source/openborscript/math.c \
	$(E6258)/source/openborscript/string.c \
	$(E6258)/source/ramlib/ram.c \
	$(E6258)/source/randlib/rand32.c \
	$(E6258)/source/pnglib/pngdec.c \
	$(E6258)/source/pnglib/savepng.c \
	$(E6258)/source/stringptr.c \
	$(E6258)/source/utils.c \
	$(E6258)/source/stristr.c \
	$(E6258)/source/omath.c \
	$(E6258)/source/gamelib/commands.c \
	$(E6258)/source/openborscript/constant.c \
	$(E6258)/libretro/glue.c \
	$(E6258)/libretro/video.c \
	$(E6258)/libretro/control.c \
	$(E6258)/libretro/sblaster.c \
	$(E6258)/libretro/timer.c
