# OpenBOR v3.0 Build 6385 (DCurrent/openbor tag v6385, 2018-08-08), extra engine
E6385 := $(CORE_DIR)/engines/6385

ENGINE_6385_NAME  := v3.0 Build 6385
ENGINE_6385_FLAGS := -fno-common \
	-I$(E6385)/libretro \
	-I$(E6385) \
	-I$(E6385)/source \
	-I$(E6385)/source/adpcmlib \
	-I$(E6385)/source/gamelib \
	-I$(E6385)/source/preprocessorlib \
	-I$(E6385)/source/ramlib \
	-I$(E6385)/source/randlib \
	-I$(E6385)/source/scriptlib \
	-I$(E6385)/source/openborscript \
	-I$(E6385)/source/pnglib \
	-I$(E6385)/source/webmlib

ENGINE_6385_SOURCES := \
	$(E6385)/openbor.c \
	$(E6385)/openborscript.c \
	$(E6385)/source/adpcmlib/adpcm.c \
	$(E6385)/source/gamelib/draw.c \
	$(E6385)/source/gamelib/draw16.c \
	$(E6385)/source/gamelib/draw32.c \
	$(E6385)/source/gamelib/font.c \
	$(E6385)/source/gamelib/translation.c \
	$(E6385)/source/gamelib/anigif.c \
	$(E6385)/source/gamelib/bitmap.c \
	$(E6385)/source/gamelib/screen.c \
	$(E6385)/source/gamelib/screen16.c \
	$(E6385)/source/gamelib/screen32.c \
	$(E6385)/source/gamelib/loadimg.c \
	$(E6385)/source/gamelib/palette.c \
	$(E6385)/source/gamelib/packfile.c \
	$(E6385)/source/gamelib/filecache.c \
	$(E6385)/source/gamelib/pixelformat.c \
	$(E6385)/source/gamelib/soundmix.c \
	$(E6385)/source/gamelib/spriteq.c \
	$(E6385)/source/gamelib/sprite.c \
	$(E6385)/source/gamelib/spritex8p16.c \
	$(E6385)/source/gamelib/spritex8p32.c \
	$(E6385)/source/gamelib/models.c \
	$(E6385)/source/gamelib/transform.c \
	$(E6385)/source/scriptlib/StackedSymbolTable.c \
	$(E6385)/source/scriptlib/ScriptVariant.c \
	$(E6385)/source/scriptlib/SymbolTable.c \
	$(E6385)/source/scriptlib/Instruction.c \
	$(E6385)/source/scriptlib/Interpreter.c \
	$(E6385)/source/scriptlib/ImportCache.c \
	$(E6385)/source/scriptlib/ParserSet.c \
	$(E6385)/source/scriptlib/Parser.c \
	$(E6385)/source/scriptlib/Lexer.c \
	$(E6385)/source/scriptlib/Stack.c \
	$(E6385)/source/scriptlib/List.c \
	$(E6385)/source/preprocessorlib/pp_lexer.c \
	$(E6385)/source/preprocessorlib/pp_parser.c \
	$(E6385)/source/preprocessorlib/pp_expr.c \
	$(E6385)/source/openborscript/commands.c \
	$(E6385)/source/openborscript/animation.c \
	$(E6385)/source/openborscript/axis.c \
	$(E6385)/source/openborscript/binding.c \
	$(E6385)/source/openborscript/collision_attack.c \
	$(E6385)/source/openborscript/collision_body.c \
	$(E6385)/source/openborscript/collision_entity.c \
	$(E6385)/source/openborscript/constants.c \
	$(E6385)/source/openborscript/energy_status.c \
	$(E6385)/source/openborscript/entity.c \
	$(E6385)/source/openborscript/index.c \
	$(E6385)/source/openborscript/layer.c \
	$(E6385)/source/openborscript/level.c \
	$(E6385)/source/openborscript/math.c \
	$(E6385)/source/openborscript/string.c \
	$(E6385)/source/ramlib/ram.c \
	$(E6385)/source/randlib/rand32.c \
	$(E6385)/source/pnglib/pngdec.c \
	$(E6385)/source/pnglib/savepng.c \
	$(E6385)/source/stringptr.c \
	$(E6385)/source/utils.c \
	$(E6385)/source/stristr.c \
	$(E6385)/source/omath.c \
	$(E6385)/libretro/glue.c \
	$(E6385)/libretro/video.c \
	$(E6385)/libretro/control.c \
	$(E6385)/libretro/sblaster.c \
	$(E6385)/libretro/timer.c
