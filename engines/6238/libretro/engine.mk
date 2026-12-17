# OpenBOR v3.0 Build 6238 (DCurrent/openbor tag v6238, 2018-07-02), extra engine
E6238 := $(CORE_DIR)/engines/6238

ENGINE_6238_NAME  := v3.0 Build 6238
ENGINE_6238_FLAGS := -fno-common \
	-I$(E6238)/libretro \
	-I$(E6238) \
	-I$(E6238)/source \
	-I$(E6238)/source/adpcmlib \
	-I$(E6238)/source/gamelib \
	-I$(E6238)/source/preprocessorlib \
	-I$(E6238)/source/ramlib \
	-I$(E6238)/source/randlib \
	-I$(E6238)/source/scriptlib \
	-I$(E6238)/source/openborscript \
	-I$(E6238)/source/pnglib \
	-I$(E6238)/source/webmlib

ENGINE_6238_SOURCES := \
	$(E6238)/openbor.c \
	$(E6238)/openborscript.c \
	$(E6238)/source/adpcmlib/adpcm.c \
	$(E6238)/source/gamelib/draw.c \
	$(E6238)/source/gamelib/draw16.c \
	$(E6238)/source/gamelib/draw32.c \
	$(E6238)/source/gamelib/font.c \
	$(E6238)/source/gamelib/translation.c \
	$(E6238)/source/gamelib/anigif.c \
	$(E6238)/source/gamelib/bitmap.c \
	$(E6238)/source/gamelib/screen.c \
	$(E6238)/source/gamelib/screen16.c \
	$(E6238)/source/gamelib/screen32.c \
	$(E6238)/source/gamelib/loadimg.c \
	$(E6238)/source/gamelib/palette.c \
	$(E6238)/source/gamelib/packfile.c \
	$(E6238)/source/gamelib/filecache.c \
	$(E6238)/source/gamelib/pixelformat.c \
	$(E6238)/source/gamelib/soundmix.c \
	$(E6238)/source/gamelib/spriteq.c \
	$(E6238)/source/gamelib/sprite.c \
	$(E6238)/source/gamelib/spritex8p16.c \
	$(E6238)/source/gamelib/spritex8p32.c \
	$(E6238)/source/gamelib/models.c \
	$(E6238)/source/gamelib/transform.c \
	$(E6238)/source/scriptlib/StackedSymbolTable.c \
	$(E6238)/source/scriptlib/ScriptVariant.c \
	$(E6238)/source/scriptlib/SymbolTable.c \
	$(E6238)/source/scriptlib/Instruction.c \
	$(E6238)/source/scriptlib/Interpreter.c \
	$(E6238)/source/scriptlib/ImportCache.c \
	$(E6238)/source/scriptlib/ParserSet.c \
	$(E6238)/source/scriptlib/Parser.c \
	$(E6238)/source/scriptlib/Lexer.c \
	$(E6238)/source/scriptlib/Stack.c \
	$(E6238)/source/scriptlib/List.c \
	$(E6238)/source/preprocessorlib/pp_lexer.c \
	$(E6238)/source/preprocessorlib/pp_parser.c \
	$(E6238)/source/preprocessorlib/pp_expr.c \
	$(E6238)/source/openborscript/animation.c \
	$(E6238)/source/openborscript/axis.c \
	$(E6238)/source/openborscript/binding.c \
	$(E6238)/source/openborscript/collision_attack.c \
	$(E6238)/source/openborscript/collision_body.c \
	$(E6238)/source/openborscript/energy_status.c \
	$(E6238)/source/openborscript/entity.c \
	$(E6238)/source/openborscript/index.c \
	$(E6238)/source/openborscript/layer.c \
	$(E6238)/source/openborscript/level.c \
	$(E6238)/source/openborscript/math.c \
	$(E6238)/source/openborscript/string.c \
	$(E6238)/source/ramlib/ram.c \
	$(E6238)/source/randlib/rand32.c \
	$(E6238)/source/pnglib/pngdec.c \
	$(E6238)/source/pnglib/savepng.c \
	$(E6238)/source/stringptr.c \
	$(E6238)/source/utils.c \
	$(E6238)/source/stristr.c \
	$(E6238)/source/omath.c \
	$(E6238)/source/gamelib/commands.c \
	$(E6238)/source/openborscript/constant.c \
	$(E6238)/libretro/glue.c \
	$(E6238)/libretro/video.c \
	$(E6238)/libretro/control.c \
	$(E6238)/libretro/sblaster.c \
	$(E6238)/libretro/timer.c
