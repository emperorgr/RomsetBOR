# OpenBOR v3.0 Build 6271 (DCurrent/openbor tag v6271, 2018-07-08), extra engine
E6271 := $(CORE_DIR)/engines/6271

ENGINE_6271_NAME  := v3.0 Build 6271
ENGINE_6271_FLAGS := -fno-common \
	-I$(E6271)/libretro \
	-I$(E6271) \
	-I$(E6271)/source \
	-I$(E6271)/source/adpcmlib \
	-I$(E6271)/source/gamelib \
	-I$(E6271)/source/preprocessorlib \
	-I$(E6271)/source/ramlib \
	-I$(E6271)/source/randlib \
	-I$(E6271)/source/scriptlib \
	-I$(E6271)/source/openborscript \
	-I$(E6271)/source/pnglib \
	-I$(E6271)/source/webmlib

ENGINE_6271_SOURCES := \
	$(E6271)/openbor.c \
	$(E6271)/openborscript.c \
	$(E6271)/source/adpcmlib/adpcm.c \
	$(E6271)/source/gamelib/draw.c \
	$(E6271)/source/gamelib/draw16.c \
	$(E6271)/source/gamelib/draw32.c \
	$(E6271)/source/gamelib/font.c \
	$(E6271)/source/gamelib/translation.c \
	$(E6271)/source/gamelib/anigif.c \
	$(E6271)/source/gamelib/bitmap.c \
	$(E6271)/source/gamelib/screen.c \
	$(E6271)/source/gamelib/screen16.c \
	$(E6271)/source/gamelib/screen32.c \
	$(E6271)/source/gamelib/loadimg.c \
	$(E6271)/source/gamelib/palette.c \
	$(E6271)/source/gamelib/packfile.c \
	$(E6271)/source/gamelib/filecache.c \
	$(E6271)/source/gamelib/pixelformat.c \
	$(E6271)/source/gamelib/soundmix.c \
	$(E6271)/source/gamelib/spriteq.c \
	$(E6271)/source/gamelib/sprite.c \
	$(E6271)/source/gamelib/spritex8p16.c \
	$(E6271)/source/gamelib/spritex8p32.c \
	$(E6271)/source/gamelib/models.c \
	$(E6271)/source/gamelib/transform.c \
	$(E6271)/source/scriptlib/StackedSymbolTable.c \
	$(E6271)/source/scriptlib/ScriptVariant.c \
	$(E6271)/source/scriptlib/SymbolTable.c \
	$(E6271)/source/scriptlib/Instruction.c \
	$(E6271)/source/scriptlib/Interpreter.c \
	$(E6271)/source/scriptlib/ImportCache.c \
	$(E6271)/source/scriptlib/ParserSet.c \
	$(E6271)/source/scriptlib/Parser.c \
	$(E6271)/source/scriptlib/Lexer.c \
	$(E6271)/source/scriptlib/Stack.c \
	$(E6271)/source/scriptlib/List.c \
	$(E6271)/source/preprocessorlib/pp_lexer.c \
	$(E6271)/source/preprocessorlib/pp_parser.c \
	$(E6271)/source/preprocessorlib/pp_expr.c \
	$(E6271)/source/openborscript/animation.c \
	$(E6271)/source/openborscript/axis.c \
	$(E6271)/source/openborscript/binding.c \
	$(E6271)/source/openborscript/collision_attack.c \
	$(E6271)/source/openborscript/collision_body.c \
	$(E6271)/source/openborscript/energy_status.c \
	$(E6271)/source/openborscript/entity.c \
	$(E6271)/source/openborscript/index.c \
	$(E6271)/source/openborscript/layer.c \
	$(E6271)/source/openborscript/level.c \
	$(E6271)/source/openborscript/math.c \
	$(E6271)/source/openborscript/string.c \
	$(E6271)/source/ramlib/ram.c \
	$(E6271)/source/randlib/rand32.c \
	$(E6271)/source/pnglib/pngdec.c \
	$(E6271)/source/pnglib/savepng.c \
	$(E6271)/source/stringptr.c \
	$(E6271)/source/utils.c \
	$(E6271)/source/stristr.c \
	$(E6271)/source/omath.c \
	$(E6271)/source/gamelib/commands.c \
	$(E6271)/source/openborscript/constant.c \
	$(E6271)/libretro/glue.c \
	$(E6271)/libretro/video.c \
	$(E6271)/libretro/control.c \
	$(E6271)/libretro/sblaster.c \
	$(E6271)/libretro/timer.c
