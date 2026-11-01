IMAGE ?= balancegame-lab3-chip-tools:local
.PHONY: all
all:
	docker run --rm --name balancegame-lab3-wasm-build -v "$(CURDIR):/workspace" $(IMAGE) clang --target=wasm32 -nostdlib -ffreestanding -fno-builtin -Os -Wall -Wextra -Werror -Wl,--no-entry -Wl,--export-table -Wl,--allow-undefined -o bg-nor.chip.wasm bg-nor.chip.c
	docker run --rm --name balancegame-lab3-buttons-build -v "$(CURDIR):/workspace" $(IMAGE) clang --target=wasm32 -nostdlib -ffreestanding -fno-builtin -Os -Wall -Wextra -Werror -Wl,--no-entry -Wl,--export-table -Wl,--allow-undefined -o bg-buttons.chip.wasm bg-buttons.chip.c
