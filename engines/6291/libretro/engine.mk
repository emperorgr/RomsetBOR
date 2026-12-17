# OpenBOR v3.0 Build 6291 (DCurrent/openbor tag v6291, 2018-07-11), extra engine
E6291 := $(CORE_DIR)/engines/6291

ENGINE_6291_NAME  := v3.0 Build 6291
ENGINE_6291_FLAGS := -fno-common \
	-I$(E6291)/libretro \
	-I$(E6291) \
	-I$(E6291)/source \
	-I$(E6291)/source/adpcmlib \
	-I$(E6291)/source/gamelib \
	-I$(E6291)/source/preprocessorlib \
	-I$(E6291)/source/ramlib \
	-I$(E6291)/source/randlib \
	-I$(E6291)/source/scriptlib \
	-I$(E6291)/source/openborscript \
	-I$(E6291)/source/pnglib \
	-I$(E6291)/source/webmlib

ENGINE_6291_SOURCES := \
	$(E6291)/openbor.c \
	$(E6291)/openborscript.c \
	$(E6291)/source/adpcmlib/adpcm.c \
	$(E6291)/source/gamelib/draw.c \
	$(E6291)/source/gamelib/draw16.c \
	$(E6291)/source/gamelib/draw32.c \
	$(E6291)/source/gamelib/font.c \
	$(E6291)/source/gamelib/translation.c \
	$(E6291)/source/gamelib/anigif.c \
	$(E6291)/source/gamelib/bitmap.c \
	$(E6291)/source/gamelib/screen.c \
	$(E6291)/source/gamelib/screen16.c \
	$(E6291)/source/gamelib/screen32.c \
	$(E6291)/source/gamelib/loadimg.c \
	$(E6291)/source/gamelib/palette.c \
	$(E6291)/source/gamelib/packfile.c \
	$(E6291)/source/gamelib/filecache.c \
	$(E6291)/source/gamelib/pixelformat.c \
	$(E6291)/source/gamelib/soundmix.c \
	$(E6291)/source/gamelib/spriteq.c \
	$(E6291)/source/gamelib/sprite.c \
	$(E6291)/source/gamelib/spritex8p16.c \
	$(E6291)/source/gamelib/spritex8p32.c \
	$(E6291)/source/gamelib/models.c \
	$(E6291)/source/gamelib/transform.c \
	$(E6291)/source/scriptlib/StackedSymbolTable.c \
	$(E6291)/source/scriptlib/ScriptVariant.c \
	$(E6291)/source/scriptlib/SymbolTable.c \
	$(E6291)/source/scriptlib/Instruction.c \
	$(E6291)/source/scriptlib/Interpreter.c \
	$(E6291)/source/scriptlib/ImportCache.c \
	$(E6291)/source/scriptlib/ParserSet.c \
	$(E6291)/source/scriptlib/Parser.c \
	$(E6291)/source/scriptlib/Lexer.c \
	$(E6291)/source/scriptlib/Stack.c \
	$(E6291)/source/scriptlib/List.c \
	$(E6291)/source/preprocessorlib/pp_lexer.c \
	$(E6291)/source/preprocessorlib/pp_parser.c \
	$(E6291)/source/preprocessorlib/pp_expr.c \
	$(E6291)/source/openborscript/commands.c \
	$(E6291)/source/openborscript/animation.c \
	$(E6291)/source/openborscript/axis.c \
	$(E6291)/source/openborscript/binding.c \
	$(E6291)/source/openborscript/collision_attack.c \
	$(E6291)/source/openborscript/collision_body.c \
	$(E6291)/source/openborscript/energy_status.c \
	$(E6291)/source/openborscript/entity.c \
	$(E6291)/source/openborscript/index.c \
	$(E6291)/source/openborscript/layer.c \
	$(E6291)/source/openborscript/level.c \
	$(E6291)/source/openborscript/math.c \
	$(E6291)/source/openborscript/string.c \
	$(E6291)/source/ramlib/ram.c \
	$(E6291)/source/randlib/rand32.c \
	$(E6291)/source/pnglib/pngdec.c \
	$(E6291)/source/pnglib/savepng.c \
	$(E6291)/source/stringptr.c \
	$(E6291)/source/utils.c \
	$(E6291)/source/stristr.c \
	$(E6291)/source/omath.c \
	$(E6291)/source/openborscript/constant.c \
	$(E6291)/libretro/glue.c \
	$(E6291)/libretro/video.c \
	$(E6291)/libretro/control.c \
	$(E6291)/libretro/sblaster.c \
	$(E6291)/libretro/timer.c
