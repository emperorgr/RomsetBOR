# OpenBOR v3.0 Build 6223 (DCurrent/openbor tag v6223, 2018-06-30), extra engine
E6223 := $(CORE_DIR)/engines/6223

ENGINE_6223_NAME  := v3.0 Build 6223
ENGINE_6223_FLAGS := -fno-common \
	-I$(E6223)/libretro \
	-I$(E6223) \
	-I$(E6223)/source \
	-I$(E6223)/source/adpcmlib \
	-I$(E6223)/source/gamelib \
	-I$(E6223)/source/preprocessorlib \
	-I$(E6223)/source/ramlib \
	-I$(E6223)/source/randlib \
	-I$(E6223)/source/scriptlib \
	-I$(E6223)/source/openborscript \
	-I$(E6223)/source/pnglib \
	-I$(E6223)/source/webmlib

ENGINE_6223_SOURCES := \
	$(E6223)/openbor.c \
	$(E6223)/openborscript.c \
	$(E6223)/source/adpcmlib/adpcm.c \
	$(E6223)/source/gamelib/draw.c \
	$(E6223)/source/gamelib/draw16.c \
	$(E6223)/source/gamelib/draw32.c \
	$(E6223)/source/gamelib/font.c \
	$(E6223)/source/gamelib/translation.c \
	$(E6223)/source/gamelib/anigif.c \
	$(E6223)/source/gamelib/bitmap.c \
	$(E6223)/source/gamelib/screen.c \
	$(E6223)/source/gamelib/screen16.c \
	$(E6223)/source/gamelib/screen32.c \
	$(E6223)/source/gamelib/loadimg.c \
	$(E6223)/source/gamelib/palette.c \
	$(E6223)/source/gamelib/packfile.c \
	$(E6223)/source/gamelib/filecache.c \
	$(E6223)/source/gamelib/pixelformat.c \
	$(E6223)/source/gamelib/soundmix.c \
	$(E6223)/source/gamelib/spriteq.c \
	$(E6223)/source/gamelib/sprite.c \
	$(E6223)/source/gamelib/spritex8p16.c \
	$(E6223)/source/gamelib/spritex8p32.c \
	$(E6223)/source/gamelib/models.c \
	$(E6223)/source/gamelib/transform.c \
	$(E6223)/source/scriptlib/StackedSymbolTable.c \
	$(E6223)/source/scriptlib/ScriptVariant.c \
	$(E6223)/source/scriptlib/SymbolTable.c \
	$(E6223)/source/scriptlib/Instruction.c \
	$(E6223)/source/scriptlib/Interpreter.c \
	$(E6223)/source/scriptlib/ImportCache.c \
	$(E6223)/source/scriptlib/ParserSet.c \
	$(E6223)/source/scriptlib/Parser.c \
	$(E6223)/source/scriptlib/Lexer.c \
	$(E6223)/source/scriptlib/Stack.c \
	$(E6223)/source/scriptlib/List.c \
	$(E6223)/source/preprocessorlib/pp_lexer.c \
	$(E6223)/source/preprocessorlib/pp_parser.c \
	$(E6223)/source/preprocessorlib/pp_expr.c \
	$(E6223)/source/openborscript/animation.c \
	$(E6223)/source/openborscript/axis.c \
	$(E6223)/source/openborscript/binding.c \
	$(E6223)/source/openborscript/collision_attack.c \
	$(E6223)/source/openborscript/collision_body.c \
	$(E6223)/source/openborscript/energy_status.c \
	$(E6223)/source/openborscript/entity.c \
	$(E6223)/source/openborscript/index.c \
	$(E6223)/source/openborscript/layer.c \
	$(E6223)/source/openborscript/level.c \
	$(E6223)/source/openborscript/math.c \
	$(E6223)/source/openborscript/string.c \
	$(E6223)/source/ramlib/ram.c \
	$(E6223)/source/randlib/rand32.c \
	$(E6223)/source/pnglib/pngdec.c \
	$(E6223)/source/pnglib/savepng.c \
	$(E6223)/source/stringptr.c \
	$(E6223)/source/utils.c \
	$(E6223)/source/stristr.c \
	$(E6223)/source/omath.c \
	$(E6223)/source/gamelib/commands.c \
	$(E6223)/source/openborscript/constant.c \
	$(E6223)/libretro/glue.c \
	$(E6223)/libretro/video.c \
	$(E6223)/libretro/control.c \
	$(E6223)/libretro/sblaster.c \
	$(E6223)/libretro/timer.c
