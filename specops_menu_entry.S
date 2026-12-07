.intel_syntax noprefix
.section .entry,"ax",@progbits
.global specops_menu_entry
.type specops_menu_entry,@function
specops_menu_entry:
    pushfd
    pushad
    mov eax, dword ptr [esp + 44]
    mov edx, dword ptr [esp + 40]
    push eax
    push edx
    call prepare_specops_menu
    add esp, 8
    popad
    popfd

    # Preserve the verified 0x4d01c0 prologue.
    push ecx
    push ebx
    push ebp
    push esi
    xor ebp, ebp
    push edi
    jmp original_menu_body

.org 0x40, 0xcc
.global specops_join_frame
.type specops_join_frame,@function
specops_join_frame:
    pushfd
    pushad
    call poll_specops_join
    popad
    popfd
    mov ecx, dword ptr [esp + 8]
    mov eax, ecx
    jmp original_join_frame_body
