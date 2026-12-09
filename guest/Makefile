ifeq ($(OS),Windows_NT)
ASSEMBLER ?= sjasmplus
else
ASSEMBLER ?= z80asm
endif

ASM ?= $(ASSEMBLER)
BUILD_DIR ?= build/$(ASSEMBLER)

ifeq ($(ASSEMBLER),z80asm)
assemble = "$(ASM)" $(ASMFLAGS) -I . -o "$@" "$<"
else ifeq ($(ASSEMBLER),sjasmplus)
assemble = "$(ASM)" $(ASMFLAGS) --nologo -I . --raw="$@" "$<"
else
$(error Unsupported ASSEMBLER "$(ASSEMBLER)"; use z80asm or sjasmplus)
endif

PROGRAMS = greet.prg args.prg cat.prg ticks.prg clock.prg iox.prg cpmhello.com bdos.bin
TESTS = z8ctest.prg bdostest.prg cpntest.prg dsktest.prg aciatest.prg

.PHONY: all
.DELETE_ON_ERROR:

all: $(addprefix $(BUILD_DIR)/,$(PROGRAMS) $(TESTS))

$(BUILD_DIR):
	mkdir -p "$@"

$(BUILD_DIR)/%.prg: %.asm z80ctrl.asm Makefile | $(BUILD_DIR)
	$(assemble)

$(BUILD_DIR)/%.com: %.asm z80ctrl.asm Makefile | $(BUILD_DIR)
	$(assemble)

$(BUILD_DIR)/%.bin: %.asm Makefile | $(BUILD_DIR)
	$(assemble)
