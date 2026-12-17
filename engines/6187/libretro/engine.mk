# OpenBOR v3.0 Build 6187 (DCurrent/openbor tag v6187, 2018-05-31), extra engine
E6187 := $(CORE_DIR)/engines/6187

ENGINE_6187_NAME  := v3.0 Build 6187
ENGINE_6187_FLAGS := -fno-common \
	-I$(E6187)/libretro \
	-I$(E6187) \
	-I$(E6187)/source \
	-I$(E6187)/source/adpcmlib \
	-I$(E6187)/source/gamelib \
	-I$(E6187)/source/preprocessorlib \
	-I$(E6187)/source/ramlib \
	-I$(E6187)/source/randlib \
	-I$(E6187)/source/scriptlib \
	-I$(E6187)/source/openborscript \
	-I$(E6187)/source/pnglib \
	-I$(E6187)/source/webmlib

ENGINE_6187_SOURCES := \
	$(E6187)/openbor.c \
	$(E6187)/openborscript.c \
	$(E6187)/source/adpcmlib/adpcm.c \
	$(E6187)/source/gamelib/draw.c \
	$(E6187)/source/gamelib/draw16.c \
	$(E6187)/source/gamelib/draw32.c \
	$(E6187)/source/gamelib/font.c \
	$(E6187)/source/gamelib/translation.c \
	$(E6187)/source/gamelib/anigif.c \
	$(E6187)/source/gamelib/bitmap.c \
	$(E6187)/source/gamelib/screen.c \
	$(E6187)/source/gamelib/screen16.c \
	$(E6187)/source/gamelib/screen32.c \
	$(E6187)/source/gamelib/loadimg.c \
	$(E6187)/source/gamelib/palette.c \
	$(E6187)/source/gamelib/packfile.c \
	$(E6187)/source/gamelib/filecache.c \
	$(E6187)/source/gamelib/pixelformat.c \
	$(E6187)/source/gamelib/soundmix.c \
	$(E6187)/source/gamelib/spriteq.c \
	$(E6187)/source/gamelib/sprite.c \
	$(E6187)/source/gamelib/spritex8p16.c \
	$(E6187)/source/gamelib/spritex8p32.c \
	$(E6187)/source/gamelib/models.c \
	$(E6187)/source/gamelib/transform.c \
	$(E6187)/source/scriptlib/StackedSymbolTable.c \
	$(E6187)/source/scriptlib/ScriptVariant.c \
	$(E6187)/source/scriptlib/SymbolTable.c \
	$(E6187)/source/scriptlib/Instruction.c \
	$(E6187)/source/scriptlib/Interpreter.c \
	$(E6187)/source/scriptlib/ImportCache.c \
	$(E6187)/source/scriptlib/ParserSet.c \
	$(E6187)/source/scriptlib/Parser.c \
	$(E6187)/source/scriptlib/Lexer.c \
	$(E6187)/source/scriptlib/Stack.c \
	$(E6187)/source/scriptlib/List.c \
	$(E6187)/source/preprocessorlib/pp_lexer.c \
	$(E6187)/source/preprocessorlib/pp_parser.c \
	$(E6187)/source/preprocessorlib/pp_expr.c \
	$(E6187)/source/openborscript/animation.c \
	$(E6187)/source/openborscript/axis.c \
	$(E6187)/source/openborscript/binding.c \
	$(E6187)/source/openborscript/collision_attack.c \
	$(E6187)/source/openborscript/collision_body.c \
	$(E6187)/source/openborscript/energy_status.c \
	$(E6187)/source/openborscript/entity.c \
	$(E6187)/source/openborscript/index.c \
	$(E6187)/source/openborscript/layer.c \
	$(E6187)/source/openborscript/level.c \
	$(E6187)/source/openborscript/math.c \
	$(E6187)/source/openborscript/string.c \
	$(E6187)/source/ramlib/ram.c \
	$(E6187)/source/randlib/rand32.c \
	$(E6187)/source/pnglib/pngdec.c \
	$(E6187)/source/pnglib/savepng.c \
	$(E6187)/source/stringptr.c \
	$(E6187)/source/utils.c \
	$(E6187)/source/stristr.c \
	$(E6187)/source/omath.c \
	$(E6187)/source/gamelib/commands.c \
	$(E6187)/source/openborscript/constant.c \
	$(E6187)/libretro/glue.c \
	$(E6187)/libretro/video.c \
	$(E6187)/libretro/control.c \
	$(E6187)/libretro/sblaster.c \
	$(E6187)/libretro/timer.c
