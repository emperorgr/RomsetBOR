# OpenBOR v3.0 Build 6276 (DCurrent/openbor tag v6276, 2018-07-09), extra engine
E6276 := $(CORE_DIR)/engines/6276

ENGINE_6276_NAME  := v3.0 Build 6276
ENGINE_6276_FLAGS := -fno-common \
	-I$(E6276)/libretro \
	-I$(E6276) \
	-I$(E6276)/source \
	-I$(E6276)/source/adpcmlib \
	-I$(E6276)/source/gamelib \
	-I$(E6276)/source/preprocessorlib \
	-I$(E6276)/source/ramlib \
	-I$(E6276)/source/randlib \
	-I$(E6276)/source/scriptlib \
	-I$(E6276)/source/openborscript \
	-I$(E6276)/source/pnglib \
	-I$(E6276)/source/webmlib

ENGINE_6276_SOURCES := \
	$(E6276)/openbor.c \
	$(E6276)/openborscript.c \
	$(E6276)/source/adpcmlib/adpcm.c \
	$(E6276)/source/gamelib/draw.c \
	$(E6276)/source/gamelib/draw16.c \
	$(E6276)/source/gamelib/draw32.c \
	$(E6276)/source/gamelib/font.c \
	$(E6276)/source/gamelib/translation.c \
	$(E6276)/source/gamelib/anigif.c \
	$(E6276)/source/gamelib/bitmap.c \
	$(E6276)/source/gamelib/screen.c \
	$(E6276)/source/gamelib/screen16.c \
	$(E6276)/source/gamelib/screen32.c \
	$(E6276)/source/gamelib/loadimg.c \
	$(E6276)/source/gamelib/palette.c \
	$(E6276)/source/gamelib/packfile.c \
	$(E6276)/source/gamelib/filecache.c \
	$(E6276)/source/gamelib/pixelformat.c \
	$(E6276)/source/gamelib/soundmix.c \
	$(E6276)/source/gamelib/spriteq.c \
	$(E6276)/source/gamelib/sprite.c \
	$(E6276)/source/gamelib/spritex8p16.c \
	$(E6276)/source/gamelib/spritex8p32.c \
	$(E6276)/source/gamelib/models.c \
	$(E6276)/source/gamelib/transform.c \
	$(E6276)/source/scriptlib/StackedSymbolTable.c \
	$(E6276)/source/scriptlib/ScriptVariant.c \
	$(E6276)/source/scriptlib/SymbolTable.c \
	$(E6276)/source/scriptlib/Instruction.c \
	$(E6276)/source/scriptlib/Interpreter.c \
	$(E6276)/source/scriptlib/ImportCache.c \
	$(E6276)/source/scriptlib/ParserSet.c \
	$(E6276)/source/scriptlib/Parser.c \
	$(E6276)/source/scriptlib/Lexer.c \
	$(E6276)/source/scriptlib/Stack.c \
	$(E6276)/source/scriptlib/List.c \
	$(E6276)/source/preprocessorlib/pp_lexer.c \
	$(E6276)/source/preprocessorlib/pp_parser.c \
	$(E6276)/source/preprocessorlib/pp_expr.c \
	$(E6276)/source/openborscript/animation.c \
	$(E6276)/source/openborscript/axis.c \
	$(E6276)/source/openborscript/binding.c \
	$(E6276)/source/openborscript/collision_attack.c \
	$(E6276)/source/openborscript/collision_body.c \
	$(E6276)/source/openborscript/energy_status.c \
	$(E6276)/source/openborscript/entity.c \
	$(E6276)/source/openborscript/index.c \
	$(E6276)/source/openborscript/layer.c \
	$(E6276)/source/openborscript/level.c \
	$(E6276)/source/openborscript/math.c \
	$(E6276)/source/openborscript/string.c \
	$(E6276)/source/ramlib/ram.c \
	$(E6276)/source/randlib/rand32.c \
	$(E6276)/source/pnglib/pngdec.c \
	$(E6276)/source/pnglib/savepng.c \
	$(E6276)/source/stringptr.c \
	$(E6276)/source/utils.c \
	$(E6276)/source/stristr.c \
	$(E6276)/source/omath.c \
	$(E6276)/source/gamelib/commands.c \
	$(E6276)/source/openborscript/constant.c \
	$(E6276)/libretro/glue.c \
	$(E6276)/libretro/video.c \
	$(E6276)/libretro/control.c \
	$(E6276)/libretro/sblaster.c \
	$(E6276)/libretro/timer.c
