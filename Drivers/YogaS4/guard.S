# Called in place of cmp dword ptr [r14+0xa8], 0. The original JE remains.
# No firmware calls: boot services have already exited.
.text
.globl guardStart, guardTableNext, guardEnd
guardStart:
    cmpl $0, 0xa8(%r14)
    jne .Lreturn
    pushq %rax
    pushq %rcx
    pushq %rdx
    pushq %r8
    pushfq

    cmpq $0, -0x40(%rbp)          # FinalizeMemoryMap status
    jne .Lrestore
    movq 0(%rip), %rdx            # relocated by YogaS4.c
guardTableNext:
    testq %rdx, %rdx
    jz .Lrestore
    movl 0x60(%r14), %ecx         # runtime region start page
    shlq $12, %rcx
    cmpq %rcx, %rdx
    jne .Lrestore
    cmpl $0, 0x64(%r14)           # runtime page count
    je .Lrestore
    movabsq $0x5453595320494249, %rcx
    cmpq %rcx, (%rdx)
    jne .Lrestore
    cmpl $120, 12(%rdx)
    jne .Lrestore
    cmpq $0, 0x58(%rdx)           # RuntimeServices
    je .Lrestore

    # EFI header CRC32, treating the checksum field as zero without writing it.
    xorl %ecx, %ecx
    movl $-1, %eax
.Lbyte:
    leal -16(%rcx), %r8d
    cmpl $4, %r8d
    jb .Lzero
    xorb (%rdx,%rcx), %al
.Lzero:
    movb $8, %r8b
.Lbit:
    shrl %eax
    jnc .Lnext
    xorl $0xedb88320, %eax
.Lnext:
    decb %r8b
    jnz .Lbit
    incl %ecx
    cmpl $120, %ecx
    jne .Lbyte
    notl %eax
    cmpl 16(%rdx), %eax
    jne .Lrestore
    andq $-65, (%rsp)             # clear only ZF for a verified zero offset
.Lrestore:
    popfq
    popq %r8
    popq %rdx
    popq %rcx
    popq %rax
.Lreturn:
    retq
guardEnd:
