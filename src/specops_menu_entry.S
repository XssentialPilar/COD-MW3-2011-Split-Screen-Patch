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
.org 0x100, 0xcc
    jmp split_draw_menu_for_view
.org 0x110, 0xcc
    jmp split_read_player_data
.org 0x120, 0xcc
    # 64E6BC leaves the logical seat behind the physical controller argument.
    jmp split_seed_player_data
.org 0x130, 0xcc
    # 617D10 indexes the statement's generation, frame and cached result
    # at +10, +20 and +30. Both PC interfaces pass physical index zero.
    mov edi, [esp+0x128]
    test edi, edi
    jnz .Lcache
    call split_guest_expression
    mov edi, eax
.Lcache:
    jmp original_cache_body
.org 0x150, 0xcc
    # From here on the evaluator needs the original physical UI index.
    mov edi, [esp+0x128]
    mov ecx, [esp+0x130]
    jmp original_eval_body
.org 0x170, 0xcc
    jmp split_integer_local
.org 0x180, 0xcc
    jmp split_paint_armory
.org 0x190, 0xcc
    jmp split_hud_binding
.org 0x1a0, 0xcc
    # Native low-ammo painter passes the current cg in ESI. Ignore the
    # pending selection while measuring the committed magazine.
    cmp byte ptr [0xa98aac],0
    jne 1f
    cmp dword ptr [0x9310f0],2
    jne 1f
    mov eax,[esi+0x15e20]
    ret
1:  jmp original_hud_selection
.org 0x1c0, 0xcc
    jmp split_prompt_fx
.org 0x1d0, 0xcc
    jmp split_prompt_plain
.org 0x1e0, 0xcc
    jmp split_prompt_ui
.org 0x1f0, 0xcc
    jmp split_prompt_cursor
.org 0x200, 0xcc
    jmp split_notify_key
.org 0x210, 0xcc
    jmp split_cycle_key
.org 0x220, 0xcc
    jmp split_mouse_event
.org 0x230, 0xcc
    jmp split_keyboard_event
.org 0x240, 0xcc
    jmp split_physical_ui
.org 0x250, 0xcc
    jmp split_action_down
.org 0x260, 0xcc
    jmp split_action_up
.org 0x270, 0xcc
    jmp split_compass_pic
.org 0x280, 0xcc
    jmp split_stance_alpha
.org 0x290, 0xcc
    jmp split_translate
.org 0x2a0, 0xcc
    # Both stock file searches keep the normalized path at caller ESP+0x14.
    push ecx
    push edx
    lea eax, [esp+0x20]
    push eax
    call split_voice_language
    add esp, 4
    pop edx
    pop ecx
    ret
.org 0x2c0, 0xcc
    jmp split_read_pair
.org 0x2d0, 0xcc
    jmp split_measure_glyph
.org 0x2e0, 0xcc
    # All three item painters share this prefix. Edit only their temporary
    # arguments. ESI is the item, and the tail call preserves the native ABI.
    .macro layout_item target
    lea eax, [esp+4]
    push esi
    push eax
    call split_layout_item
    add esp, 8
    mov eax, \target
    jmp eax
    .endm
    layout_item 0x54c240
.org 0x300, 0xcc
    # Complete the engine copy from the message ring before choosing a font.
    push dword ptr [esp+4]
    mov edx, 0x6826d0
    call edx
    mov [esp], ebx
    call split_message_font
    add esp, 4
    ret
.org 0x320, 0xcc
    layout_item 0x434480
.org 0x340, 0xcc
    layout_item 0x47b220
.org 0x360, 0xcc
    jmp split_string_width
.org 0x370, 0xcc
    jmp split_options_key
.org 0x380, 0xcc
.Litem_bounds:
    # IW5 tests the item in ESI, with the local client in EAX. Pass a
    # private rectangle to the stock placement and containment routine.
    push esi
    sub esp, 20
    push eax
    lea eax, [esp+4]
    push eax
    push esi
    call split_hit_rect
    add esp, 8
    mov esi, eax
    pop eax
    push dword ptr [esp+32]
    push dword ptr [esp+32]
    mov edx, 0x61a2d0
    call edx
    add esp, 28
    pop esi
    ret
.org 0x3c0, 0xcc
    # Window_Paint also reads ESI directly. Preserve all native arguments.
    pushfd
    pushad
    push dword ptr [esp+48]  # Window_Paint's third argument, ScreenPlacement
    push esi
    call split_sync_highlight
    add esp, 8
    popad
    popfd
    push 0x623c60
    ret
.org 0x3e0, 0xcc
    jmp split_hit_placement
.org 0x3f0, 0xcc
    jmp split_hide_script_hud
.org 0x400, 0xcc
    jmp split_draw_pointer
.org 0x410, 0xcc
    # Keep native EAX (client) and ESI (rectangle) for the fallback.
    push eax
    push dword ptr [esp+12]
    push dword ptr [esp+12]
    push esi
    call split_campaign_hit
    add esp, 12
    cmp eax, -1
    je 1f
    add esp, 4
    ret
1:  pop eax
    jmp .Litem_bounds
.org 0x440, 0xcc
    push 0
    push dword ptr [esp+8]
    call split_campaign_pointer
    add esp, 8
    ret
.global campaign_pointer_pass
campaign_pointer_pass:
    mov eax, [esp+4]
    push 1
    push 0
    push dword ptr [esp+16]
    mov edx, 0x6239e0
    call edx
    add esp, 12
    ret
#endif

.section .rodata,"a"
.balign 16
.global xbox_tiles
xbox_tiles:
    .incbin XBOX_TILES
.global ps_tiles
ps_tiles:
    .incbin PS_TILES
.global ps_names
ps_names:
    .incbin PS_NAMES
