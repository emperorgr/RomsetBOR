# OpenBOR v3.0 Build 6384 (DCurrent/openbor tag v6384, 2018-08-07), extra engine
E6384 := $(CORE_DIR)/engines/6384

ENGINE_6384_NAME  := v3.0 Build 6384
ENGINE_6384_FLAGS := -fno-common \
	-I$(E6384)/libretro \
	-I$(E6384) \
	-I$(E6384)/source \
	-I$(E6384)/source/adpcmlib \
	-I$(E6384)/source/gamelib \
	-I$(E6384)/source/preprocessorlib \
	-I$(E6384)/source/ramlib \
	-I$(E6384)/source/randlib \
	-I$(E6384)/source/scriptlib \
	-I$(E6384)/source/openborscript \
	-I$(E6384)/source/pnglib \
	-I$(E6384)/source/webmlib

ENGINE_6384_SOURCES := \
	$(E6384)/openbor.c \
	$(E6384)/openborscript.c \
	$(E6384)/source/adpcmlib/adpcm.c \
	$(E6384)/source/gamelib/draw.c \
	$(E6384)/source/gamelib/draw16.c \
	$(E6384)/source/gamelib/draw32.c \
	$(E6384)/source/gamelib/font.c \
	$(E6384)/source/gamelib/translation.c \
	$(E6384)/source/gamelib/anigif.c \
	$(E6384)/source/gamelib/bitmap.c \
	$(E6384)/source/gamelib/screen.c \
	$(E6384)/source/gamelib/screen16.c \
	$(E6384)/source/gamelib/screen32.c \
	$(E6384)/source/gamelib/loadimg.c \
	$(E6384)/source/gamelib/palette.c \
	$(E6384)/source/gamelib/packfile.c \
	$(E6384)/source/gamelib/filecache.c \
	$(E6384)/source/gamelib/pixelformat.c \
	$(E6384)/source/gamelib/soundmix.c \
	$(E6384)/source/gamelib/spriteq.c \
	$(E6384)/source/gamelib/sprite.c \
	$(E6384)/source/gamelib/spritex8p16.c \
	$(E6384)/source/gamelib/spritex8p32.c \
	$(E6384)/source/gamelib/models.c \
	$(E6384)/source/gamelib/transform.c \
	$(E6384)/source/scriptlib/StackedSymbolTable.c \
	$(E6384)/source/scriptlib/ScriptVariant.c \
	$(E6384)/source/scriptlib/SymbolTable.c \
	$(E6384)/source/scriptlib/Instruction.c \
	$(E6384)/source/scriptlib/Interpreter.c \
	$(E6384)/source/scriptlib/ImportCache.c \
	$(E6384)/source/scriptlib/ParserSet.c \
	$(E6384)/source/scriptlib/Parser.c \
	$(E6384)/source/scriptlib/Lexer.c \
	$(E6384)/source/scriptlib/Stack.c \
	$(E6384)/source/scriptlib/List.c \
	$(E6384)/source/preprocessorlib/pp_lexer.c \
	$(E6384)/source/preprocessorlib/pp_parser.c \
	$(E6384)/source/preprocessorlib/pp_expr.c \
	$(E6384)/source/openborscript/commands.c \
	$(E6384)/source/openborscript/animation.c \
	$(E6384)/source/openborscript/axis.c \
	$(E6384)/source/openborscript/binding.c \
	$(E6384)/source/openborscript/collision_attack.c \
	$(E6384)/source/openborscript/collision_body.c \
	$(E6384)/source/openborscript/collision_entity.c \
	$(E6384)/source/openborscript/constants.c \
	$(E6384)/source/openborscript/energy_status.c \
	$(E6384)/source/openborscript/entity.c \
	$(E6384)/source/openborscript/index.c \
	$(E6384)/source/openborscript/layer.c \
	$(E6384)/source/openborscript/level.c \
	$(E6384)/source/openborscript/math.c \
	$(E6384)/source/openborscript/string.c \
	$(E6384)/source/ramlib/ram.c \
	$(E6384)/source/randlib/rand32.c \
	$(E6384)/source/pnglib/pngdec.c \
	$(E6384)/source/pnglib/savepng.c \
	$(E6384)/source/stringptr.c \
	$(E6384)/source/utils.c \
	$(E6384)/source/stristr.c \
	$(E6384)/source/omath.c \
	$(E6384)/libretro/glue.c \
	$(E6384)/libretro/video.c \
	$(E6384)/libretro/control.c \
	$(E6384)/libretro/sblaster.c \
	$(E6384)/libretro/timer.c
