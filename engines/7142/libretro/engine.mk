# OpenBOR v4.0 Build 7142 (DCurrent/openbor tag v7142, 2019-12-08), extra engine
E7142 := $(CORE_DIR)/engines/7142

ENGINE_7142_NAME  := v4.0 Build 7142
ENGINE_7142_FLAGS := -fno-common \
	-I$(E7142)/libretro \
	-I$(E7142) \
	-I$(E7142)/source \
	-I$(E7142)/source/adpcmlib \
	-I$(E7142)/source/gamelib \
	-I$(E7142)/source/preprocessorlib \
	-I$(E7142)/source/ramlib \
	-I$(E7142)/source/randlib \
	-I$(E7142)/source/scriptlib \
	-I$(E7142)/source/openborscript \
	-I$(E7142)/source/pnglib \
	-I$(E7142)/source/webmlib

ENGINE_7142_SOURCES := \
	$(E7142)/openbor.c \
	$(E7142)/openborscript.c \
	$(E7142)/source/adpcmlib/adpcm.c \
	$(E7142)/source/gamelib/anigif.c \
	$(E7142)/source/gamelib/bitmap.c \
	$(E7142)/source/gamelib/draw.c \
	$(E7142)/source/gamelib/draw16.c \
	$(E7142)/source/gamelib/draw32.c \
	$(E7142)/source/gamelib/filecache.c \
	$(E7142)/source/gamelib/font.c \
	$(E7142)/source/gamelib/loadimg.c \
	$(E7142)/source/gamelib/models.c \
	$(E7142)/source/gamelib/packfile.c \
	$(E7142)/source/gamelib/palette.c \
	$(E7142)/source/gamelib/pixelformat.c \
	$(E7142)/source/gamelib/screen.c \
	$(E7142)/source/gamelib/screen16.c \
	$(E7142)/source/gamelib/screen32.c \
	$(E7142)/source/gamelib/soundmix.c \
	$(E7142)/source/gamelib/sprite.c \
	$(E7142)/source/gamelib/spriteq.c \
	$(E7142)/source/gamelib/spritex8p16.c \
	$(E7142)/source/gamelib/spritex8p32.c \
	$(E7142)/source/gamelib/transform.c \
	$(E7142)/source/gamelib/translation.c \
	$(E7142)/source/omath.c \
	$(E7142)/source/openborscript/animation.c \
	$(E7142)/source/openborscript/axis.c \
	$(E7142)/source/openborscript/binding.c \
	$(E7142)/source/openborscript/collision_attack.c \
	$(E7142)/source/openborscript/collision_body.c \
	$(E7142)/source/openborscript/collision_entity.c \
	$(E7142)/source/openborscript/commands.c \
	$(E7142)/source/openborscript/constants.c \
	$(E7142)/source/openborscript/drawmethod.c \
	$(E7142)/source/openborscript/entity.c \
	$(E7142)/source/openborscript/index.c \
	$(E7142)/source/openborscript/layer.c \
	$(E7142)/source/openborscript/level.c \
	$(E7142)/source/openborscript/math.c \
	$(E7142)/source/openborscript/recursive_damage.c \
	$(E7142)/source/openborscript/string.c \
	$(E7142)/source/pnglib/pngdec.c \
	$(E7142)/source/pnglib/savepng.c \
	$(E7142)/source/preprocessorlib/pp_expr.c \
	$(E7142)/source/preprocessorlib/pp_lexer.c \
	$(E7142)/source/preprocessorlib/pp_parser.c \
	$(E7142)/source/ramlib/ram.c \
	$(E7142)/source/randlib/rand32.c \
	$(E7142)/source/scriptlib/ImportCache.c \
	$(E7142)/source/scriptlib/Instruction.c \
	$(E7142)/source/scriptlib/Interpreter.c \
	$(E7142)/source/scriptlib/Lexer.c \
	$(E7142)/source/scriptlib/List.c \
	$(E7142)/source/scriptlib/Parser.c \
	$(E7142)/source/scriptlib/ParserSet.c \
	$(E7142)/source/scriptlib/ScriptVariant.c \
	$(E7142)/source/scriptlib/Stack.c \
	$(E7142)/source/scriptlib/StackedSymbolTable.c \
	$(E7142)/source/scriptlib/SymbolTable.c \
	$(E7142)/source/stringptr.c \
	$(E7142)/source/stristr.c \
	$(E7142)/source/utils.c \
	$(E7142)/libretro/glue.c \
	$(E7142)/libretro/video.c \
	$(E7142)/libretro/control.c \
	$(E7142)/libretro/sblaster.c \
	$(E7142)/libretro/timer.c
