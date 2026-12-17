# OpenBOR v3.0 Build 6325 (DCurrent/openbor tag v6325, 2018-07-16), extra engine
E6325 := $(CORE_DIR)/engines/6325

ENGINE_6325_NAME  := v3.0 Build 6325
ENGINE_6325_FLAGS := -fno-common \
	-I$(E6325)/libretro \
	-I$(E6325) \
	-I$(E6325)/source \
	-I$(E6325)/source/adpcmlib \
	-I$(E6325)/source/gamelib \
	-I$(E6325)/source/preprocessorlib \
	-I$(E6325)/source/ramlib \
	-I$(E6325)/source/randlib \
	-I$(E6325)/source/scriptlib \
	-I$(E6325)/source/openborscript \
	-I$(E6325)/source/pnglib \
	-I$(E6325)/source/webmlib

ENGINE_6325_SOURCES := \
	$(E6325)/openbor.c \
	$(E6325)/openborscript.c \
	$(E6325)/source/adpcmlib/adpcm.c \
	$(E6325)/source/gamelib/draw.c \
	$(E6325)/source/gamelib/draw16.c \
	$(E6325)/source/gamelib/draw32.c \
	$(E6325)/source/gamelib/font.c \
	$(E6325)/source/gamelib/translation.c \
	$(E6325)/source/gamelib/anigif.c \
	$(E6325)/source/gamelib/bitmap.c \
	$(E6325)/source/gamelib/screen.c \
	$(E6325)/source/gamelib/screen16.c \
	$(E6325)/source/gamelib/screen32.c \
	$(E6325)/source/gamelib/loadimg.c \
	$(E6325)/source/gamelib/palette.c \
	$(E6325)/source/gamelib/packfile.c \
	$(E6325)/source/gamelib/filecache.c \
	$(E6325)/source/gamelib/pixelformat.c \
	$(E6325)/source/gamelib/soundmix.c \
	$(E6325)/source/gamelib/spriteq.c \
	$(E6325)/source/gamelib/sprite.c \
	$(E6325)/source/gamelib/spritex8p16.c \
	$(E6325)/source/gamelib/spritex8p32.c \
	$(E6325)/source/gamelib/models.c \
	$(E6325)/source/gamelib/transform.c \
	$(E6325)/source/scriptlib/StackedSymbolTable.c \
	$(E6325)/source/scriptlib/ScriptVariant.c \
	$(E6325)/source/scriptlib/SymbolTable.c \
	$(E6325)/source/scriptlib/Instruction.c \
	$(E6325)/source/scriptlib/Interpreter.c \
	$(E6325)/source/scriptlib/ImportCache.c \
	$(E6325)/source/scriptlib/ParserSet.c \
	$(E6325)/source/scriptlib/Parser.c \
	$(E6325)/source/scriptlib/Lexer.c \
	$(E6325)/source/scriptlib/Stack.c \
	$(E6325)/source/scriptlib/List.c \
	$(E6325)/source/preprocessorlib/pp_lexer.c \
	$(E6325)/source/preprocessorlib/pp_parser.c \
	$(E6325)/source/preprocessorlib/pp_expr.c \
	$(E6325)/source/openborscript/commands.c \
	$(E6325)/source/openborscript/animation.c \
	$(E6325)/source/openborscript/axis.c \
	$(E6325)/source/openborscript/binding.c \
	$(E6325)/source/openborscript/collision_attack.c \
	$(E6325)/source/openborscript/collision_body.c \
	$(E6325)/source/openborscript/constants.c \
	$(E6325)/source/openborscript/energy_status.c \
	$(E6325)/source/openborscript/entity.c \
	$(E6325)/source/openborscript/index.c \
	$(E6325)/source/openborscript/layer.c \
	$(E6325)/source/openborscript/level.c \
	$(E6325)/source/openborscript/math.c \
	$(E6325)/source/openborscript/string.c \
	$(E6325)/source/ramlib/ram.c \
	$(E6325)/source/randlib/rand32.c \
	$(E6325)/source/pnglib/pngdec.c \
	$(E6325)/source/pnglib/savepng.c \
	$(E6325)/source/stringptr.c \
	$(E6325)/source/utils.c \
	$(E6325)/source/stristr.c \
	$(E6325)/source/omath.c \
	$(E6325)/libretro/glue.c \
	$(E6325)/libretro/video.c \
	$(E6325)/libretro/control.c \
	$(E6325)/libretro/sblaster.c \
	$(E6325)/libretro/timer.c
