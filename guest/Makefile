ifeq ($(OS),Windows_NT)
ASSEMBLER ?= sjasmplus
else
ASSEMBLER ?= z80asm
endif

ASM ?= $(ASSEMBLER)
BUILD_DIR ?= build/$(ASSEMBLER)
SD_CARD_DIR ?= build/sd-card

ifeq ($(ASSEMBLER),z80asm)
assemble = "$(ASM)" $(ASMFLAGS) -I . -o "$@" "$<"
else ifeq ($(ASSEMBLER),sjasmplus)
assemble = "$(ASM)" $(ASMFLAGS) --nologo -I . --raw="$@" "$<"
else
$(error Unsupported ASSEMBLER "$(ASSEMBLER)"; use z80asm or sjasmplus)
endif

EXAMPLES = greet.prg args.prg cat.prg ticks.prg clock.prg iox.prg
TESTS = z8ctest.prg bdostest.prg cpntest.prg dsktest.prg aciatest.prg cpmtest.com

.PHONY: all sd-card
.DELETE_ON_ERROR:

all: $(addprefix $(BUILD_DIR)/,$(EXAMPLES) $(TESTS) bdos.bin)

sd-card: all
	mkdir -p "$(SD_CARD_DIR)/examples" "$(SD_CARD_DIR)/tests"
	cp "$(BUILD_DIR)/bdos.bin" "$(SD_CARD_DIR)/"
	cp $(addprefix $(BUILD_DIR)/,$(EXAMPLES)) "$(SD_CARD_DIR)/examples/"
	cp $(addprefix $(BUILD_DIR)/,$(TESTS)) "$(SD_CARD_DIR)/tests/"

$(BUILD_DIR):
	mkdir -p "$@"

$(BUILD_DIR)/%.prg: %.asm z80ctrl.asm Makefile | $(BUILD_DIR)
	$(assemble)

$(BUILD_DIR)/%.com: %.asm z80ctrl.asm Makefile | $(BUILD_DIR)
	$(assemble)

$(BUILD_DIR)/%.bin: %.asm Makefile | $(BUILD_DIR)
	$(assemble)
