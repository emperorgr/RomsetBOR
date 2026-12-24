# Test build for test/test_save_question.py: the same program, except that the
# extra engine 4456 reports no save states (every released build can do them
# on all engines, so the question never comes up there). Never for release.
#
#   make -f test/nostate.mk ENGINES_EXTRA="4456 6330" TARGET_NAME=romsetbor_nostate
#   make -f test/nostate.mk ENGINES_EXTRA="4456 6330" TARGET_NAME=romsetbor_nostate standalone
#
# It has its own object folder, so it does not disturb a normal build.
override OBJDIR = obj/nostate
include Makefile
ENGINE_4456_FLAGS += -UFB_STATE_REGIONS
