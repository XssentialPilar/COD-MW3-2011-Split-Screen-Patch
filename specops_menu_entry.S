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

#ifdef GUEST_INPUT_ADDRESS
// Adapt the verified native call sites to the shared UI stack.
.org 0x60, 0xcc
    push 1
    push dword ptr [esp+16]
    push dword ptr [esp+16]
    push dword ptr [esp+16]
    call split_open_menu
    add esp,16
    ret
.org 0x80, 0xcc
    push 0
    push 1
    push dword ptr [esp+16]
    push dword ptr [esp+16]
    call split_open_menu
    add esp,16
    ret
.org 0xa0, 0xcc
    push 1
    jmp .Lclose
.org 0xb0, 0xcc
    push 0
.Lclose:
    push dword ptr [esp+12]
    push dword ptr [esp+12]
    call split_close_menu
    add esp,12
    ret
.org 0xd0, 0xcc
    jmp split_menu_response
.org 0xe0, 0xcc
    jmp split_receive_ui
.org 0xf0, 0xcc
    jmp split_dispatch_ui
#endif
