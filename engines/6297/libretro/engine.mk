# OpenBOR v3.0 Build 6297 (DCurrent/openbor tag v6297, 2018-07-13), extra engine
E6297 := $(CORE_DIR)/engines/6297

ENGINE_6297_NAME  := v3.0 Build 6297
ENGINE_6297_FLAGS := -fno-common \
	-I$(E6297)/libretro \
	-I$(E6297) \
	-I$(E6297)/source \
	-I$(E6297)/source/adpcmlib \
	-I$(E6297)/source/gamelib \
	-I$(E6297)/source/preprocessorlib \
	-I$(E6297)/source/ramlib \
	-I$(E6297)/source/randlib \
	-I$(E6297)/source/scriptlib \
	-I$(E6297)/source/openborscript \
	-I$(E6297)/source/pnglib \
	-I$(E6297)/source/webmlib

ENGINE_6297_SOURCES := \
	$(E6297)/openbor.c \
	$(E6297)/openborscript.c \
	$(E6297)/source/adpcmlib/adpcm.c \
	$(E6297)/source/gamelib/draw.c \
	$(E6297)/source/gamelib/draw16.c \
	$(E6297)/source/gamelib/draw32.c \
	$(E6297)/source/gamelib/font.c \
	$(E6297)/source/gamelib/translation.c \
	$(E6297)/source/gamelib/anigif.c \
	$(E6297)/source/gamelib/bitmap.c \
	$(E6297)/source/gamelib/screen.c \
	$(E6297)/source/gamelib/screen16.c \
	$(E6297)/source/gamelib/screen32.c \
	$(E6297)/source/gamelib/loadimg.c \
	$(E6297)/source/gamelib/palette.c \
	$(E6297)/source/gamelib/packfile.c \
	$(E6297)/source/gamelib/filecache.c \
	$(E6297)/source/gamelib/pixelformat.c \
	$(E6297)/source/gamelib/soundmix.c \
	$(E6297)/source/gamelib/spriteq.c \
	$(E6297)/source/gamelib/sprite.c \
	$(E6297)/source/gamelib/spritex8p16.c \
	$(E6297)/source/gamelib/spritex8p32.c \
	$(E6297)/source/gamelib/models.c \
	$(E6297)/source/gamelib/transform.c \
	$(E6297)/source/scriptlib/StackedSymbolTable.c \
	$(E6297)/source/scriptlib/ScriptVariant.c \
	$(E6297)/source/scriptlib/SymbolTable.c \
	$(E6297)/source/scriptlib/Instruction.c \
	$(E6297)/source/scriptlib/Interpreter.c \
	$(E6297)/source/scriptlib/ImportCache.c \
	$(E6297)/source/scriptlib/ParserSet.c \
	$(E6297)/source/scriptlib/Parser.c \
	$(E6297)/source/scriptlib/Lexer.c \
	$(E6297)/source/scriptlib/Stack.c \
	$(E6297)/source/scriptlib/List.c \
	$(E6297)/source/preprocessorlib/pp_lexer.c \
	$(E6297)/source/preprocessorlib/pp_parser.c \
	$(E6297)/source/preprocessorlib/pp_expr.c \
	$(E6297)/source/openborscript/commands.c \
	$(E6297)/source/openborscript/animation.c \
	$(E6297)/source/openborscript/axis.c \
	$(E6297)/source/openborscript/binding.c \
	$(E6297)/source/openborscript/collision_attack.c \
	$(E6297)/source/openborscript/collision_body.c \
	$(E6297)/source/openborscript/energy_status.c \
	$(E6297)/source/openborscript/entity.c \
	$(E6297)/source/openborscript/index.c \
	$(E6297)/source/openborscript/layer.c \
	$(E6297)/source/openborscript/level.c \
	$(E6297)/source/openborscript/math.c \
	$(E6297)/source/openborscript/string.c \
	$(E6297)/source/ramlib/ram.c \
	$(E6297)/source/randlib/rand32.c \
	$(E6297)/source/pnglib/pngdec.c \
	$(E6297)/source/pnglib/savepng.c \
	$(E6297)/source/stringptr.c \
	$(E6297)/source/utils.c \
	$(E6297)/source/stristr.c \
	$(E6297)/source/omath.c \
	$(E6297)/source/openborscript/constant.c \
	$(E6297)/libretro/glue.c \
	$(E6297)/libretro/video.c \
	$(E6297)/libretro/control.c \
	$(E6297)/libretro/sblaster.c \
	$(E6297)/libretro/timer.c
