# MeSTalk, MeshCore chat for the Mega STE: Atari build and all tests.
#
#   make            dist/MESTALK.PRG
#   make floppy     dist/MESTALK.ST, a 720 KB floppy that starts MeSTalk at boot
#   make test       host unit tests, Python tests, Hatari tests
#   make host-test  host unit tests only (no cross compiler needed)
#   make py-test    the stand-in radio's tests only
#   make clean
#
# Layout:
#   atari-prg/src/crt0.S rt.c            runtime linked into every program
#   atari-prg/src/main.c                 the application entry point
#   atari-prg/src/*.c, *.S (the rest)    modules, shared by the app and tests
#   atari-prg/tests/atari/t_*.c          one Hatari test program each; writes
#                                        C:\RESULT.TXT ending in "PASS"
#   atari-prg/tests/host/test_*.c        host unit tests; each #includes the
#                                        pure atari-prg/src/*.c modules it tests
#   utils/sim/                           the companion-radio stand-in
#   tools/                               build and test helpers; scr2png.py
#                                        turns a test's SCREEN.BIN into a PNG
#
# Built with a Linux-targeted m68k gcc (-ffreestanding -nostdlib); vlink makes
# the TOS .PRG. toolchain/setup-linux.sh installs both (docs/building.md).

CROSS   ?= m68k-linux-gnu-
CC      := $(CROSS)gcc
OBJCOPY := $(CROSS)objcopy
OBJDUMP := $(CROSS)objdump
AR      := $(CROSS)ar
VLINK   ?= vlink
HOSTCC  ?= cc

A   := atari-prg/src
T   := atari-prg/tests
SIM := utils/sim

# Why the flags: gcc 14 emits odd-address word and long accesses (a bus
# error on the 68000) without -mstrict-align and the two -fno flags; jump
# tables confuse tools/check-68000.sh; TOS system variables sit at low
# addresses (min-pagesize=0).
CFLAGS  := -m68000 -mstrict-align -fno-store-merging -fno-expensive-optimizations \
           -fno-jump-tables -Os -std=gnu11 -ffreestanding -nostdlib -fomit-frame-pointer \
           --param=min-pagesize=0 -Wall -Wextra -Werror -I$(A) -MMD -MP
ASFLAGS := -m68000
LDFLAGS := -b ataritos
HOSTCFLAGS := -std=gnu11 -Wall -Wextra -Werror -O1 -g -I$(A) -DHOST_TEST

B := build

RT_SRC   := $(A)/crt0.S $(A)/rt.c
MAIN_SRC := $(wildcard $(A)/main.c)
MOD_SRC  := $(filter-out $(RT_SRC) $(MAIN_SRC),$(wildcard $(A)/*.c $(A)/*.S))

obj = $(patsubst %,$(B)/%.o,$(basename $(1)))
RT_OBJ   := $(call obj,$(RT_SRC))
MAIN_OBJ := $(call obj,$(MAIN_SRC))
MOD_OBJ  := $(call obj,$(MOD_SRC))

ATARI_TESTS := $(patsubst $(T)/atari/%.c,$(B)/tests/%.PRG,$(wildcard $(T)/atari/t_*.c))
HOST_TESTS  := $(patsubst $(T)/host/%.c,$(B)/host/%,$(wildcard $(T)/host/test_*.c))

.SECONDARY:
.PHONY: all floppy test host-test py-test atari-test clean
all: dist/MESTALK.PRG

# Only these libgcc objects are 68000-clean (tools/check-68000.sh); rt.c has
# the signed and modulo helpers.
LIBGCC      := $(shell $(CC) -print-libgcc-file-name 2>/dev/null)
LIBGCC_OBJS := _mulsi3.o _udivsi3.o _ashldi3.o _ashrdi3.o _lshrdi3.o
RTLIB       := $(B)/libgcc68000.a

$(RTLIB): $(LIBGCC) tools/check-68000.sh
	@rm -rf $(B)/libgcc68000 && mkdir -p $(B)/libgcc68000
	cd $(B)/libgcc68000 && $(AR) x $(LIBGCC) $(LIBGCC_OBJS)
	for o in $(addprefix $(B)/libgcc68000/,$(LIBGCC_OBJS)); do \
	    $(OBJCOPY) -R .note.GNU-stack -R .comment $$o || exit 1; done
	OBJDUMP=$(OBJDUMP) tools/check-68000.sh $(addprefix $(B)/libgcc68000/,$(LIBGCC_OBJS))
	$(AR) rcs $@ $(addprefix $(B)/libgcc68000/,$(LIBGCC_OBJS))

dist/MESTALK.PRG: $(RT_OBJ) $(MOD_OBJ) $(MAIN_OBJ) $(RTLIB)
	@mkdir -p $(@D)
	@OBJDUMP=$(OBJDUMP) tools/check-68000.sh $^
	$(VLINK) $(LDFLAGS) -o $@ $^

floppy: dist/MESTALK.ST
dist/MESTALK.ST: dist/MESTALK.PRG tools/floppy/mkfloppy.py
	python3 tools/floppy/mkfloppy.py $< $@

$(B)/tests/%.PRG: $(B)/$(T)/atari/%.o $(RT_OBJ) $(MOD_OBJ) $(RTLIB)
	@mkdir -p $(@D)
	@ALLOW_NATFEATS=1 OBJDUMP=$(OBJDUMP) tools/check-68000.sh $^
	$(VLINK) $(LDFLAGS) -o $@ $(RT_OBJ) $(MOD_OBJ) $< $(RTLIB)

$(B)/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c $< -o $@
	@OBJCOPY=$(OBJCOPY) OBJDUMP=$(OBJDUMP) tools/fix-object.sh $@

$(B)/%.o: %.S
	@mkdir -p $(@D)
	$(CC) $(ASFLAGS) -c $< -o $@

$(B)/host/%: $(T)/host/%.c $(wildcard $(A)/*.c $(A)/*.h $(T)/host/*.h)
	@mkdir -p $(@D)
	$(HOSTCC) $(HOSTCFLAGS) $< -o $@

test: all host-test py-test atari-test

host-test: $(HOST_TESTS)
	@for t in $(HOST_TESTS); do echo "$$t"; $$t || exit 1; done

py-test:
	@if ls $(SIM)/test_*.py >/dev/null 2>&1; then cd $(SIM) && python3 -m unittest -q; \
	else echo "py-test: no Python tests yet"; fi

atari-test: $(ATARI_TESTS)
	@for t in $(ATARI_TESTS); do tools/run-atari-test.sh $$t || exit 1; done

clean:
	rm -rf $(B) dist/MESTALK.PRG dist/MESTALK.ST

-include $(shell find $(B) -name '*.d' 2>/dev/null)
