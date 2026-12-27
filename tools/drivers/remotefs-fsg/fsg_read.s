// Replacement for the function at RVA 0x18A20 of qcremotefs7280.sys (ReadOnlyFS1FS2, 29ceec58...).
// NTSTATUS FsgRead(dev, GUID *type, u32 offset, u32 len, u32 *done, void *buf)
// Original: asks QcSOCPartition, which needs \Device\HarddiskN\PartitionM. That link does not
// exist while the disk is offline (GUID collision of the stock Samsung LUNs).
// New: finds the disk whose first GPT entry (LBA 2, 4K blocks) has this type GUID and reads
// from \Device\HarddiskN\Partition0. Opened for reading only. Prologue, epilogue and size are
// unchanged so the unwind data stays valid.
    .equ BASE, 0x18A20
    .text
start:
    stp x19, x20, [sp, #-64]!
    stp x21, x22, [sp, #16]
    stp x23, x24, [sp, #32]
    str x25, [sp, #48]
    str x27, [sp, #56]
    stp x29, x30, [sp, #-96]!
    mov x29, sp
    sub sp, sp, #192
    mov x21, x1
    mov w27, w2
    mov w24, w3
    mov x22, x4
    mov x25, x5
    movz w19, #0x000D
    movk w19, #0xC000, lsl #16      // STATUS_INVALID_PARAMETER
    cbz x21, out
    cbz x22, out
    cbz x25, out
    cbz w24, out
    orr w8, w24, w27
    tst w8, #0xfff                  // whole 4K blocks only
    b.ne out
    mov w23, #0
next_disk:
    adr x9, path
    add x10, sp, #128
    ldp x11, x12, [x9]
    stp x11, x12, [x10]
    ldp x11, x12, [x9, #16]
    stp x11, x12, [x10, #16]
    ldp x11, x12, [x9, #32]
    stp x11, x12, [x10, #32]
    ldp x11, x12, [x9, #48]         // the tail past the terminator is not used
    stp x11, x12, [x10, #48]
    add w11, w23, #'0'
    strh w11, [x10, #32]            // disk digit
    mov x1, x10
    add x0, sp, #112
    ldr x8, iat_page
    adr x9, start
    add x20, x9, x8                 // x20 = IAT (RVA 0x2A000)
    ldr x8, [x20, #0x258]           // RtlInitUnicodeString
    blr x8
    mov w8, #48
    str x8, [sp, #64]
    str xzr, [sp, #72]
    add x8, sp, #112
    str x8, [sp, #80]
    mov w8, #0x240                  // OBJ_KERNEL_HANDLE | OBJ_CASE_INSENSITIVE
    str x8, [sp, #88]
    stp xzr, xzr, [sp, #96]
    str xzr, [sp, #32]
    stp xzr, xzr, [sp, #40]
    mov w8, #0x60                   // SYNCHRONOUS_IO_NONALERT | NON_DIRECTORY_FILE
    str x8, [sp]
    stp xzr, xzr, [sp, #8]
    add x0, sp, #32
    movz w1, #0x8010, lsl #16       // GENERIC_READ | SYNCHRONIZE
    add x2, sp, #64
    add x3, sp, #40
    mov x4, #0
    mov w5, #0x80
    mov w6, #3                      // share read, write
    mov w7, #1                      // FILE_OPEN
    ldr x8, [x20, #0x278]           // ZwCreateFile
    blr x8
    cbnz w0, skip_disk
    mov x1, #8192                   // GPT entry array
    mov w2, #4096
    bl read_at
    cbnz w0, close_skip
    ldp x8, x9, [x25]
    ldp x10, x11, [x21]
    cmp x8, x10
    ccmp x9, x11, #0, eq
    b.ne close_skip
    ldp x8, x9, [x25, #32]          // first and last LBA
    movz w19, #0x0032
    movk w19, #0xC000, lsl #16      // STATUS_DISK_CORRUPT_ERROR
    cbz x8, close_out
    lsr x10, x9, #32
    cbnz x10, close_out
    cmp x9, x8
    b.lo close_out
    sub x10, x9, x8
    add x10, x10, #1
    lsl x10, x10, #12               // partition size
    add x11, x24, w27, uxtw         // end of the request (x24 is zero extended)
    movz w19, #0x000D
    movk w19, #0xC000, lsl #16
    cmp x11, x10
    b.hi close_out
    lsl x1, x8, #12
    add x1, x1, w27, uxtw
    mov w2, w24
    bl read_at
    mov w19, w0
    cbnz w19, close_out
    str w24, [x22]
close_out:
    ldr x0, [sp, #32]
    ldr x8, [x20, #0xE0]            // ZwClose
    blr x8
    b out
close_skip:
    ldr x0, [sp, #32]
    ldr x8, [x20, #0xE0]
    blr x8
skip_disk:
    add w23, w23, #1
    cmp w23, #10
    b.lo next_disk
    movz w19, #0x0034
    movk w19, #0xC000, lsl #16      // STATUS_OBJECT_NAME_NOT_FOUND
    b out

// read_at(x1 = disk offset, w2 = length) into x25. Returns status in w0, 0 only for a full read.
// x30 is kept in x19 (free here); the caller's x30 is in the frame, so unwinding still works.
read_at:
    mov x19, x30
    mov w20, w2                     // expected length
    str x1, [sp, #56]
    stp xzr, xzr, [sp, #40]
    str xzr, [sp]                   // Key
    ldr x0, [sp, #32]
    mov w6, w2
    mov x1, #0
    mov x2, #0
    mov x3, #0
    add x4, sp, #40
    mov x5, x25
    add x7, sp, #56
    ldr x8, iat_page
    adr x9, start
    add x9, x9, x8
    ldr x8, [x9, #0x280]            // ZwReadFile
    blr x8
    cbnz w0, 1f
    ldr x8, [sp, #48]               // IoStatus.Information
    cmp x8, x20
    b.eq 1f
    movz w0, #0x0185
    movk w0, #0xC000, lsl #16       // STATUS_IO_DEVICE_ERROR
1:  ldr x8, iat_page
    adr x9, start
    add x20, x9, x8                 // x20 = IAT again
    ret x19
    .balign 8
iat_page:
    .quad 0x2A000 - BASE
path:
    .hword '\\','D','e','v','i','c','e','\\','H','a','r','d','d','i','s','k','0'
    .hword '\\','P','a','r','t','i','t','i','o','n','0',0
    .org 0x2CC
out:
    mov w0, w19
    mov sp, x29
    // 0x2D4: original epilogue
