# OpenBOR v3.0 Build 6315 (DCurrent/openbor tag v6315, 2018-07-15), extra engine
E6315 := $(CORE_DIR)/engines/6315

ENGINE_6315_NAME  := v3.0 Build 6315
ENGINE_6315_FLAGS := -fno-common \
	-I$(E6315)/libretro \
	-I$(E6315) \
	-I$(E6315)/source \
	-I$(E6315)/source/adpcmlib \
	-I$(E6315)/source/gamelib \
	-I$(E6315)/source/preprocessorlib \
	-I$(E6315)/source/ramlib \
	-I$(E6315)/source/randlib \
	-I$(E6315)/source/scriptlib \
	-I$(E6315)/source/openborscript \
	-I$(E6315)/source/pnglib \
	-I$(E6315)/source/webmlib

ENGINE_6315_SOURCES := \
	$(E6315)/openbor.c \
	$(E6315)/openborscript.c \
	$(E6315)/source/adpcmlib/adpcm.c \
	$(E6315)/source/gamelib/draw.c \
	$(E6315)/source/gamelib/draw16.c \
	$(E6315)/source/gamelib/draw32.c \
	$(E6315)/source/gamelib/font.c \
	$(E6315)/source/gamelib/translation.c \
	$(E6315)/source/gamelib/anigif.c \
	$(E6315)/source/gamelib/bitmap.c \
	$(E6315)/source/gamelib/screen.c \
	$(E6315)/source/gamelib/screen16.c \
	$(E6315)/source/gamelib/screen32.c \
	$(E6315)/source/gamelib/loadimg.c \
	$(E6315)/source/gamelib/palette.c \
	$(E6315)/source/gamelib/packfile.c \
	$(E6315)/source/gamelib/filecache.c \
	$(E6315)/source/gamelib/pixelformat.c \
	$(E6315)/source/gamelib/soundmix.c \
	$(E6315)/source/gamelib/spriteq.c \
	$(E6315)/source/gamelib/sprite.c \
	$(E6315)/source/gamelib/spritex8p16.c \
	$(E6315)/source/gamelib/spritex8p32.c \
	$(E6315)/source/gamelib/models.c \
	$(E6315)/source/gamelib/transform.c \
	$(E6315)/source/scriptlib/StackedSymbolTable.c \
	$(E6315)/source/scriptlib/ScriptVariant.c \
	$(E6315)/source/scriptlib/SymbolTable.c \
	$(E6315)/source/scriptlib/Instruction.c \
	$(E6315)/source/scriptlib/Interpreter.c \
	$(E6315)/source/scriptlib/ImportCache.c \
	$(E6315)/source/scriptlib/ParserSet.c \
	$(E6315)/source/scriptlib/Parser.c \
	$(E6315)/source/scriptlib/Lexer.c \
	$(E6315)/source/scriptlib/Stack.c \
	$(E6315)/source/scriptlib/List.c \
	$(E6315)/source/preprocessorlib/pp_lexer.c \
	$(E6315)/source/preprocessorlib/pp_parser.c \
	$(E6315)/source/preprocessorlib/pp_expr.c \
	$(E6315)/source/openborscript/commands.c \
	$(E6315)/source/openborscript/animation.c \
	$(E6315)/source/openborscript/axis.c \
	$(E6315)/source/openborscript/binding.c \
	$(E6315)/source/openborscript/collision_attack.c \
	$(E6315)/source/openborscript/collision_body.c \
	$(E6315)/source/openborscript/constants.c \
	$(E6315)/source/openborscript/energy_status.c \
	$(E6315)/source/openborscript/entity.c \
	$(E6315)/source/openborscript/index.c \
	$(E6315)/source/openborscript/layer.c \
	$(E6315)/source/openborscript/level.c \
	$(E6315)/source/openborscript/math.c \
	$(E6315)/source/openborscript/string.c \
	$(E6315)/source/ramlib/ram.c \
	$(E6315)/source/randlib/rand32.c \
	$(E6315)/source/pnglib/pngdec.c \
	$(E6315)/source/pnglib/savepng.c \
	$(E6315)/source/stringptr.c \
	$(E6315)/source/utils.c \
	$(E6315)/source/stristr.c \
	$(E6315)/source/omath.c \
	$(E6315)/libretro/glue.c \
	$(E6315)/libretro/video.c \
	$(E6315)/libretro/control.c \
	$(E6315)/libretro/sblaster.c \
	$(E6315)/libretro/timer.c
