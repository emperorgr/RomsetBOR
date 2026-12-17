# OpenBOR v3.0 Build 4583 (DCurrent/openbor tag v4583, 2017-12-31), extra engine
E4583 := $(CORE_DIR)/engines/4583

ENGINE_4583_NAME  := v3.0 Build 4583
ENGINE_4583_FLAGS := -fno-common \
	-I$(E4583)/libretro \
	-I$(E4583) \
	-I$(E4583)/source \
	-I$(E4583)/source/adpcmlib \
	-I$(E4583)/source/gamelib \
	-I$(E4583)/source/preprocessorlib \
	-I$(E4583)/source/ramlib \
	-I$(E4583)/source/randlib \
	-I$(E4583)/source/scriptlib \
	-I$(E4583)/source/openborscript \
	-I$(E4583)/source/pnglib \
	-I$(E4583)/source/webmlib

ENGINE_4583_SOURCES := \
	$(E4583)/openbor.c \
	$(E4583)/openborscript.c \
	$(E4583)/source/adpcmlib/adpcm.c \
	$(E4583)/source/gamelib/draw.c \
	$(E4583)/source/gamelib/draw16.c \
	$(E4583)/source/gamelib/draw32.c \
	$(E4583)/source/gamelib/font.c \
	$(E4583)/source/gamelib/translation.c \
	$(E4583)/source/gamelib/anigif.c \
	$(E4583)/source/gamelib/bitmap.c \
	$(E4583)/source/gamelib/screen.c \
	$(E4583)/source/gamelib/screen16.c \
	$(E4583)/source/gamelib/screen32.c \
	$(E4583)/source/gamelib/loadimg.c \
	$(E4583)/source/gamelib/palette.c \
	$(E4583)/source/gamelib/packfile.c \
	$(E4583)/source/gamelib/filecache.c \
	$(E4583)/source/gamelib/pixelformat.c \
	$(E4583)/source/gamelib/soundmix.c \
	$(E4583)/source/gamelib/spriteq.c \
	$(E4583)/source/gamelib/sprite.c \
	$(E4583)/source/gamelib/spritex8p16.c \
	$(E4583)/source/gamelib/spritex8p32.c \
	$(E4583)/source/gamelib/models.c \
	$(E4583)/source/gamelib/transform.c \
	$(E4583)/source/scriptlib/StackedSymbolTable.c \
	$(E4583)/source/scriptlib/ScriptVariant.c \
	$(E4583)/source/scriptlib/SymbolTable.c \
	$(E4583)/source/scriptlib/Instruction.c \
	$(E4583)/source/scriptlib/Interpreter.c \
	$(E4583)/source/scriptlib/ImportCache.c \
	$(E4583)/source/scriptlib/ParserSet.c \
	$(E4583)/source/scriptlib/Parser.c \
	$(E4583)/source/scriptlib/Lexer.c \
	$(E4583)/source/scriptlib/Stack.c \
	$(E4583)/source/scriptlib/List.c \
	$(E4583)/source/preprocessorlib/pp_lexer.c \
	$(E4583)/source/preprocessorlib/pp_parser.c \
	$(E4583)/source/preprocessorlib/pp_expr.c \
	$(E4583)/source/openborscript/animation.c \
	$(E4583)/source/openborscript/collision_attack.c \
	$(E4583)/source/openborscript/collision_body.c \
	$(E4583)/source/openborscript/index.c \
	$(E4583)/source/openborscript/layer.c \
	$(E4583)/source/openborscript/level.c \
	$(E4583)/source/openborscript/math.c \
	$(E4583)/source/openborscript/string.c \
	$(E4583)/source/ramlib/ram.c \
	$(E4583)/source/randlib/rand32.c \
	$(E4583)/source/pnglib/pngdec.c \
	$(E4583)/source/pnglib/savepng.c \
	$(E4583)/source/stringptr.c \
	$(E4583)/source/utils.c \
	$(E4583)/source/stristr.c \
	$(E4583)/source/omath.c \
	$(E4583)/source/gamelib/commands.c \
	$(E4583)/source/openborscript/constant.c \
	$(E4583)/libretro/glue.c \
	$(E4583)/libretro/video.c \
	$(E4583)/libretro/control.c \
	$(E4583)/libretro/sblaster.c \
	$(E4583)/libretro/timer.c
