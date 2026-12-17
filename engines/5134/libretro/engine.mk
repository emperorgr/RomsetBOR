# OpenBOR v3.0 Build 5134 (DCurrent/openbor tag v5134, 2018-05-06), extra engine
E5134 := $(CORE_DIR)/engines/5134

ENGINE_5134_NAME  := v3.0 Build 5134
ENGINE_5134_FLAGS := -fno-common \
	-I$(E5134)/libretro \
	-I$(E5134) \
	-I$(E5134)/source \
	-I$(E5134)/source/adpcmlib \
	-I$(E5134)/source/gamelib \
	-I$(E5134)/source/preprocessorlib \
	-I$(E5134)/source/ramlib \
	-I$(E5134)/source/randlib \
	-I$(E5134)/source/scriptlib \
	-I$(E5134)/source/openborscript \
	-I$(E5134)/source/pnglib \
	-I$(E5134)/source/webmlib

ENGINE_5134_SOURCES := \
	$(E5134)/openbor.c \
	$(E5134)/openborscript.c \
	$(E5134)/source/adpcmlib/adpcm.c \
	$(E5134)/source/gamelib/draw.c \
	$(E5134)/source/gamelib/draw16.c \
	$(E5134)/source/gamelib/draw32.c \
	$(E5134)/source/gamelib/font.c \
	$(E5134)/source/gamelib/translation.c \
	$(E5134)/source/gamelib/anigif.c \
	$(E5134)/source/gamelib/bitmap.c \
	$(E5134)/source/gamelib/screen.c \
	$(E5134)/source/gamelib/screen16.c \
	$(E5134)/source/gamelib/screen32.c \
	$(E5134)/source/gamelib/loadimg.c \
	$(E5134)/source/gamelib/palette.c \
	$(E5134)/source/gamelib/packfile.c \
	$(E5134)/source/gamelib/filecache.c \
	$(E5134)/source/gamelib/pixelformat.c \
	$(E5134)/source/gamelib/soundmix.c \
	$(E5134)/source/gamelib/spriteq.c \
	$(E5134)/source/gamelib/sprite.c \
	$(E5134)/source/gamelib/spritex8p16.c \
	$(E5134)/source/gamelib/spritex8p32.c \
	$(E5134)/source/gamelib/models.c \
	$(E5134)/source/gamelib/transform.c \
	$(E5134)/source/scriptlib/StackedSymbolTable.c \
	$(E5134)/source/scriptlib/ScriptVariant.c \
	$(E5134)/source/scriptlib/SymbolTable.c \
	$(E5134)/source/scriptlib/Instruction.c \
	$(E5134)/source/scriptlib/Interpreter.c \
	$(E5134)/source/scriptlib/ImportCache.c \
	$(E5134)/source/scriptlib/ParserSet.c \
	$(E5134)/source/scriptlib/Parser.c \
	$(E5134)/source/scriptlib/Lexer.c \
	$(E5134)/source/scriptlib/Stack.c \
	$(E5134)/source/scriptlib/List.c \
	$(E5134)/source/preprocessorlib/pp_lexer.c \
	$(E5134)/source/preprocessorlib/pp_parser.c \
	$(E5134)/source/preprocessorlib/pp_expr.c \
	$(E5134)/source/openborscript/animation.c \
	$(E5134)/source/openborscript/binding.c \
	$(E5134)/source/openborscript/collision_attack.c \
	$(E5134)/source/openborscript/collision_body.c \
	$(E5134)/source/openborscript/energy_status.c \
	$(E5134)/source/openborscript/entity.c \
	$(E5134)/source/openborscript/index.c \
	$(E5134)/source/openborscript/layer.c \
	$(E5134)/source/openborscript/level.c \
	$(E5134)/source/openborscript/math.c \
	$(E5134)/source/openborscript/string.c \
	$(E5134)/source/ramlib/ram.c \
	$(E5134)/source/randlib/rand32.c \
	$(E5134)/source/pnglib/pngdec.c \
	$(E5134)/source/pnglib/savepng.c \
	$(E5134)/source/stringptr.c \
	$(E5134)/source/utils.c \
	$(E5134)/source/stristr.c \
	$(E5134)/source/omath.c \
	$(E5134)/source/gamelib/commands.c \
	$(E5134)/source/openborscript/constant.c \
	$(E5134)/libretro/glue.c \
	$(E5134)/libretro/video.c \
	$(E5134)/libretro/control.c \
	$(E5134)/libretro/sblaster.c \
	$(E5134)/libretro/timer.c
