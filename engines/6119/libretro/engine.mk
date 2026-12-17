# OpenBOR v3.0 Build 6119 (DCurrent/openbor tag v6119, 2018-05-13), extra engine
E6119 := $(CORE_DIR)/engines/6119

ENGINE_6119_NAME  := v3.0 Build 6119
ENGINE_6119_FLAGS := -fno-common \
	-I$(E6119)/libretro \
	-I$(E6119) \
	-I$(E6119)/source \
	-I$(E6119)/source/adpcmlib \
	-I$(E6119)/source/gamelib \
	-I$(E6119)/source/preprocessorlib \
	-I$(E6119)/source/ramlib \
	-I$(E6119)/source/randlib \
	-I$(E6119)/source/scriptlib \
	-I$(E6119)/source/openborscript \
	-I$(E6119)/source/pnglib \
	-I$(E6119)/source/webmlib

ENGINE_6119_SOURCES := \
	$(E6119)/openbor.c \
	$(E6119)/openborscript.c \
	$(E6119)/source/adpcmlib/adpcm.c \
	$(E6119)/source/gamelib/draw.c \
	$(E6119)/source/gamelib/draw16.c \
	$(E6119)/source/gamelib/draw32.c \
	$(E6119)/source/gamelib/font.c \
	$(E6119)/source/gamelib/translation.c \
	$(E6119)/source/gamelib/anigif.c \
	$(E6119)/source/gamelib/bitmap.c \
	$(E6119)/source/gamelib/screen.c \
	$(E6119)/source/gamelib/screen16.c \
	$(E6119)/source/gamelib/screen32.c \
	$(E6119)/source/gamelib/loadimg.c \
	$(E6119)/source/gamelib/palette.c \
	$(E6119)/source/gamelib/packfile.c \
	$(E6119)/source/gamelib/filecache.c \
	$(E6119)/source/gamelib/pixelformat.c \
	$(E6119)/source/gamelib/soundmix.c \
	$(E6119)/source/gamelib/spriteq.c \
	$(E6119)/source/gamelib/sprite.c \
	$(E6119)/source/gamelib/spritex8p16.c \
	$(E6119)/source/gamelib/spritex8p32.c \
	$(E6119)/source/gamelib/models.c \
	$(E6119)/source/gamelib/transform.c \
	$(E6119)/source/scriptlib/StackedSymbolTable.c \
	$(E6119)/source/scriptlib/ScriptVariant.c \
	$(E6119)/source/scriptlib/SymbolTable.c \
	$(E6119)/source/scriptlib/Instruction.c \
	$(E6119)/source/scriptlib/Interpreter.c \
	$(E6119)/source/scriptlib/ImportCache.c \
	$(E6119)/source/scriptlib/ParserSet.c \
	$(E6119)/source/scriptlib/Parser.c \
	$(E6119)/source/scriptlib/Lexer.c \
	$(E6119)/source/scriptlib/Stack.c \
	$(E6119)/source/scriptlib/List.c \
	$(E6119)/source/preprocessorlib/pp_lexer.c \
	$(E6119)/source/preprocessorlib/pp_parser.c \
	$(E6119)/source/preprocessorlib/pp_expr.c \
	$(E6119)/source/openborscript/animation.c \
	$(E6119)/source/openborscript/binding.c \
	$(E6119)/source/openborscript/collision_attack.c \
	$(E6119)/source/openborscript/collision_body.c \
	$(E6119)/source/openborscript/energy_status.c \
	$(E6119)/source/openborscript/entity.c \
	$(E6119)/source/openborscript/index.c \
	$(E6119)/source/openborscript/layer.c \
	$(E6119)/source/openborscript/level.c \
	$(E6119)/source/openborscript/math.c \
	$(E6119)/source/openborscript/string.c \
	$(E6119)/source/ramlib/ram.c \
	$(E6119)/source/randlib/rand32.c \
	$(E6119)/source/pnglib/pngdec.c \
	$(E6119)/source/pnglib/savepng.c \
	$(E6119)/source/stringptr.c \
	$(E6119)/source/utils.c \
	$(E6119)/source/stristr.c \
	$(E6119)/source/omath.c \
	$(E6119)/source/gamelib/commands.c \
	$(E6119)/source/openborscript/constant.c \
	$(E6119)/libretro/glue.c \
	$(E6119)/libretro/video.c \
	$(E6119)/libretro/control.c \
	$(E6119)/libretro/sblaster.c \
	$(E6119)/libretro/timer.c
