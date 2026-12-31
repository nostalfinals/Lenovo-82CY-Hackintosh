# edk2-stable202505 headers and GNU ld with i386pep support.
EDK2 ?= edk2
INCLUDE_DIR := $(EDK2)/MdePkg/Include
TARGET := -target x86_64-unknown-windows-msvc

YogaS4.efi: YogaS4.obj guard.obj
	$(LD) -mi386pep --subsystem 11 --image-base 0x100000 --file-alignment 512 \
		--section-alignment 4096 --disable-auto-import --no-insert-timestamp \
		--enable-reloc-section -s -e UefiMain -o $@ $^

YogaS4.obj: YogaS4.c Makefile
	clang $(TARGET) -std=c11 -ffreestanding -mno-red-zone -fshort-wchar \
		-fno-stack-protector -fno-asynchronous-unwind-tables \
		-I$(INCLUDE_DIR) -I$(INCLUDE_DIR)/X64 -Oz -Wall -Wextra -Werror -c $< -o $@

guard.obj: guard.S Makefile
	clang $(TARGET) -c $< -o $@
