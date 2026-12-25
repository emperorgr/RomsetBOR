# OpenBOR v3.0 Build 6330 (DCurrent/openbor tag v6330, 2018-07-19), extra engine
E6330 := $(CORE_DIR)/engines/6330

ENGINE_6330_NAME  := v3.0 Build 6330
ENGINE_6330_FLAGS := -fno-common -DFB_STATE_PACKFILE_FIXUP \
	-I$(E6330)/libretro \
	-I$(E6330) \
	-I$(E6330)/source \
	-I$(E6330)/source/adpcmlib \
	-I$(E6330)/source/gamelib \
	-I$(E6330)/source/preprocessorlib \
	-I$(E6330)/source/ramlib \
	-I$(E6330)/source/randlib \
	-I$(E6330)/source/scriptlib \
	-I$(E6330)/source/openborscript \
	-I$(E6330)/source/pnglib \
	-I$(E6330)/source/webmlib

ENGINE_6330_SOURCES := \
	$(E6330)/openbor.c \
	$(E6330)/openborscript.c \
	$(E6330)/source/adpcmlib/adpcm.c \
	$(E6330)/source/gamelib/draw.c \
	$(E6330)/source/gamelib/draw16.c \
	$(E6330)/source/gamelib/draw32.c \
	$(E6330)/source/gamelib/font.c \
	$(E6330)/source/gamelib/translation.c \
	$(E6330)/source/gamelib/anigif.c \
	$(E6330)/source/gamelib/bitmap.c \
	$(E6330)/source/gamelib/screen.c \
	$(E6330)/source/gamelib/screen16.c \
	$(E6330)/source/gamelib/screen32.c \
	$(E6330)/source/gamelib/loadimg.c \
	$(E6330)/source/gamelib/palette.c \
	$(E6330)/source/gamelib/packfile.c \
	$(E6330)/source/gamelib/filecache.c \
	$(E6330)/source/gamelib/pixelformat.c \
	$(E6330)/source/gamelib/soundmix.c \
	$(E6330)/source/gamelib/spriteq.c \
	$(E6330)/source/gamelib/sprite.c \
	$(E6330)/source/gamelib/spritex8p16.c \
	$(E6330)/source/gamelib/spritex8p32.c \
	$(E6330)/source/gamelib/models.c \
	$(E6330)/source/gamelib/transform.c \
	$(E6330)/source/scriptlib/StackedSymbolTable.c \
	$(E6330)/source/scriptlib/ScriptVariant.c \
	$(E6330)/source/scriptlib/SymbolTable.c \
	$(E6330)/source/scriptlib/Instruction.c \
	$(E6330)/source/scriptlib/Interpreter.c \
	$(E6330)/source/scriptlib/ImportCache.c \
	$(E6330)/source/scriptlib/ParserSet.c \
	$(E6330)/source/scriptlib/Parser.c \
	$(E6330)/source/scriptlib/Lexer.c \
	$(E6330)/source/scriptlib/Stack.c \
	$(E6330)/source/scriptlib/List.c \
	$(E6330)/source/preprocessorlib/pp_lexer.c \
	$(E6330)/source/preprocessorlib/pp_parser.c \
	$(E6330)/source/preprocessorlib/pp_expr.c \
	$(E6330)/source/openborscript/commands.c \
	$(E6330)/source/openborscript/animation.c \
	$(E6330)/source/openborscript/axis.c \
	$(E6330)/source/openborscript/binding.c \
	$(E6330)/source/openborscript/collision_attack.c \
	$(E6330)/source/openborscript/collision_body.c \
	$(E6330)/source/openborscript/constants.c \
	$(E6330)/source/openborscript/energy_status.c \
	$(E6330)/source/openborscript/entity.c \
	$(E6330)/source/openborscript/index.c \
	$(E6330)/source/openborscript/layer.c \
	$(E6330)/source/openborscript/level.c \
	$(E6330)/source/openborscript/math.c \
	$(E6330)/source/openborscript/string.c \
	$(E6330)/source/ramlib/ram.c \
	$(E6330)/source/randlib/rand32.c \
	$(E6330)/source/pnglib/pngdec.c \
	$(E6330)/source/pnglib/savepng.c \
	$(E6330)/source/stringptr.c \
	$(E6330)/source/utils.c \
	$(E6330)/source/stristr.c \
	$(E6330)/source/omath.c \
	$(E6330)/libretro/glue.c \
	$(E6330)/libretro/video.c \
	$(E6330)/libretro/control.c \
	$(E6330)/libretro/sblaster.c \
	$(E6330)/libretro/timer.c

# 6330_lns: the LNS team's fork of build 6330 (gonzalomvp/openbor, branch
# v6330-fflns) with the same libretro layer. Listed to players as "6330-LNS".
E6330L := $(CORE_DIR)/engines/6330_lns
ENGINE_6330_lns_NAME    := v3.0 Build 6330 LNS
ENGINE_6330_lns_FLAGS   := $(subst $(E6330),$(E6330L),$(ENGINE_6330_FLAGS)) -DFB_LNS '-DOB_ENGINE_ID_STR="6330-LNS"'
ENGINE_6330_lns_SOURCES := $(subst $(E6330),$(E6330L),$(ENGINE_6330_SOURCES))
