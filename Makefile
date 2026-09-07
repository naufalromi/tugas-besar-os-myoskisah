# Toolchain
ASM := nasm
LD := ld
CC := gcc

# Paths and artifacts
SOURCE_FOLDER := src
OUTPUT_FOLDER := bin
OBJ_FOLDER := $(OUTPUT_FOLDER)/obj
ISO_NAME := OS2025
DISK_NAME := storage

# Compilation flags
WARNING_CFLAGS := -Wall -Wextra -Werror
DEBUG_CFLAGS := -fshort-wchar -g
FREESTANDING_CFLAGS := -nostdlib -fno-stack-protector -nostartfiles -nodefaultlibs -ffreestanding
CFLAGS := $(DEBUG_CFLAGS) $(WARNING_CFLAGS) $(FREESTANDING_CFLAGS) -m32 -I$(SOURCE_FOLDER) -MMD -MP
USER_CFLAGS := $(CFLAGS) -fno-pie
AFLAGS := -f elf32 -g -F dwarf
LDFLAGS := -T $(SOURCE_FOLDER)/boot/linker.ld -melf_i386
USER_LDFLAGS := -T $(SOURCE_FOLDER)/user/linker.ld -melf_i386

QEMU_DEBUG_FLAGS :=
ifeq ($(DEBUG),1)
QEMU_DEBUG_FLAGS += -s -S
endif

# Kernel: discover every C and assembly source in the kernel tree automatically.
KERNEL_C_SOURCES := $(shell find $(SOURCE_FOLDER)/boot $(SOURCE_FOLDER)/common $(SOURCE_FOLDER)/kernel -type f -name '*.c' | sort)
KERNEL_ASM_SOURCES := $(shell find $(SOURCE_FOLDER)/boot $(SOURCE_FOLDER)/common $(SOURCE_FOLDER)/kernel -type f -name '*.s' | sort)
KERNEL_C_OBJS := $(patsubst $(SOURCE_FOLDER)/%.c,$(OBJ_FOLDER)/%.o,$(KERNEL_C_SOURCES))
KERNEL_ASM_OBJS := $(patsubst $(SOURCE_FOLDER)/%.s,$(OBJ_FOLDER)/%.o,$(KERNEL_ASM_SOURCES))
KERNEL_OBJS := $(KERNEL_ASM_OBJS) $(KERNEL_C_OBJS)
KERNEL_DEPS := $(KERNEL_C_OBJS:.o=.d)

# User programs: add a file as src/user/apps/<name>.c to build it automatically.
USER_OBJ_FOLDER := $(OBJ_FOLDER)/user
USER_RUNTIME_ASM_OBJS := $(USER_OBJ_FOLDER)/runtime/crt0.o
USER_RUNTIME_OBJS := $(USER_RUNTIME_ASM_OBJS) $(USER_OBJ_FOLDER)/runtime/sys-wrapper.o $(USER_OBJ_FOLDER)/common/string.o
USER_SHELL_OBJS := $(USER_OBJ_FOLDER)/shell/main.o $(USER_OBJ_FOLDER)/shell/command.o
USER_APP_SOURCES := $(shell find $(SOURCE_FOLDER)/user/apps -maxdepth 1 -type f -name '*.c' | sort)
USER_APP_NAMES := $(notdir $(basename $(USER_APP_SOURCES)))
USER_APP_OBJS := $(patsubst $(SOURCE_FOLDER)/user/%.c,$(USER_OBJ_FOLDER)/%.o,$(USER_APP_SOURCES))
USER_APP_BINS := $(addprefix $(OUTPUT_FOLDER)/,$(USER_APP_NAMES))
USER_DEPS := $(USER_RUNTIME_OBJS:.o=.d) $(USER_SHELL_OBJS:.o=.d) $(USER_APP_OBJS:.o=.d)
SHELL_BIN := $(OUTPUT_FOLDER)/shell
SHELL_ELF := $(OUTPUT_FOLDER)/shell_elf

.PHONY: all build clean distclean run kernel iso disk inserter user insert-bad-apple $(addprefix insert-,$(USER_APP_NAMES)) insert-shell
.DEFAULT_GOAL := all
.NOTPARALLEL: user

all: build
build: iso

run: all
	@qemu-system-i386 $(QEMU_DEBUG_FLAGS) -drive file=$(OUTPUT_FOLDER)/$(DISK_NAME).bin,format=raw,if=ide,index=0,media=disk -cdrom $(OUTPUT_FOLDER)/$(ISO_NAME).iso

kernel: $(OUTPUT_FOLDER)/kernel

$(OUTPUT_FOLDER)/kernel: $(KERNEL_OBJS) $(SOURCE_FOLDER)/boot/linker.ld
	@mkdir -p $(dir $@)
	@$(LD) $(LDFLAGS) $(KERNEL_OBJS) -o $@
	@echo "Linked kernel"

$(KERNEL_C_OBJS): $(OBJ_FOLDER)/%.o: $(SOURCE_FOLDER)/%.c
	@mkdir -p $(dir $@)
	$(CC) $(CFLAGS) -c $< -o $@

$(KERNEL_ASM_OBJS): $(OBJ_FOLDER)/%.o: $(SOURCE_FOLDER)/%.s
	@mkdir -p $(dir $@)
	@$(ASM) $(AFLAGS) $< -o $@

iso: kernel
	@mkdir -p $(OUTPUT_FOLDER)/iso/boot/grub
	@cp $(OUTPUT_FOLDER)/kernel $(OUTPUT_FOLDER)/iso/boot/
	@cp other/grub1 $(OUTPUT_FOLDER)/iso/boot/grub/
	@cp $(SOURCE_FOLDER)/boot/menu.lst $(OUTPUT_FOLDER)/iso/boot/grub/
	@genisoimage -R -b boot/grub/grub1 -no-emul-boot -boot-load-size 4 -A os -input-charset utf8 -quiet -boot-info-table -o $(OUTPUT_FOLDER)/$(ISO_NAME).iso $(OUTPUT_FOLDER)/iso
	@rm -rf $(OUTPUT_FOLDER)/iso

disk:
	@qemu-img create -f raw $(OUTPUT_FOLDER)/$(DISK_NAME).bin 64M

inserter: $(OUTPUT_FOLDER)/inserter

$(OUTPUT_FOLDER)/inserter: $(SOURCE_FOLDER)/common/string.c $(SOURCE_FOLDER)/kernel/filesystem/ext2.c $(SOURCE_FOLDER)/tools/external-inserter.c
	@mkdir -p $(dir $@)
	@$(CC) -Wno-builtin-declaration-mismatch -g -I$(SOURCE_FOLDER) $^ -o $@

$(USER_OBJ_FOLDER)/%.o: $(SOURCE_FOLDER)/user/%.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c $< -o $@

$(USER_RUNTIME_ASM_OBJS): $(USER_OBJ_FOLDER)/%.o: $(SOURCE_FOLDER)/user/%.s
	@mkdir -p $(dir $@)
	@$(ASM) $(AFLAGS) $< -o $@

$(USER_OBJ_FOLDER)/common/string.o: $(SOURCE_FOLDER)/common/string.c
	@mkdir -p $(dir $@)
	$(CC) $(USER_CFLAGS) -c $< -o $@

$(SHELL_BIN): $(USER_RUNTIME_OBJS) $(USER_SHELL_OBJS) $(SOURCE_FOLDER)/user/linker.ld
	@mkdir -p $(dir $@)
	@$(LD) $(USER_LDFLAGS) --oformat=binary $(USER_RUNTIME_OBJS) $(USER_SHELL_OBJS) -o $@
	@echo "Linked shell"

$(SHELL_ELF): $(USER_RUNTIME_OBJS) $(USER_SHELL_OBJS) $(SOURCE_FOLDER)/user/linker.ld
	@mkdir -p $(dir $@)
	@$(LD) $(USER_LDFLAGS) --oformat=elf32-i386 $(USER_RUNTIME_OBJS) $(USER_SHELL_OBJS) -o $@

$(USER_APP_BINS): $(OUTPUT_FOLDER)/%: $(USER_OBJ_FOLDER)/apps/%.o $(USER_RUNTIME_OBJS) $(SOURCE_FOLDER)/user/linker.ld
	@mkdir -p $(dir $@)
	@$(LD) $(USER_LDFLAGS) --oformat=binary $(USER_OBJ_FOLDER)/apps/$*.o $(USER_RUNTIME_OBJS) -o $@
	@echo "Linked $*"

user: disk insert-shell $(addprefix insert-,$(USER_APP_NAMES))

insert-shell: inserter $(SHELL_BIN) $(SHELL_ELF)
	@cd $(OUTPUT_FOLDER) && ./inserter shell 2 $(DISK_NAME).bin

$(addprefix insert-,$(USER_APP_NAMES)): insert-%: inserter $(OUTPUT_FOLDER)/%
	@cd $(OUTPUT_FOLDER) && ./inserter $* 2 $(DISK_NAME).bin

insert-bad-apple: inserter
	@echo "Inserting bad apple video into /bad_apple.dat"
	@cd $(OUTPUT_FOLDER) && ./inserter bad_apple.dat 2 $(DISK_NAME).bin --replace

clean:
	@rm -rf $(OBJ_FOLDER)
	@rm -f $(OUTPUT_FOLDER)/kernel $(OUTPUT_FOLDER)/$(ISO_NAME).iso $(OUTPUT_FOLDER)/shell $(SHELL_ELF) $(USER_APP_BINS) $(OUTPUT_FOLDER)/inserter

distclean: clean
	@rm -f $(OUTPUT_FOLDER)/$(DISK_NAME).bin

-include $(KERNEL_DEPS) $(USER_DEPS)
