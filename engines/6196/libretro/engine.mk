# OpenBOR v3.0 Build 6196 (DCurrent/openbor tag v6196, 2018-06-03), extra engine
E6196 := $(CORE_DIR)/engines/6196

ENGINE_6196_NAME  := v3.0 Build 6196
ENGINE_6196_FLAGS := -fno-common \
	-I$(E6196)/libretro \
	-I$(E6196) \
	-I$(E6196)/source \
	-I$(E6196)/source/adpcmlib \
	-I$(E6196)/source/gamelib \
	-I$(E6196)/source/preprocessorlib \
	-I$(E6196)/source/ramlib \
	-I$(E6196)/source/randlib \
	-I$(E6196)/source/scriptlib \
	-I$(E6196)/source/openborscript \
	-I$(E6196)/source/pnglib \
	-I$(E6196)/source/webmlib

ENGINE_6196_SOURCES := \
	$(E6196)/openbor.c \
	$(E6196)/openborscript.c \
	$(E6196)/source/adpcmlib/adpcm.c \
	$(E6196)/source/gamelib/draw.c \
	$(E6196)/source/gamelib/draw16.c \
	$(E6196)/source/gamelib/draw32.c \
	$(E6196)/source/gamelib/font.c \
	$(E6196)/source/gamelib/translation.c \
	$(E6196)/source/gamelib/anigif.c \
	$(E6196)/source/gamelib/bitmap.c \
	$(E6196)/source/gamelib/screen.c \
	$(E6196)/source/gamelib/screen16.c \
	$(E6196)/source/gamelib/screen32.c \
	$(E6196)/source/gamelib/loadimg.c \
	$(E6196)/source/gamelib/palette.c \
	$(E6196)/source/gamelib/packfile.c \
	$(E6196)/source/gamelib/filecache.c \
	$(E6196)/source/gamelib/pixelformat.c \
	$(E6196)/source/gamelib/soundmix.c \
	$(E6196)/source/gamelib/spriteq.c \
	$(E6196)/source/gamelib/sprite.c \
	$(E6196)/source/gamelib/spritex8p16.c \
	$(E6196)/source/gamelib/spritex8p32.c \
	$(E6196)/source/gamelib/models.c \
	$(E6196)/source/gamelib/transform.c \
	$(E6196)/source/scriptlib/StackedSymbolTable.c \
	$(E6196)/source/scriptlib/ScriptVariant.c \
	$(E6196)/source/scriptlib/SymbolTable.c \
	$(E6196)/source/scriptlib/Instruction.c \
	$(E6196)/source/scriptlib/Interpreter.c \
	$(E6196)/source/scriptlib/ImportCache.c \
	$(E6196)/source/scriptlib/ParserSet.c \
	$(E6196)/source/scriptlib/Parser.c \
	$(E6196)/source/scriptlib/Lexer.c \
	$(E6196)/source/scriptlib/Stack.c \
	$(E6196)/source/scriptlib/List.c \
	$(E6196)/source/preprocessorlib/pp_lexer.c \
	$(E6196)/source/preprocessorlib/pp_parser.c \
	$(E6196)/source/preprocessorlib/pp_expr.c \
	$(E6196)/source/openborscript/animation.c \
	$(E6196)/source/openborscript/axis.c \
	$(E6196)/source/openborscript/binding.c \
	$(E6196)/source/openborscript/collision_attack.c \
	$(E6196)/source/openborscript/collision_body.c \
	$(E6196)/source/openborscript/energy_status.c \
	$(E6196)/source/openborscript/entity.c \
	$(E6196)/source/openborscript/index.c \
	$(E6196)/source/openborscript/layer.c \
	$(E6196)/source/openborscript/level.c \
	$(E6196)/source/openborscript/math.c \
	$(E6196)/source/openborscript/string.c \
	$(E6196)/source/ramlib/ram.c \
	$(E6196)/source/randlib/rand32.c \
	$(E6196)/source/pnglib/pngdec.c \
	$(E6196)/source/pnglib/savepng.c \
	$(E6196)/source/stringptr.c \
	$(E6196)/source/utils.c \
	$(E6196)/source/stristr.c \
	$(E6196)/source/omath.c \
	$(E6196)/source/gamelib/commands.c \
	$(E6196)/source/openborscript/constant.c \
	$(E6196)/libretro/glue.c \
	$(E6196)/libretro/video.c \
	$(E6196)/libretro/control.c \
	$(E6196)/libretro/sblaster.c \
	$(E6196)/libretro/timer.c
