# OpenBOR v4.0 Build 7530 (DCurrent/openbor tag v7530, 2023-12-31), extra engine
E7530 := $(CORE_DIR)/engines/7530

ENGINE_7530_NAME  := v4.0 Build 7530
ENGINE_7530_FLAGS := -fno-common \
	-I$(E7530)/libretro \
	-I$(E7530) \
	-I$(E7530)/source \
	-I$(E7530)/source/adpcmlib \
	-I$(E7530)/source/gamelib \
	-I$(E7530)/source/preprocessorlib \
	-I$(E7530)/source/ramlib \
	-I$(E7530)/source/randlib \
	-I$(E7530)/source/scriptlib \
	-I$(E7530)/source/openborscript \
	-I$(E7530)/source/pnglib \
	-I$(E7530)/source/webmlib

ENGINE_7530_SOURCES := \
	$(E7530)/openbor.c \
	$(E7530)/openborscript.c \
	$(E7530)/source/adpcmlib/adpcm.c \
	$(E7530)/source/gamelib/anigif.c \
	$(E7530)/source/gamelib/bitmap.c \
	$(E7530)/source/gamelib/draw.c \
	$(E7530)/source/gamelib/draw16.c \
	$(E7530)/source/gamelib/draw32.c \
	$(E7530)/source/gamelib/filecache.c \
	$(E7530)/source/gamelib/font.c \
	$(E7530)/source/gamelib/loadimg.c \
	$(E7530)/source/gamelib/models.c \
	$(E7530)/source/gamelib/packfile.c \
	$(E7530)/source/gamelib/palette.c \
	$(E7530)/source/gamelib/pixelformat.c \
	$(E7530)/source/gamelib/screen.c \
	$(E7530)/source/gamelib/screen16.c \
	$(E7530)/source/gamelib/screen32.c \
	$(E7530)/source/gamelib/soundmix.c \
	$(E7530)/source/gamelib/sprite.c \
	$(E7530)/source/gamelib/spriteq.c \
	$(E7530)/source/gamelib/spritex8p16.c \
	$(E7530)/source/gamelib/spritex8p32.c \
	$(E7530)/source/gamelib/transform.c \
	$(E7530)/source/gamelib/translation.c \
	$(E7530)/source/omath.c \
	$(E7530)/source/openborscript/animation.c \
	$(E7530)/source/openborscript/axis.c \
	$(E7530)/source/openborscript/binding.c \
	$(E7530)/source/openborscript/collision_attack.c \
	$(E7530)/source/openborscript/collision_body.c \
	$(E7530)/source/openborscript/collision_entity.c \
	$(E7530)/source/openborscript/colorset.c \
	$(E7530)/source/openborscript/commands.c \
	$(E7530)/source/openborscript/common_property.c \
	$(E7530)/source/openborscript/constants.c \
	$(E7530)/source/openborscript/drawmethod.c \
	$(E7530)/source/openborscript/entity.c \
	$(E7530)/source/openborscript/faction.c \
	$(E7530)/source/openborscript/global_config.c \
	$(E7530)/source/openborscript/icon.c \
	$(E7530)/source/openborscript/index.c \
	$(E7530)/source/openborscript/layer.c \
	$(E7530)/source/openborscript/level.c \
	$(E7530)/source/openborscript/math.c \
	$(E7530)/source/openborscript/model.c \
	$(E7530)/source/openborscript/recursive_damage.c \
	$(E7530)/source/openborscript/spawn_hud.c \
	$(E7530)/source/openborscript/status_dial.c \
	$(E7530)/source/openborscript/string.c \
	$(E7530)/source/pnglib/pngdec.c \
	$(E7530)/source/pnglib/savepng.c \
	$(E7530)/source/preprocessorlib/pp_expr.c \
	$(E7530)/source/preprocessorlib/pp_lexer.c \
	$(E7530)/source/preprocessorlib/pp_parser.c \
	$(E7530)/source/ramlib/ram.c \
	$(E7530)/source/randlib/rand32.c \
	$(E7530)/source/scriptlib/ImportCache.c \
	$(E7530)/source/scriptlib/Instruction.c \
	$(E7530)/source/scriptlib/Interpreter.c \
	$(E7530)/source/scriptlib/Lexer.c \
	$(E7530)/source/scriptlib/List.c \
	$(E7530)/source/scriptlib/Parser.c \
	$(E7530)/source/scriptlib/ParserSet.c \
	$(E7530)/source/scriptlib/ScriptVariant.c \
	$(E7530)/source/scriptlib/Stack.c \
	$(E7530)/source/scriptlib/StackedSymbolTable.c \
	$(E7530)/source/scriptlib/SymbolTable.c \
	$(E7530)/source/stringptr.c \
	$(E7530)/source/stristr.c \
	$(E7530)/source/utils.c \
	$(E7530)/libretro/glue.c \
	$(E7530)/libretro/video.c \
	$(E7530)/libretro/control.c \
	$(E7530)/libretro/sblaster.c \
	$(E7530)/libretro/timer.c
