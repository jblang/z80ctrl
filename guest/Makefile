ifeq ($(OS),Windows_NT)
ASSEMBLER ?= sjasmplus
else
ASSEMBLER ?= z80asm
endif

ASM ?= $(ASSEMBLER)
BUILD_DIR ?= build/$(ASSEMBLER)
SD_CARD_DIR ?= build/sd-card
ROMWBW_DIR ?= RomWBW

ifeq ($(ASSEMBLER),z80asm)
assemble = "$(ASM)" $(ASMFLAGS) -I . -o "$@" "$<"
else ifeq ($(ASSEMBLER),sjasmplus)
assemble = "$(ASM)" $(ASMFLAGS) --nologo -I . --raw="$@" "$<"
else
$(error Unsupported ASSEMBLER "$(ASSEMBLER)"; use z80asm or sjasmplus)
endif

EXAMPLES = greet.prg args.prg cat.prg ticks.prg clock.prg iox.prg
TESTS = z8ctest.prg bdostest.com cpntest.prg dsktest.prg aciatest.prg cpmtest.com

.PHONY: all sd-card romwbw
.DELETE_ON_ERROR:

all: $(addprefix $(BUILD_DIR)/,$(EXAMPLES) $(TESTS) zsdos.bin)

sd-card: all
	mkdir -p "$(SD_CARD_DIR)/examples" "$(SD_CARD_DIR)/tests"
	cp "$(BUILD_DIR)/zsdos.bin" assets/FONT.BIN assets/SIMHBOOT.BIN assets/SIMHBOOT.TXT "$(SD_CARD_DIR)/"
	mkdir -p "$(SD_CARD_DIR)/ZSDOS/SOURCE"
	cp zsdos.asm "$(SD_CARD_DIR)/ZSDOS/SOURCE/ZSDOS.ASM"
	cp "$(ROMWBW_DIR)/Source/ZSDOS/license.txt" "$(SD_CARD_DIR)/ZSDOS/SOURCE/LICENSE.TXT"
	cp $(addprefix $(BUILD_DIR)/,$(EXAMPLES)) "$(SD_CARD_DIR)/examples/"
	cp $(addprefix $(BUILD_DIR)/,$(TESTS)) "$(SD_CARD_DIR)/tests/"

romwbw:
	$(MAKE) -C "$(ROMWBW_DIR)/Tools"
	$(MAKE) -C "$(ROMWBW_DIR)/Source" shared
	$(MAKE) -C "$(ROMWBW_DIR)/Source/HBIOS" ROM=RCZ80_z80ctrl_ram
	$(MAKE) -C "$(ROMWBW_DIR)/Source/Images"
	mkdir -p "$(SD_CARD_DIR)/romwbw"
	cp "$(ROMWBW_DIR)/Binary/RCZ80_z80ctrl_ram.rom" "$(SD_CARD_DIR)/romwbw/romwbw.rom"
	cp "$(ROMWBW_DIR)/Binary/hd1k_combo.img" "$(SD_CARD_DIR)/romwbw/hd0.img"
	cp "$(ROMWBW_DIR)/LICENSE" "$(SD_CARD_DIR)/romwbw/license.txt"
	cp "$(ROMWBW_DIR)/Binary/GPL-3.0.txt" "$(SD_CARD_DIR)/romwbw/gpl3.txt"
	revision=$$(git -C "$(ROMWBW_DIR)" rev-parse HEAD) && \
	    printf 'RomWBW source and build files\nhttps://github.com/jblang/RomWBW/tree/%s\n' "$$revision" \
	        > "$(SD_CARD_DIR)/romwbw/source.txt"

$(BUILD_DIR):
	mkdir -p "$@"

$(BUILD_DIR)/bdostest.com $(BUILD_DIR)/cpntest.prg: test_fixture.asm

$(BUILD_DIR)/%.prg: %.asm z80ctrl.asm Makefile | $(BUILD_DIR)
	$(assemble)

$(BUILD_DIR)/%.com: %.asm z80ctrl.asm Makefile | $(BUILD_DIR)
	$(assemble)

$(BUILD_DIR)/%.bin: %.asm Makefile | $(BUILD_DIR)
	$(assemble)
