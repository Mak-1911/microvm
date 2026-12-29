.code16
.global _start
_start:
    /* Real mode: Output 'R' through PIO*/
    mov $'R', %al
    out %al, $0x10
    mov $'\n', %al
    out %al, $0x10

    /* Load the GDT*/
    lgdt gdt_desc

    /* Enable Protected Mode, set CR0.PE = 1 */
    mov %cr0, %eax
    or $1, %eax
    mov %eax, %cr0

    /* Far jump to reload CS with 32-bit code segment */
    ljmp $0x08, $protected_mode

.code32
protected_mode:
    /* Set data segments to GDT[2] */
    mov $0x10, %ax
    mov %ax, %ds
    mov %ax, %ss

    /* Protected Mode: output 'P' through PIO*/
    mov $'P', %al
    out %al, $0x10
    mov $'\n', %al
    out %al, $0x10

    /* Step 4: Enter Long Mode*/

    /* Set CR3 to PML4 */
    mov $0x70000, %eax
    mov %eax, %cr3

    /* Enable PAE - Prerequisite for long-mode*/
    mov %cr4, %eax
    or $0x20, %eax     /* bit-5 PAE*/
    mov %eax, %cr4

    /* Enable paging, -> activate long mode (EFER.LME is already set) */
    mov %cr0, %eax
    or $0x80000000, %eax
    mov %eax, %cr0

    /* Far jump to 64-bit code segment (GDT[3], selector 0x18) */
    ljmp *far_ptr

.code64
long_mode:
    .byte 0xB0, 'L'
    .byte 0xE6, 0x10
    .byte 0xB0, '\n'
    .byte 0xE6, 0x10

    /* MMIO Write*/
    .byte 0x48, 0xC7, 0xC3, 0x00, 0x00, 0x0D, 0x00      /* mov rbx, 0xD0000*/
    .byte 0xB0, 'M'                                     /* mov al, 'M'*/
    .byte 0x88, 0x03                                    /* mov [rbx], al*/
    .byte 0xB0, '\n'                                    /* mov al, '\n'*/
    .byte 0x88, 0x03                                    /* mov [rbx], al*/

    /* MMIO Read: Load from 0xD0000 -> KVM_EXIT_MMIO (is_write=0)*/
    .byte 0x8A, 0x03            /* mov al, [rbx] — rbx is stil 0xD0000*/
    .byte 0x04, 0x30            /* add al, '0' - convert to an ascii digit*/
    .byte 0xE6, 0x10            /* out 0x10, al output through pio*/
    .byte 0xB0, '\n'            /* mov al, '\n'*/
    .byte 0xE6, 0x10            /* out 0x10, al*/ 
    
    /* Halt*/
    .byte 0xF4
    
/* Far jump pointer*/
.align 4
far_ptr:
    .long long_mode     /* Target Offset */
    .word 0x18          /* Selector for GDT[3]*/
    
/* Global Descriptor Table*/
.align 8
gdt:
    .quad 0
    .quad 0x00CF9A000000FFFF
    .quad 0x00CF92000000FFFF
    .quad 0x00209A0000000000    /* GDT[3] (selector 0x18): 64-bit code */
    .quad 0x0000920000000000    /* GDT[4] (selector 0x20): 64-bit data */

.gdt_end:    
    
gdt_desc:
    .word gdt_desc - gdt - 1
    .long gdt