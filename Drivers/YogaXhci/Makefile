# EDK2 points to an edk2-stable202505 checkout. Use GNU ld with i386pep support.
EDK2 ?= edk2
INCLUDE_DIR := $(EDK2)/MdePkg/Include

YogaXhci.efi: YogaXhci.obj
	$(LD) -mi386pep --subsystem 11 --image-base 0x100000 --file-alignment 512 \
		--section-alignment 4096 --disable-auto-import --no-insert-timestamp \
		--enable-reloc-section -s -e UefiMain -o $@ $<

YogaXhci.obj: YogaXhci.c Makefile
	clang -target x86_64-unknown-windows-msvc -std=c11 -ffreestanding -mno-red-zone \
		-fshort-wchar -fno-stack-protector -fno-asynchronous-unwind-tables \
		-I$(INCLUDE_DIR) -I$(INCLUDE_DIR)/X64 -Oz -Wall -Wextra -Werror -c $< -o $@
