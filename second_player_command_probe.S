.intel_syntax noprefix
.text

.Lorigin:
    # Execute the original P1 command frame with EAX still set to zero.
    call .Lorigin + (0x57E5B0 - PROBE_BASE)
    pushfd
    pushad
#if COMPOSITE_VIEWS
    # Overlay native Xbox / PlayStation controller input onto P1 (Menus, Solo, Campaign & Split Screen).
    call .Lframe_primary_gamepad
#endif

    # Keep commands for the second local client in its own queue.
    cmp byte ptr [0xA98AAC], 0
    jne .Ldone
    cmp dword ptr [0x9310F0], 2
    jne .Ldone
    cmp dword ptr [P2_CONNECTION_STATE], 6
    jne .Ldone
#if COMPOSITE_VIEWS
    call .Lvalidated_guest_state
    test eax, eax
    jz .Ldone
#else
    cmp dword ptr [0x1E02B0C], 4
    jne .Ldone
#endif
#if !INDEPENDENT_INPUT_PROBE && !RESOLVE_SPLIT_VIEWS && !ALTERNATE_VIEWS
    cmp dword ptr [P2_CLIENT + 0x1070], 32
    jae .Ldone
#endif
    mov edx, dword ptr [0x1E06E88]
#if INDEPENDENT_INPUT_PROBE
    # Exercise P1 first while P2 sends neutral commands. Feed P2's own
    # lateral input afterward, then let both queues continue normally.
    cmp dword ptr [P1_CONNECTION_STATE], 6
    jne .Ldone
#if COMPOSITE_VIEWS
    cmp edx, 5200
    jb .Lcheck_second_time
    cmp edx, 10000
    jae .Lcheck_second_time
    call .Lprimary_test_input
    jmp .Lcheck_second_time
#else
    cmp edx, 5200
    jb .Lcheck_second_time
    cmp edx, 6100
    jae .Lcheck_second_time
    mov edi, P2_CLIENT - 0xBE5C
    mov eax, dword ptr [edi + 0x1070]
    and eax, 63
    shl eax, 6
    cmp word ptr [edi + eax + 0x8c], 0
    jne .Lcheck_second_time
    mov byte ptr [edi + eax + 0x8c], 64
#endif
.Lcheck_second_time:
#elif PULSE_AFTER_SPAWN && !RESOLVE_SPLIT_VIEWS && !ALTERNATE_VIEWS
    # Resistance begins with a scripted descent. Wait for the spawn to settle.
    cmp edx, 5000
    jb .Ldone
#endif
    cmp edx, dword ptr [0x1E06940]
    jbe .Ldone
#if PULSE_AFTER_SPAWN && !COMPOSITE_VIEWS
    sub edx, dword ptr [0x1E06940]
    cmp edx, 20
    jb .Ldone
#endif

    # Construct a blank command and use the engine's P2 time/angle packer.
    sub esp, 0x40
    mov edi, esp
    xor eax, eax
    mov ecx, 16
    cld
    rep stosd
    mov esi, esp
    mov eax, 1
    call .Lorigin + (0x57DE60 - PROBE_BASE)

#if COMPOSITE_VIEWS
    call .Lframe_guest_input
#endif
    mov edx, dword ptr [P2_CLIENT + 0x1070]
    inc edx
#if INDEPENDENT_INPUT_PROBE && !COMPOSITE_VIEWS
    cmp dword ptr [esi], 6800
    jb .Lpublish
    cmp dword ptr [esi], 7800
    jae .Lpublish
    mov byte ptr [esi + 0x1D], 56
#elif !RESOLVE_SPLIT_VIEWS && !ALTERNATE_VIEWS
    # Start and finish neutral. Send a short right-axis pulse in between.
    cmp edx, 5
    jb .Lpublish
    cmp edx, 28
    ja .Lpublish
    mov byte ptr [esi + 0x1D], 56
#endif

.Lpublish:
    mov edi, edx
    and edi, 63
    shl edi, 6
    add edi, P2_CLIENT + 0x70
    mov ecx, 16
    rep movsd
    mov dword ptr [P2_CLIENT + 0x1070], edx
    add esp, 0x40

.Ldone:
    popad
    popfd
    ret

#if RENDER_PROBE_DATA
    .org RENDER_PROBE_ENTRY, 0xcc
    .equ PRIMARY_VIEW, RENDER_PROBE_DATA + RENDER_PROBE_BUFFER_DELTA
    .equ SECONDARY_VIEW, PRIMARY_VIEW + RENDER_PROBE_VIEW_STRIDE
    .equ WORLD_VIEW_BYTES, 0x4b38
    .equ VIEW_COUNT, 0x21d35a4
    .equ FIRST_VIEW_RECTANGLE, 0x21d36f0
    .equ SECOND_VIEW_RECTANGLE, FIRST_VIEW_RECTANGLE + 0x30
#if COMPOSITE_VIEWS
    .equ FRAME_TAGS, RENDER_PROBE_DATA + 112
    .equ PENDING_CAMERA, RENDER_PROBE_DATA + 120
    .equ FRAME_TRACE, RENDER_PROBE_DATA + 124
    .equ COMPOSITE_COUNT, RENDER_PROBE_DATA + 136
    .equ PRESENTED_PAIRS, RENDER_PROBE_DATA + 140
    .equ CAMERA_SCOPE, RENDER_PROBE_DATA + 176
    .equ PREVIOUS_PREDICTED_OWNER, RENDER_PROBE_DATA + 180
    .equ CAMERA_APPLICATIONS, RENDER_PROBE_DATA + 184
    .equ ACTIVE_CAPTURE, RENDER_PROBE_DATA + 192
    .equ SAVED_SCENE_OWNER, RENDER_PROBE_DATA + 200
    .equ PRIMARY_LISTENER_UPDATES, RENDER_PROBE_DATA + 204
    .equ GUEST_LISTENER_SKIPS, RENDER_PROBE_DATA + 208
    .equ LOCAL_SPLIT_SCRIPT_CALLS, RENDER_PROBE_DATA + 212
    .equ FIRST_LOCAL_SPLIT_SCRIPT_TIME, RENDER_PROBE_DATA + 216
    .equ SCENE_OWNER, 0x96f098
    .equ PREDICTED_STATE, 0x984b88
    .equ SERVER_STATE_P1, 0x1381d48
    .equ SERVER_STATE_P2, 0x138ce0c
    .equ PLAYER_NUMBER, 0x104
    .equ CAMERA_STATE_SAVE, RENDER_PROBE_DATA + CAMERA_STATE_SAVE_DELTA
    .equ SCRPLACE_VIEW_SAVE, RENDER_PROBE_DATA + 256
    .equ SCRPLACE_FULL_SAVE, RENDER_PROBE_DATA + 368
    .equ SCRPLACE_SAVED_FLAG, RENDER_PROBE_DATA + 480
    .equ VM_DIAG_P1, RENDER_PROBE_DATA + 484
    .equ VM_DIAG_P2, RENDER_PROBE_DATA + 516
    .equ PREDICTED_ENT_SAVE, RENDER_PROBE_DATA + 548
    .equ GUEST_INPUT_STATE, RENDER_PROBE_DATA + 560
    .equ SPAWN_STATE, RENDER_PROBE_DATA + 800
    .equ GUEST_LISTENER, RENDER_PROBE_DATA + 832
    .equ P1_FASTPATH_FLAG, RENDER_PROBE_DATA + 896
    .equ SAVED_MAXFPS, RENDER_PROBE_DATA + 900
    .equ SAVED_MAXFPS_VALID, RENDER_PROBE_DATA + 904
    .equ SAVED_ANTILAG, RENDER_PROBE_DATA + 908
    .equ GUEST_SNAPSHOT, CAMERA_STATE_SAVE + NATIVE_PLAYER_STATE_BYTES
    .equ GUEST_VIEW, GUEST_SNAPSHOT + NATIVE_PLAYER_STATE_BYTES
    .equ GUEST_SNAPSHOT_READY, GUEST_VIEW + 0x5f0
    .equ GUEST_RENDERED_COMMAND, GUEST_VIEW + 0x5f4
    .equ GUEST_SIGHT_DISTANCE, GUEST_VIEW + 0x5f8
    .equ GUEST_SIGHT_HIT, GUEST_VIEW + 0x5fc

.Lrender:
    # The scene has already been built by the stock PC client for this player.
    # Submit it in the native renderer's sole local slot.
    mov eax, dword ptr [CAMERA_SCOPE]
    dec eax
    cmp eax, 1
    ja .Loriginal_view
    cmp dword ptr [esp + 4], 0
    jne .Loriginal_view
    cmp dword ptr [esp + 8], 0x98f948
    jne .Loriginal_view
    cmp dword ptr [VIEW_COUNT], 0
    jne .Loriginal_view

    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov ebx, eax
    mov edi, PRIMARY_VIEW
    test ebx, ebx
    jz .Lnative_camera_buffer
    mov edi, SECONDARY_VIEW
.Lnative_camera_buffer:
    mov esi, dword ptr [ebp + 0xc]
    mov ecx, WORLD_VIEW_BYTES / 4
    cld
    rep movsd
    sub edi, WORLD_VIEW_BYTES
#if CAPTURE_SPLIT_FRAMES
    test ebx, ebx
    jz .Lproject_view
    call .Lsample_guest_sight
.Lproject_view:
#endif

    # CG_CalcFov already scaled cg.refdef.tanHalfFovX/Y proportionally for 2:1 split.
    push dword ptr [ebp + 0x10]
    push edi
    push 0
    call .Lorigin + (0x492e00 - PROBE_BASE)
    add esp, 12
    push eax
    lea eax, [VM_DIAG_P1]
    test ebx, ebx
    jz .Lrecord_vm_diag
    lea eax, [VM_DIAG_P2]
.Lrecord_vm_diag:
    mov ecx, dword ptr [0x984c90]
    mov dword ptr [eax], ecx
    mov ecx, dword ptr [0x984c34]
    mov dword ptr [eax + 4], ecx
    mov ecx, dword ptr [0x984b8c]
    mov dword ptr [eax + 8], ecx
    mov ecx, dword ptr [0x98f8dc]
    mov dword ptr [eax + 12], ecx
    mov ecx, dword ptr [0xa7606c]
    mov dword ptr [eax + 16], ecx
    mov ecx, dword ptr [0x9945e4]
    mov dword ptr [eax + 20], ecx
    mov ecx, dword ptr [0x9a0a48]
    mov dword ptr [eax + 24], ecx
    mov ecx, dword ptr [0x96f0a0]
    mov dword ptr [eax + 28], ecx
    pop eax
    inc dword ptr [RENDER_PROBE_DATA + ebx * 8]
    mov eax, dword ptr [VIEW_COUNT]
    mov dword ptr [RENDER_PROBE_DATA + ebx * 8 + 4], eax
    add dword ptr [RENDER_PROBE_DATA + 16], ebx
    lea edx, [ebx + 1]
    call .Ltag_submitted_view
    jmp .Lrestore
#else

.Lrender:
    # Preserve the original single view in menus, Campaign and remote matches.
    cmp dword ptr [esp + 4], 0
    jne .Loriginal_view
    cmp dword ptr [esp + 8], 0x98f948
    jne .Loriginal_view
    cmp byte ptr [0xa98aac], 0
    jne .Loriginal_view
    cmp dword ptr [0x9310f0], 2
    jne .Loriginal_view
    cmp dword ptr [P1_CONNECTION_STATE], 6
    jne .Loriginal_view
    cmp dword ptr [P2_CONNECTION_STATE], 6
    jne .Loriginal_view
    cmp dword ptr [0x1e02b0c], 4
    jne .Loriginal_view
    cmp dword ptr [VIEW_COUNT], 0
    jne .Loriginal_view
    mov eax, dword ptr [0x1e06e80]
    test eax, eax
    jz .Loriginal_view
    mov eax, dword ptr [eax + 0xc]
    test eax, eax
    jz .Loriginal_view
    cmp dword ptr [eax], 0x735f6f73       # "so_s"
    jne .Loriginal_view
    cmp dword ptr [eax + 4], 0x69767275   # "urvi"
    jne .Loriginal_view
    cmp dword ptr [eax + 8], 0x5f6c6176   # "val_"
    jne .Loriginal_view
    cmp dword ptr [0x1e06980], 0x1197d48 # Server slot 1 entity link
    jne .Loriginal_view
    mov eax, dword ptr [0x1197e54]       # Entity 1 + 0x10c
    cmp eax, 0x138ce0c
    jne .Loriginal_view
    cmp dword ptr [eax + 0x104], 1
    jne .Loriginal_view
    mov edx, dword ptr [esp + 8]
    cmp dword ptr [edx + 0x8], 1
    jl .Loriginal_view
    cmp dword ptr [edx + 0xc], 2
    jl .Loriginal_view

    push ebp
    mov ebp, esp
    push ebx
    push esi
    push edi
    mov ebx, eax

    # Each submission has separate storage. Divide the projection vertically
    # by the same fraction as the viewport, preserving horizontal coverage.
    mov esi, dword ptr [ebp + 0xc]
    mov edi, PRIMARY_VIEW
    mov ecx, WORLD_VIEW_BYTES / 4
    cld
    rep movsd
    mov esi, dword ptr [ebp + 0xc]
    mov edi, SECONDARY_VIEW
    mov ecx, WORLD_VIEW_BYTES / 4
    rep movsd
#if !ALTERNATE_VIEWS
    mov esi, dword ptr [ebp + 0xc]
    mov eax, dword ptr [esi + 0xc]
    shr eax, 1
    mov dword ptr [PRIMARY_VIEW + 0xc], eax
    add dword ptr [SECONDARY_VIEW + 4], eax
    sub dword ptr [SECONDARY_VIEW + 0xc], eax
    fild dword ptr [PRIMARY_VIEW + 0xc]
    fidiv dword ptr [esi + 0xc]
    fmul dword ptr [esi + 0x14]
    fstp dword ptr [PRIMARY_VIEW + 0x14]
    fild dword ptr [SECONDARY_VIEW + 0xc]
    fidiv dword ptr [esi + 0xc]
    fmul dword ptr [esi + 0x14]
    fstp dword ptr [SECONDARY_VIEW + 0x14]

    # The backend's optional rectangle otherwise inherits the split viewport.
    mov byte ptr [PRIMARY_VIEW + 0x4b20], 0
    mov byte ptr [SECONDARY_VIEW + 0x4b20], 0
#endif

    # Use the same eye-height and angle conversion that the engine uses for
    # its normal camera, but read the second server player's own state.
    mov eax, dword ptr [ebx + 0x1c]
    mov dword ptr [SECONDARY_VIEW + 0x18], eax
    mov eax, dword ptr [ebx + 0x20]
    mov dword ptr [SECONDARY_VIEW + 0x1c], eax
    fld dword ptr [ebx + 0x24]
    fadd dword ptr [ebx + 0x11c]
    fstp dword ptr [SECONDARY_VIEW + 0x20]
    lea eax, [ebx + 0x10c]
    push SECONDARY_VIEW + 0x24
    push eax
    call .Lorigin + (0x5281b0 - PROBE_BASE)
    add esp, 8

#if ALTERNATE_VIEWS
    # Keep one native world slot per frame and alternate its camera.
    mov ecx, dword ptr [RENDER_PROBE_DATA]
    cmp ecx, dword ptr [RENDER_PROBE_DATA + 8]
    ja .Lalternate_guest
    inc dword ptr [RENDER_PROBE_DATA]
    push dword ptr [ebp + 0x10]
    push PRIMARY_VIEW
    push 0
    call .Lorigin + (0x492e00 - PROBE_BASE)
    add esp, 12
    mov eax, dword ptr [VIEW_COUNT]
    mov dword ptr [RENDER_PROBE_DATA + 4], eax
    jmp .Lrestore
.Lalternate_guest:
    inc dword ptr [RENDER_PROBE_DATA + 8]
    push dword ptr [ebp + 0x10]
    push SECONDARY_VIEW
    push SECOND_VIEW_CLIENT
    call .Lorigin + (0x492e00 - PROBE_BASE)
    add esp, 12
    mov eax, dword ptr [VIEW_COUNT]
    mov dword ptr [RENDER_PROBE_DATA + 12], eax
    inc dword ptr [RENDER_PROBE_DATA + 16]
#else
    # Prepare the two backend rectangles before the first world submission.
    # Changing the second rectangle mid-frame makes SP wait for the renderer
    # to acknowledge a handoff that can only happen when this frame is issued.
    mov esi, PRIMARY_VIEW
    mov edi, FIRST_VIEW_RECTANGLE
    call .Lprepare_rectangle
    mov esi, SECONDARY_VIEW
    mov edi, SECOND_VIEW_RECTANGLE
    call .Lprepare_rectangle

    inc dword ptr [RENDER_PROBE_DATA]
    push dword ptr [ebp + 0x10]
    push PRIMARY_VIEW
    push 0
#if RESOLVE_SPLIT_VIEWS
    mov dword ptr [RENDER_PROBE_DATA + 44], 1
#endif
    call .Lorigin + (0x492e00 - PROBE_BASE)
#if RESOLVE_SPLIT_VIEWS
    mov dword ptr [RENDER_PROBE_DATA + 44], 0
#endif
    add esp, 12
    # The renderer reserves a world slot at 0x4f7f70. Keep the scene flags
    # passed by the game separate from the client's index.
    mov eax, dword ptr [VIEW_COUNT]
    mov dword ptr [RENDER_PROBE_DATA + 4], eax
    cmp eax, 1
    jne .Lrestore
    inc dword ptr [RENDER_PROBE_DATA + 8]
    push dword ptr [ebp + 0x10]
    push SECONDARY_VIEW
    push SECOND_VIEW_CLIENT
#if RESOLVE_SPLIT_VIEWS
    mov dword ptr [RENDER_PROBE_DATA + 44], 2
#endif
    call .Lorigin + (0x492e00 - PROBE_BASE)
#if RESOLVE_SPLIT_VIEWS
    mov dword ptr [RENDER_PROBE_DATA + 44], 0
#endif
    add esp, 12
    mov eax, dword ptr [VIEW_COUNT]
    mov dword ptr [RENDER_PROBE_DATA + 12], eax
    inc dword ptr [RENDER_PROBE_DATA + 16]
#if NATIVE_VIEW_PARTITION
    # The native backend starts its secondary-world loop at view index 1.
    # Publish the two prepared views in the categories that loop consumes.
    cmp eax, 2
    jne .Lrestore
    cmp dword ptr [0x21d35a8], 0
    jne .Lrestore
    mov eax, dword ptr [0x21ddf00]
    test eax, eax
    jz .Lrestore
    mov dword ptr [eax + 0x419c8], 1
    mov dword ptr [eax + 0x419cc], 1
    mov dword ptr [VIEW_COUNT], 1
    mov dword ptr [0x21d35a8], 1
    inc dword ptr [RENDER_PROBE_DATA + 104]
#endif
#endif
#endif
.Lrestore:
    pop edi
    pop esi
    pop ebx
    pop ebp
    ret

.Loriginal_view:
    jmp .Lorigin + (0x492e00 - PROBE_BASE)

.Lprepare_rectangle:
    sub esp, 16
    mov ecx, 0
.Lrectangle_component:
    fild dword ptr [esi + ecx * 4]
    fstp dword ptr [esp + ecx * 4]
    add ecx, 1
    cmp ecx, 4
    jb .Lrectangle_component
    mov eax, dword ptr [esp]
    cmp eax, dword ptr [edi]
    jne .Lwrite_rectangle
    mov eax, dword ptr [esp + 4]
    cmp eax, dword ptr [edi + 4]
    jne .Lwrite_rectangle
    mov eax, dword ptr [esp + 8]
    cmp eax, dword ptr [edi + 8]
    jne .Lwrite_rectangle
    mov eax, dword ptr [esp + 12]
    cmp eax, dword ptr [edi + 12]
    je .Lrectangle_done
.Lwrite_rectangle:
    call .Lorigin + (0x4e31b0 - PROBE_BASE)
    mov edx, esp
    push -1
    push 0x3f800000
    push 0x3f800000
    push 0
    push 0
    push dword ptr [edx + 12]
    push dword ptr [edx + 8]
    push dword ptr [edx + 4]
    push dword ptr [edx]
    push edi
    call .Lorigin + (0x431da0 - PROBE_BASE)
    add esp, 40
.Lrectangle_done:
    add esp, 16
    ret

#if COMPOSITE_VIEWS
.Ltag_submitted_view:
    cmp eax, 1
    jne .Ltag_done
    mov eax, dword ptr [0x21ddf00]
    call .Ltag_offset
    js .Ltag_done
    mov dword ptr [FRAME_TAGS + ecx], edx
.Ltag_done:
    ret

.Ltag_offset:
    mov ecx, 0
    cmp eax, 0x21ddf80
    je .Ltag_found
    mov ecx, 4
    cmp eax, 0x234ac80
    je .Ltag_found
    mov ecx, -1
.Ltag_found:
    test ecx, ecx
    ret
#endif

    .org RENDER_PROBE_ERROR_ENTRY, 0xcc
    # Record the renderer's rejected binding without changing its error path.
.Lresource_error:
    mov eax, dword ptr [esp]
    mov dword ptr [RENDER_PROBE_DATA + 20], eax
    mov eax, dword ptr [esp + 4]
    mov dword ptr [RENDER_PROBE_DATA + 24], eax
    mov eax, dword ptr [esp + 8]
    mov dword ptr [RENDER_PROBE_DATA + 28], eax
    inc dword ptr [RENDER_PROBE_DATA + 32]
    mov ecx, dword ptr [eax * 4 + 0x21d352c]
    jmp .Lorigin + (0x4764fb - PROBE_BASE)


#if RESOLVE_SPLIT_VIEWS
    .org RENDER_PROBE_RESOLVE_ENTRY, 0xcc
    .equ VIEW_TARGET, 0x980
    .equ RESOLVED_SCENE, 4
    .equ DEFAULT_TARGET, 16
    .equ SCENE_TARGET, 0x24bf4d0

.Lresolve_split_views:
    # Initialize the destination when the queued view is created, before
    # either the world pass or the postprocessing pass reads the target.
    mov dword ptr [ebx + VIEW_TARGET], DEFAULT_TARGET
    pushfd
    cmp dword ptr [RENDER_PROBE_DATA + 44], 0
    je .Lfinish_view_setup
    cmp dword ptr [SCENE_TARGET], 0
    je .Lfinish_view_setup
    cmp dword ptr [SCENE_TARGET + 4], 0
    je .Lfinish_view_setup
    push eax
    mov eax, dword ptr [SCENE_TARGET]
    mov dword ptr [ebx + VIEW_TARGET], RESOLVED_SCENE
    mov dword ptr [RENDER_PROBE_DATA + 40], eax
    cmp dword ptr [RENDER_PROBE_DATA + 44], 2
    jne .Lcount_first_resolved_target
    inc dword ptr [RENDER_PROBE_DATA + 36]
    jmp .Lresolved_target_counted
.Lcount_first_resolved_target:
    inc dword ptr [RENDER_PROBE_DATA + 80]
.Lresolved_target_counted:
    pop eax
.Lfinish_view_setup:
    popfd
    jmp .Lorigin + (0x6843e8 - PROBE_BASE)

    .org RENDER_PROBE_BINDING_TRACE_ENTRY, 0xcc
.Ltrace_bindings:
    # The sole type-5 texture binder calls from 0x686faa. Capture the
    # material and pass before the renderer enters its original error path.
    cmp dword ptr [esp], 0x686faa
    jne .Lreturn_from_trace
    push eax
    push edx
    mov eax, dword ptr [esp + 68]
    mov dword ptr [RENDER_PROBE_DATA + 48], eax
    mov edx, dword ptr [esp + 52]
    mov eax, dword ptr [edx + 0xe8]
    mov dword ptr [RENDER_PROBE_DATA + 52], eax
    mov eax, dword ptr [edx + 0xf0]
    mov dword ptr [RENDER_PROBE_DATA + 56], eax
    mov eax, dword ptr [edx + 0xf8]
    mov dword ptr [RENDER_PROBE_DATA + 60], eax
    mov eax, dword ptr [0x25d6e00]
    mov dword ptr [RENDER_PROBE_DATA + 64], eax
    mov edx, dword ptr [esp + 12]
    mov eax, dword ptr [edx + 0x1368]
    mov dword ptr [RENDER_PROBE_DATA + 68], eax
    pop edx
    pop eax
.Lreturn_from_trace:
    jmp .Lresource_error
#endif

#if RESOLVE_SPLIT_VIEWS || COMPOSITE_VIEWS
    .org RENDER_PROBE_PRESENT_ENTRY, 0xcc
.Lpresent_result:
    mov dword ptr [ebp - 0x14], eax
    mov dword ptr [ebp - 4], -1
    pushfd
    test eax, eax
    js .Lafter_present_trace
#if COMPOSITE_VIEWS
    cmp dword ptr [FRAME_TRACE], 0
    jne .Lafter_present_trace
    inc dword ptr [PRESENTED_PAIRS]
#else
    push ecx
    mov ecx, dword ptr [RENDER_PROBE_DATA + 36]
    cmp ecx, dword ptr [RENDER_PROBE_DATA + 84]
    je .Lpresent_counted
    mov dword ptr [RENDER_PROBE_DATA + 84], ecx
    inc dword ptr [RENDER_PROBE_DATA + 72]
.Lpresent_counted:
    pop ecx
#endif
.Lafter_present_trace:
    popfd
    jmp .Lorigin + (0x691f04 - PROBE_BASE)
    .org RENDER_PROBE_POSTFX_ENTRY, 0xcc
.Lrestore_scene_binding:
    # The world has been drawn. The following native 2D command buffer
    # can sample the resolved scene, but its freshly initialized source
    # state no longer carries that image. Use the same two texture slots
    # as the engine's native world postprocessing setup at 0x4a0baa.
    add esp, 0x38
    pushfd
    pushad
#if COMPOSITE_VIEWS
    # The native graphics thread clears its backend pointer after drawing
    # and before Present. Carry the identity of the camera it just drew.
    mov dword ptr [PENDING_CAMERA], 0
    mov eax, dword ptr [0x25d6e00]
    call .Ltag_offset
    js .Ldraw_2d_commands
    mov ecx, dword ptr [FRAME_TAGS + ecx]
    mov dword ptr [PENDING_CAMERA], ecx
#else
    cmp byte ptr [0xa98aac], 0
    jne .Ldraw_2d_commands
    cmp dword ptr [0x9310f0], 2
    jne .Ldraw_2d_commands
    mov eax, dword ptr [0x25d6e00]
#if NATIVE_VIEW_PARTITION
    cmp dword ptr [eax + 0x419c8], 1
    jne .Ldraw_2d_commands
    cmp dword ptr [eax + 0x419cc], 1
#else
    cmp dword ptr [eax + 0x419c8], 2
    jne .Ldraw_2d_commands
    cmp dword ptr [eax + 0x419cc], 0
#endif
    jne .Ldraw_2d_commands
    mov eax, dword ptr [eax + 0x419d4]
    cmp dword ptr [eax + 0xf50 + VIEW_TARGET], RESOLVED_SCENE
    jne .Ldraw_2d_commands
    cmp dword ptr [0x882c28], 0x2802f60
    jne .Ldraw_2d_commands
    mov eax, dword ptr [SCENE_TARGET]
    test eax, eax
    jz .Ldraw_2d_commands
    cmp dword ptr [0x28042c8], 0
    jne .Ldraw_2d_commands
    mov dword ptr [0x28042c8], eax
    cmp dword ptr [0x28042c0], 0
    jne .Lcount_postfx_binding
    mov dword ptr [0x28042c0], eax
.Lcount_postfx_binding:
    inc dword ptr [RENDER_PROBE_DATA + 76]
#endif
.Ldraw_2d_commands:
    popad
    popfd
    call .Lorigin + (0x463820 - PROBE_BASE)
    jmp .Lorigin + (0x4e0b67 - PROBE_BASE)
#endif

#if CAPTURE_SPLIT_FRAMES || COMPOSITE_VIEWS
    .org RENDER_PROBE_CAPTURE_ENTRY, 0xcc
.Lcapture_before_present:
#if CAPTURE_SPLIT_FRAMES
    jmp .Lcapture_if_ready
.Lkernel32:
    .asciz "kernel32.dll"
.Lload_system_library:
    .asciz "LoadLibraryExA"
.Ld3dx:
    .asciz "d3dx9_43.dll"
.Lsave_surface:
    .asciz "D3DXSaveSurfaceToFileA"
.Learly_image:
    .asciz "resistance-descent.bmp"
.Llate_image:
    .asciz "resistance-landing.bmp"
    .equ KERNEL32_NAME, PROBE_BASE + .Lkernel32 - .Lorigin
    .equ LOAD_SYSTEM_LIBRARY_NAME, PROBE_BASE + .Lload_system_library - .Lorigin
    .equ D3DX_NAME, PROBE_BASE + .Ld3dx - .Lorigin
    .equ SAVE_SURFACE_NAME, PROBE_BASE + .Lsave_surface - .Lorigin
    .equ EARLY_IMAGE_NAME, PROBE_BASE + .Learly_image - .Lorigin
    .equ LATE_IMAGE_NAME, PROBE_BASE + .Llate_image - .Lorigin
#if COMPOSITE_VIEWS
.Lactive_image:
    .asciz "resistance-active.bmp"
    .equ ACTIVE_IMAGE_NAME, PROBE_BASE + .Lactive_image - .Lorigin
#endif
.Lcapture_if_ready:
#endif
    mov eax, dword ptr [eax + 0x21d05fc]
    pushfd
    pushad
#if COMPOSITE_VIEWS
    mov ebx, eax
    xor ecx, ecx
    xchg ecx, dword ptr [PENDING_CAMERA]
    push FRAME_TRACE
    push ecx
    push dword ptr [0x21cd928]
    push ebx
    mov eax, COMPOSITOR_ADDRESS
    call eax
    add esp, 16
    cmp dword ptr [FRAME_TRACE], 2      # skip_present (Camera 0 waiting for Camera 1)?
    jne .Lcontinue_present_capture
    popad
    popfd
    mov dword ptr [ebp - 0x14], 0       # S_OK
    mov dword ptr [ebp - 4], -1         # Close SEH state identically to 0x691efd
    jmp .Lorigin + (0x691f25 - PROBE_BASE)
.Lcontinue_present_capture:
#endif
#if CAPTURE_SPLIT_FRAMES
#if COMPOSITE_VIEWS
    cmp dword ptr [FRAME_TRACE], 0
    jne .Lpresent_native
    mov ecx, dword ptr [COMPOSITE_COUNT]
#else
    mov ecx, dword ptr [RENDER_PROBE_DATA + 36]
    cmp ecx, dword ptr [RENDER_PROBE_DATA + 84]
    je .Lpresent_native
    mov ebx, eax
#endif
    mov edi, RENDER_PROBE_DATA + 88
    lea esi, [EARLY_IMAGE_NAME]
    cmp ecx, 36
    jb .Lpresent_native
    cmp dword ptr [edi], 0
    je .Lcapture_frame
    # Read the second frame after the landing starts, even if the later model
    # passes still fail before reaching the controllable part of the match.
    cmp dword ptr [0x1e06e88], 2100
    jb .Lpresent_native
    add edi, 8
    cmp dword ptr [edi], 0
#if COMPOSITE_VIEWS
    lea esi, [LATE_IMAGE_NAME]
    je .Lcapture_frame
#if INDEPENDENT_INPUT_PROBE
    cmp dword ptr [0x1e06e88], 13300
#else
    cmp dword ptr [0x1e06e88], 8500
#endif
    jb .Lpresent_native
    mov edi, ACTIVE_CAPTURE
    lea esi, [ACTIVE_IMAGE_NAME]
    cmp dword ptr [edi], 0
    jne .Lpresent_native
#else
    jne .Lpresent_native
    lea esi, [LATE_IMAGE_NAME]
#endif
.Lcapture_frame:
    # The swap chain still owns the whole back buffer before Present.
    # Save one image during descent and one around the landing.
    mov dword ptr [edi], ecx
    mov dword ptr [edi + 4], 0x80004005
    lea edx, [KERNEL32_NAME]
    push edx
    call dword ptr [0x7e21e8]
    test eax, eax
    jz .Lpresent_native
    lea edx, [LOAD_SYSTEM_LIBRARY_NAME]
    push edx
    push eax
    call dword ptr [0x7e228c]
    test eax, eax
    jz .Lpresent_native
    push 0x800                        # LOAD_LIBRARY_SEARCH_SYSTEM32
    push 0
    lea edx, [D3DX_NAME]
    push edx
    call eax
    test eax, eax
    jz .Lpresent_native
    lea edx, [SAVE_SURFACE_NAME]
    push edx
    push eax
    call dword ptr [0x7e228c]
    test eax, eax
    jz .Lpresent_native
    mov ebp, eax
    push 0
    push esp                          # IDirect3DSurface9**
    push 0                             # D3DBACKBUFFER_TYPE_MONO
    push 0
    push ebx
    mov eax, dword ptr [ebx]
    call dword ptr [eax + 0x14]        # IDirect3DSwapChain9::GetBackBuffer
    pop ebx
    mov dword ptr [edi + 4], eax
    test eax, eax
    js .Lpresent_native
    test ebx, ebx
    jz .Lpresent_native
    push 0
    push 0
    push ebx
    push 0                             # D3DXIFF_BMP
    push esi
    call ebp
    mov dword ptr [edi + 4], eax
    push ebx
    mov eax, dword ptr [ebx]
    call dword ptr [eax + 8]           # IDirect3DSurface9::Release
.Lpresent_native:
#endif
    popad
    popfd
    jmp .Lorigin + (0x691ee8 - PROBE_BASE)
#endif
#if COMPOSITE_VIEWS
    .org RENDER_PROBE_FRAME_ENTRY, 0xcc
.Lclear_frame_tag:
    mov dword ptr [eax + 0x41948], ebx
    pushfd
    push ecx
    call .Ltag_offset
    js .Lframe_tag_cleared
    mov dword ptr [FRAME_TAGS + ecx], 0
.Lframe_tag_cleared:
    pop ecx
    popfd
    jmp .Lorigin + (0x47c69b - PROBE_BASE)

    .org CAMERA_SCOPE_ENTRY, 0xcc
.Ldraw_scoped_frame:
    # Only this outer frame call may install a scoped player state.
    mov dword ptr [CAMERA_SCOPE], -1
    call .Lorigin + (0x57f580 - PROBE_BASE)
    pushfd
    pushad
    call .Lrestore_hud_aspect
    xor eax, eax
    xchg eax, dword ptr [CAMERA_SCOPE]
    dec eax
    cmp eax, 1
    ja .Lframe_done
    cmp eax, 1
    jne .Lrestore_primary_view
    call .Lswap_guest_view
.Lrestore_primary_view:
    mov eax, dword ptr [PREDICTED_ENT_SAVE]
    mov dword ptr [0x98f8dc], eax
    mov eax, dword ptr [SAVED_SCENE_OWNER]
    mov dword ptr [SCENE_OWNER], eax
    cmp dword ptr [P1_FASTPATH_FLAG], 0
    jne .Lframe_done
    mov esi, CAMERA_STATE_SAVE
    mov edi, PREDICTED_STATE
    mov ecx, NATIVE_PLAYER_STATE_BYTES / 4
    cld
    rep movsd
.Lframe_done:
    mov dword ptr [P1_FASTPATH_FLAG], 0
    popad
    popfd
    ret

    .org CAMERA_SELECT_ENTRY, 0xcc
.Lselect_camera:
    # This instruction follows snapshot/prediction processing and precedes
    # player effects, camera transforms, viewmodel and scene submission.
    pushfd
    pushad
    call .Lis_ui_active
    test eax, eax
    jnz .Lcamera_selected
    cmp dword ptr [CAMERA_SCOPE], -1
    jne .Lcamera_selected
    test ebp, ebp
    jne .Lcamera_selected
    cmp byte ptr [0xa98aac], 0
    jne .Lcamera_selected
    cmp dword ptr [0x9310f0], 2
    jne .Lcamera_selected
    cmp dword ptr [P1_CONNECTION_STATE], 6
    jne .Lcamera_selected
    cmp dword ptr [P2_CONNECTION_STATE], 6
    jne .Lcamera_selected
    cmp dword ptr [0x1e02b0c], 4
    jne .Lcamera_selected
    mov eax, dword ptr [0x1e06e80]
    test eax, eax
    jz .Lcamera_selected
    mov eax, dword ptr [eax + 0xc]
    test eax, eax
    jz .Lcamera_selected
    cmp dword ptr [eax], 0x735f6f73
    jne .Lcamera_selected
    cmp dword ptr [eax + 4], 0x69767275
    jne .Lcamera_selected
    cmp dword ptr [eax + 8], 0x5f6c6176
    jne .Lcamera_selected
    cmp dword ptr [0x1e06980], 0x1197d48
    jne .Lcamera_selected
    cmp dword ptr [0x1197be4], SERVER_STATE_P1
    jne .Lcamera_selected
    cmp dword ptr [0x1197e54], SERVER_STATE_P2
    jne .Lcamera_selected
    cmp dword ptr [SERVER_STATE_P1 + PLAYER_NUMBER], 0
    jne .Lcamera_selected
    cmp dword ptr [GUEST_SNAPSHOT_READY], 1
    jne .Lcamera_selected
    cmp dword ptr [GUEST_SNAPSHOT + PLAYER_NUMBER], 1
    jne .Lcamera_selected

    # Configure uncapped FPS, frametime guard & zero-ping close-range hitboxes
    call .Lsplit_setup_timing
    mov eax, dword ptr [RENDER_PROBE_DATA]
    xor ebx, ebx
    cmp eax, dword ptr [RENDER_PROBE_DATA + 8]
    seta bl
    mov eax, dword ptr [PREDICTED_STATE + PLAYER_NUMBER]
    mov dword ptr [PREVIOUS_PREDICTED_OWNER], eax
    mov dword ptr [P1_FASTPATH_FLAG], 0
    test ebx, ebx
    jnz .Lsave_and_swap_guest
    # Zero-copy fast path for P1 when PREDICTED_STATE already belongs to P1 (saves 88 KB/frame!).
    cmp dword ptr [PREVIOUS_PREDICTED_OWNER], 0
    jne .Lsave_and_install_p1
    mov dword ptr [P1_FASTPATH_FLAG], 1
    jmp .Linstall_scene_owner
.Lsave_and_install_p1:
    mov esi, PREDICTED_STATE
    mov edi, CAMERA_STATE_SAVE
    mov ecx, NATIVE_PLAYER_STATE_BYTES / 4
    cld
    rep movsd
    mov esi, SERVER_STATE_P1
    jmp .Linstall_camera_state
.Lsave_and_swap_guest:
    mov esi, PREDICTED_STATE
    mov edi, CAMERA_STATE_SAVE
    mov ecx, NATIVE_PLAYER_STATE_BYTES / 4
    cld
    rep movsd
    call .Lswap_guest_view
    mov esi, GUEST_SNAPSHOT
    mov eax, dword ptr [esi]
    mov dword ptr [GUEST_RENDERED_COMMAND], eax
.Linstall_camera_state:
    mov edi, PREDICTED_STATE
    mov ecx, NATIVE_PLAYER_STATE_BYTES / 4
    cld
    rep movsd
    test ebx, ebx
    jz .Linstall_scene_owner
    call .Loverlay_p2_aim
.Linstall_scene_owner:
    call .Lfinalize_guest_viewmodel
    inc dword ptr [CAMERA_APPLICATIONS + ebx * 4]
    mov eax, dword ptr [SCENE_OWNER]
    mov dword ptr [SAVED_SCENE_OWNER], eax
    mov dword ptr [SCENE_OWNER], ebx
    inc ebx
    mov dword ptr [CAMERA_SCOPE], ebx
    call .Lapply_hud_aspect
.Lcamera_selected:
    popad
    popfd
    mov eax, dword ptr [0x984c90]
    jmp .Lorigin + (0x42c4a0 - PROBE_BASE)

    .org CAMERA_VIEWER_ENTRY, 0xcc
.Lscene_viewer:
    mov eax, dword ptr [CAMERA_SCOPE]
    dec eax
    cmp eax, 1
    ja .Lscene_viewer_native
    ret
.Lscene_viewer_native:
    jmp .Lorigin + (0x55bde0 - PROBE_BASE)

    .org CAMERA_EFFECTS_ENTRY, 0xcc
.Lscene_effects:
    # The queued scene objects also carry per-viewer exclusion flags.
    push eax
    mov eax, dword ptr [CAMERA_SCOPE]
    dec eax
    cmp eax, 1
    ja .Lscene_effects_native
    mov dword ptr [esp + 8], eax
.Lscene_effects_native:
    pop eax
    jmp .Lorigin + (0x4faea0 - PROBE_BASE)

    .org CAMERA_LISTENER_ENTRY, 0xcc
.Lupdate_sound_listener:
    # Dual-camera 3D spatial audio: Camera 1 updates stock listener[0];
    # Camera 2 updates isolated GUEST_LISTENER so both cameras hear 3D audio cleanly.
    cmp dword ptr [CAMERA_SCOPE], 2
    je .Lupdate_guest_listener
    cmp dword ptr [CAMERA_SCOPE], 1
    jne .Lcheck_listener_active
    inc dword ptr [PRIMARY_LISTENER_UPDATES]
    jmp .Lorigin + (0x4a1830 - PROBE_BASE)
.Lcheck_listener_active:
    cmp dword ptr [0x9310f0], 2
    jne .Lclear_guest_listener
    cmp dword ptr [P2_CONNECTION_STATE], 6
    je .Lkeep_guest_listener
.Lclear_guest_listener:
    mov byte ptr [GUEST_LISTENER + 0x38], 0
.Lkeep_guest_listener:
    jmp .Lorigin + (0x4a1830 - PROBE_BASE)
.Lupdate_guest_listener:
    pushad
    push dword ptr [esp + 48]            # viewaxis (arg4 = 0x98f96c)
    push dword ptr [esp + 48]            # vieworg  (arg3 = 0x98f960)
    push GUEST_LISTENER
    push 0                               # mode 0: updateGuestListener
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    popad
    inc dword ptr [GUEST_LISTENER_SKIPS]
    ret

    .org COMPOSITOR_SHUTDOWN_ENTRY, 0xcc
.Lrelease_compositor_targets:
    # This routine is shared by native device reset and renderer shutdown.
    pushad
    push FRAME_TRACE
    push 0
    push 0
    push 0
    mov eax, COMPOSITOR_ADDRESS
    call eax
    add esp, 16
    popad
    push esi
    push edi
    xor edi, edi
    cmp dword ptr [0x21d05f4], edi
    jmp .Lorigin + (0x67a56a - PROBE_BASE)

    .org SCRIPT_SPLIT_SCREEN_ENTRY, 0xcc
.Lscript_split_screen:
    # Survival's spawn script uses this predicate to select its second start.
    # It runs before both clients reach the active render state.
    call .Llocal_survival_split
    test eax, eax
    jz .Lscript_split_stock
    cmp dword ptr [LOCAL_SPLIT_SCRIPT_CALLS], 0
    jne .Lscript_split_count
    mov eax, dword ptr [0x1e06e88]
    mov dword ptr [FIRST_LOCAL_SPLIT_SCRIPT_TIME], eax
.Lscript_split_count:
    inc dword ptr [LOCAL_SPLIT_SCRIPT_CALLS]
    push 1
    call .Lorigin + (0x42de20 - PROBE_BASE)
    pop ecx
    ret
.Lscript_split_stock:
    jmp .Lorigin + (0x5dea10 - PROBE_BASE)

.Llocal_survival_split:
    cmp byte ptr [0xa98aac], 0
    jne .Lother_mode
    cmp dword ptr [0x9310f0], 2
    jne .Lother_mode
    mov eax, dword ptr [0x1e06e80]
    test eax, eax
    jz .Lother_mode
    mov eax, dword ptr [eax + 0xc]
    test eax, eax
    jz .Lother_mode
    cmp dword ptr [eax], 0x735f6f73       # "so_s"
    jne .Lother_mode
    cmp dword ptr [eax + 4], 0x69767275   # "urvi"
    jne .Lother_mode
    cmp dword ptr [eax + 8], 0x5f6c6176   # "val_"
    sete al
    movzx eax, al
    ret
.Lother_mode:
    xor eax, eax
    ret

    .equ DELTA_PRIMARY_NAME, PROBE_BASE + 0xfb0
    .equ DELTA_GUEST_NAME, PROBE_BASE + 0xfd0

    .org SURVIVAL_PRECACHE_ENTRY, 0xcc
.Lsurvival_precache:
    push dword ptr [esp + 4]
    call .Lorigin + (0x4c6f00 - PROBE_BASE)
    add esp, 4
    push eax
    call .Llocal_survival_split
    test eax, eax
    jz .Lprecache_done
    mov ecx, dword ptr [esp + 8]
    mov edx, DELTA_PRIMARY_NAME
    call .Lmodel_name_matches
    test al, al
    jz .Lprecache_done

    # Ask the asset database for a loaded XModel without its default fallback.
    mov dword ptr [GUEST_BODY_INDEX], 0
    push 0
    push DELTA_GUEST_NAME
    push 4
    call .Lorigin + (0x4ff000 - PROBE_BASE)
    add esp, 12
    test eax, eax
    jz .Lprecache_done
    push DELTA_GUEST_NAME
    call .Lorigin + (0x4c6f00 - PROBE_BASE)
    add esp, 4
    mov dword ptr [GUEST_BODY_INDEX], eax
.Lprecache_done:
    pop eax
    ret

    .org SURVIVAL_BODY_ENTRY, 0xcc
.Lsurvival_body:
    # Only the second native player entity uses the alternate Delta body.
    cmp dword ptr [esp + 4], 0x1197d48
    jne .Lnative_setmodel
    cmp dword ptr [0x1197e54], 0
    je .Lnative_setmodel
    call .Llocal_survival_split
    test eax, eax
    jz .Lnative_setmodel
    mov ecx, dword ptr [esp + 8]
    mov edx, DELTA_PRIMARY_NAME
    call .Lmodel_name_matches
    test al, al
    jz .Lnative_setmodel

    # Validate the current map's model table before reusing its cached index.
    mov eax, dword ptr [GUEST_BODY_INDEX]
    test eax, eax
    jz .Lnative_setmodel
    mov eax, dword ptr [0x13c0220 + 4 * eax]
    test eax, eax
    jz .Lnative_setmodel
    mov ecx, dword ptr [eax]
    mov edx, DELTA_GUEST_NAME
    call .Lmodel_name_matches
    test al, al
    jz .Lnative_setmodel
    mov dword ptr [esp + 8], DELTA_GUEST_NAME
.Lnative_setmodel:
    jmp .Lorigin + (0x47ee60 - PROBE_BASE)

.Lmodel_name_matches:
    mov al, byte ptr [ecx]
    cmp al, byte ptr [edx]
    jne .Ldifferent_model_name
    inc ecx
    inc edx
    test al, al
    jne .Lmodel_name_matches
    mov al, 1
    ret
.Ldifferent_model_name:
    xor eax, eax
    ret

    .equ GUEST_BODY_INDEX, RENDER_PROBE_DATA + 220
    .org 0xfb0, 0xcc
    .asciz "mp_body_delta_elite_assault_bb"
    .org 0xfd0, 0xcc
    .asciz "body_delta_elite_assault_ab"

    .org PRIMARY_PREDICTION_ENTRY, 0xcc
.Lpredict_local_player:
    # The PC prediction function advances a single CG playerState. Running
    # it with the guest's command history applies that history to P1.
    cmp byte ptr [0xa98aac], 0
    jne .Lnative_prediction
    cmp dword ptr [0x9310f0], 2
    jne .Lnative_prediction
    test ebx, ebx
    jz .Lprimary_prediction
    cmp ebx, 1
    jne .Lnative_prediction
    call .Llocal_survival_split
    test eax, eax
    jz .Lnative_prediction
    inc dword ptr [RENDER_PROBE_DATA + 224]
    xor eax, eax
    ret
.Lprimary_prediction:
    # Snapshot handling can leave the guest in the singleton CG playerState.
    # Seed the stock P1 prediction from its own native authoritative state.
    cmp dword ptr [PREDICTED_STATE + PLAYER_NUMBER], 1
    jne .Lnative_prediction
    call .Lvalidated_guest_state
    test eax, eax
    jz .Lnative_prediction
    push esi
    push edi
    mov esi, SERVER_STATE_P1
    mov edi, PREDICTED_STATE
    mov ecx, NATIVE_PLAYER_STATE_BYTES / 4
    cld
    rep movsd
    pop edi
    pop esi
    mov dword ptr [SCENE_OWNER], 0
.Lnative_prediction:
    jmp .Lorigin + (0x56b960 - PROBE_BASE)

    .org PRIMARY_POST_PREDICTION_ENTRY, 0xcc
.Lpublish_local_player_state:
    cmp dword ptr [esp + 4], 1
    jne .Lnative_post_prediction
    call .Llocal_survival_split
    test eax, eax
    jz .Lnative_post_prediction
    call .Lvalidated_guest_state
    test eax, eax
    jz .Lpost_prediction_done
    # Publish J2's client snapshot independently of the camera cadence.
    # The native server state remains owned by simulation.
    push esi
    push edi
    mov esi, eax
    mov eax, dword ptr [esi]
    cmp dword ptr [GUEST_SNAPSHOT_READY], 0
    je .Lreset_guest_view
    cmp eax, dword ptr [GUEST_SNAPSHOT]
    jae .Lcopy_guest_snapshot
.Lreset_guest_view:
    mov edi, GUEST_VIEW
    xor eax, eax
    mov ecx, GUEST_VIEW_STATE_BYTES / 4
    cld
    rep stosd
    # Match CG_Init cpose_t defaults for guest viewModelPose[0..1].
    mov byte ptr [GUEST_VIEW + 0x150 + 2], 0x10
    mov byte ptr [GUEST_VIEW + 0x1b0 + 2], 0x10
.Lcopy_guest_snapshot:
    # Skip redundant 44KB memcpy when P2's server commandTime hasn't changed since last frame
    cmp dword ptr [GUEST_SNAPSHOT_READY], 0
    je .Ldo_copy_guest_snapshot
    cmp eax, dword ptr [GUEST_SNAPSHOT]
    je .Lskip_copy_guest_snapshot
.Ldo_copy_guest_snapshot:
    mov edi, GUEST_SNAPSHOT
    mov ecx, NATIVE_PLAYER_STATE_BYTES / 4
    cld
    rep movsd
    mov dword ptr [GUEST_SNAPSHOT_READY], 1
    push GUEST_SNAPSHOT
    push 1
    call .Lorigin + (0x43d4e0 - PROBE_BASE)
    add esp, 8
.Lskip_copy_guest_snapshot:
    pop edi
    pop esi
    inc dword ptr [RENDER_PROBE_DATA + 228]
    ret
.Lpost_prediction_done:
    mov dword ptr [GUEST_SNAPSHOT_READY], 0
    ret
.Lnative_post_prediction:
    jmp .Lorigin + (0x4b8e70 - PROBE_BASE)

.Lvalidated_guest_state:
    call .Llocal_survival_split
    test eax, eax
    jz .Lunbound_guest
    cmp dword ptr [0x1e02b0c], 4         # Server client 1 is active.
    jne .Lunbound_guest
    cmp dword ptr [0x1e06980], 0x1197d48 # Server client 1's entity.
    jne .Lunbound_guest
    cmp dword ptr [0x1197be4], SERVER_STATE_P1
    jne .Lunbound_guest
    cmp dword ptr [SERVER_STATE_P1 + PLAYER_NUMBER], 0
    jne .Lunbound_guest
    mov eax, dword ptr [0x1197e54]
    cmp eax, SERVER_STATE_P2
    jne .Lunbound_guest
    cmp dword ptr [eax + PLAYER_NUMBER], 1
    jne .Lunbound_guest
    ret
.Lunbound_guest:
    xor eax, eax
    ret

.Lswap_guest_view:
    # Isolate graphics-only client state per player: ADS/zoom/FOV transitions,
    # prediction correction, damage flash + viewDamage arcs, gun axis/origin/sway,
    # and viewModelPose[0..1]. Intentionally keep cached viewmodel handles
    # (0x9945d0..dc) reflecting the singleton DObj so CG_UpdateViewmodel auto-rebuilds.
    # Total: 268 dwords = 0x430 bytes (< 0x5f0).
    mov edi, GUEST_VIEW
    mov esi, 0x98f8e0
    mov ecx, 1
    call .Lswap_view_words
    mov esi, 0x98f90c
    mov ecx, 7
    call .Lswap_view_words
    mov esi, 0x98f92c
    mov ecx, 4
    call .Lswap_view_words
    mov esi, 0x98f9ac
    mov ecx, 4
    call .Lswap_view_words
    mov esi, 0x994468
    mov ecx, 1
    call .Lswap_view_words
    mov esi, 0x9944b4
    mov ecx, 9
    call .Lswap_view_words
    mov esi, 0x9944d8
    mov ecx, 16
    call .Lswap_view_words
    mov esi, 0x9945e4
    mov ecx, 1
    call .Lswap_view_words
    mov esi, 0x9945f0
    mov ecx, 1
    call .Lswap_view_words
    mov esi, 0x994ff4
    mov ecx, 40
    call .Lswap_view_words
    mov esi, 0x9a0a38
    mov ecx, 48
    call .Lswap_view_words
    mov esi, 0x9a1930
    mov ecx, 2
    call .Lswap_view_words
    mov esi, 0x9a1afc
    mov ecx, 130
    call .Lswap_view_words
    mov esi, 0x9a1d54
    mov ecx, 4
.Lswap_view_words:
    mov eax, dword ptr [edi]
    mov edx, dword ptr [esi]
    mov dword ptr [esi], eax
    mov dword ptr [edi], edx
    add esi, 4
    add edi, 4
    dec ecx
    jnz .Lswap_view_words
    ret

.Lframe_guest_input:
    # ESI points to the guest's private command, never J1's history.
    push SERVER_STATE_P2
    call .Lorigin + (0x4d4a70 - PROBE_BASE)
    add esp, 4
    mov dword ptr [esi + 0x14], eax
    # Integrate aim using the interval between publications. The server
    # may consume multiple commands in one tick.
    xor ecx, ecx
    mov eax, dword ptr [P2_CLIENT + 0x1070]
    test eax, eax
    jz .Linput_with_elapsed
    and eax, 63
    shl eax, 6
    mov ecx, dword ptr [esi]
    sub ecx, dword ptr [P2_CLIENT + eax + 0x70]
    jnc .Linput_with_elapsed
    xor ecx, ecx
.Linput_with_elapsed:
    push SERVER_STATE_P2 + 0x234
    call .Lis_ui_active
    shl eax, 1
#if INDEPENDENT_INPUT_PROBE
    or eax, 1
#endif
#if MENU_DATA_ADDRESS
    or eax, 4
#endif
    push eax
    push ecx
#if MENU_DATA_ADDRESS
    push dword ptr [MENU_DATA_ADDRESS + 40]
#else
    push 0
#endif
    push GUEST_INPUT_STATE
    push SERVER_STATE_P2 + 0x60
    push P2_CLIENT + 0x58
    push esi
    mov eax, GUEST_INPUT_ADDRESS
    call eax
    add esp, 32
    ret

.Lapply_hud_aspect:
    # Keep UI / pause screens unscaled; compensate 2:1 vertical stretch only for live HUD.
    # ScreenPlacement is EXACTLY 0x6C bytes (27 dwords) — 0xB4DCFC is safeArea_horizontal!
    call .Lis_ui_active
    test eax, eax
    jnz .Lhud_aspect_done
    cmp dword ptr [SCRPLACE_SAVED_FLAG], 0
    jne .Lhud_aspect_done
    mov esi, 0xb4dc90
    mov edi, SCRPLACE_VIEW_SAVE
    mov ecx, 0x6c / 4
    cld
    rep movsd
    mov esi, 0xb4dd70
    mov edi, SCRPLACE_FULL_SAVE
    mov ecx, 0x6c / 4
    rep movsd
    mov dword ptr [SCRPLACE_SAVED_FLAG], 1
    mov esi, 0xb4dc90
    xor ebx, ebx
    call .Lscale_scrplace_struct
    mov esi, 0xb4dd70
    mov ebx, 1
    call .Lscale_scrplace_struct
.Lhud_aspect_done:
    ret

.Lscale_scrplace_struct:
    pushad
    push 0
    push ebx                             # isFullPlacement (0=View, 1=Full)
    push esi
    push 4                               # mode 4: applyUniversalSplitHud
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    popad
    ret

.Lframe_primary_gamepad:
    # Overlay native Xbox & PlayStation controller input onto P1 in Menus, Solo, Campaign, and Split Screen.
    mov edi, P2_CLIENT - 0xBE5C          # P1_CLIENT
    xor ecx, ecx
    mov eax, dword ptr [edi + 0x1070]
    test eax, eax
    jz .Lp1_no_cmd
    and eax, 63
    shl eax, 6
    lea esi, [edi + eax + 0x70]          # Latest P1 command just published by 0x57E5B0
    mov ecx, dword ptr [0xa98acc]        # Engine frame input msec
    jmp .Lp1_build_flags
.Lp1_no_cmd:
    xor esi, esi
    mov ecx, 16
.Lp1_build_flags:
    call .Lis_ui_active
    shl eax, 1                           # bit 1 = uiOpen
    or eax, 0x80000000                   # bit 31 = P1 native gamepad mode
    cmp dword ptr [0x9310f0], 2
    jne .Lp1_call_pad
    or eax, 8                            # bit 3 = splitActive (avoid stealing P2's pad)
.Lp1_call_pad:
    push SERVER_STATE_P1 + 0x234
    push eax
    push ecx
#if MENU_DATA_ADDRESS
    push dword ptr [MENU_DATA_ADDRESS + 40]
#else
    push 0
#endif
    push GUEST_INPUT_STATE
    push SERVER_STATE_P1 + 0x60
    lea eax, [edi + 0x58]
    push eax
    push esi
    mov eax, GUEST_INPUT_ADDRESS
    call eax
    add esp, 32
    ret

.Lrestore_hud_aspect:
    cmp dword ptr [SCRPLACE_SAVED_FLAG], 0
    je .Lhud_aspect_done
    mov esi, SCRPLACE_VIEW_SAVE
    mov edi, 0xb4dc90
    mov ecx, 0x6c / 4
    cld
    rep movsd
    mov esi, SCRPLACE_FULL_SAVE
    mov edi, 0xb4dd70
    mov ecx, 0x6c / 4
    rep movsd
    mov dword ptr [SCRPLACE_SAVED_FLAG], 0
    ret

.Lfinalize_guest_viewmodel:
    mov eax, dword ptr [0x98f8dc]
    mov dword ptr [PREDICTED_ENT_SAVE], eax
    test ebx, ebx
    jz .Lfinalize_vm_done
    mov dword ptr [0x98f8dc], 0x9ac1a4
    cmp dword ptr [0x984c90], 0
    jg .Lfinalize_vm_done
    mov eax, dword ptr [SERVER_STATE_P1 + 0x108]
    test eax, eax
    jle .Lfinalize_vm_done
    mov dword ptr [0x984c90], eax
.Lfinalize_vm_done:
    ret

#if CAPTURE_SPLIT_FRAMES
.Lsample_guest_sight:
    # Trace from the actual submitted eye along its forward vector.
    # This runs only in graphics diagnostics and never moves the camera.
    sub esp, 76
    xor ecx, ecx
.Lsight_axis:
    fld dword ptr [edi + ecx * 4 + 0x24]
    fmul dword ptr [GUEST_SIGHT_RANGE]
    fadd dword ptr [edi + ecx * 4 + 0x18]
    fstp dword ptr [esp + ecx * 4]
    inc ecx
    cmp ecx, 3
    jne .Lsight_axis
    lea eax, [esp + 12]
    mov ecx, esp
    lea edx, [edi + 0x18]
    push 0
    push 0x802831
    push 1
    push ecx
    push edx
    push eax
    call .Lorigin + (0x406910 - PROBE_BASE)
    add esp, 24
    fld dword ptr [esp + 12]
    fmul dword ptr [GUEST_SIGHT_RANGE]
    fstp dword ptr [GUEST_SIGHT_DISTANCE]
    lea eax, [esp + 12]
    push eax
    call .Lorigin + (0x524920 - PROBE_BASE)
    add esp, 4
    movzx eax, ax
    mov dword ptr [GUEST_SIGHT_HIT], eax
    add esp, 76
    ret
    .equ GUEST_SIGHT_RANGE, PROBE_BASE + 0x1df0
#endif

#if INDEPENDENT_INPUT_PROBE
.Lprimary_test_input:
    # Set the diagnostic movement explicitly for each interval.
    mov edi, P2_CLIENT - 0xbe5c
    mov eax, dword ptr [edi + 0x1070]
    and eax, 63
    shl eax, 6
    mov word ptr [edi + eax + 0x8c], 0
    cmp edx, 6100
    jb .Lprimary_test_motion
    cmp edx, 8700
    jb .Lprimary_test_finished
.Lprimary_test_motion:
    mov byte ptr [edi + eax + 0x8c], 64
.Lprimary_test_finished:
    ret
#endif
    .org CAMERA_ENTITY_EXCLUDE_ENTRY, 0xcc
.Lentity_exclude:
    push edx
    mov edx, dword ptr [CAMERA_SCOPE]
    dec edx
    cmp edx, 1
    jbe .Lentity_exclude_check
    mov edx, ebx
.Lentity_exclude_check:
    test eax, 0x10000000
    jz .Lentity_exclude_p2
    test edx, edx
    jz .Lentity_excluded
.Lentity_exclude_p2:
    test eax, 0x20000000
    jz .Lentity_included
    cmp edx, 1
    je .Lentity_excluded
.Lentity_included:
    pop edx
    jmp .Lorigin + (0x424f60 - PROBE_BASE)
.Lentity_excluded:
    pop edx
    jmp .Lorigin + (0x424fb4 - PROBE_BASE)

    .org CAMERA_FOV_ENTRY, 0xcc
.Lcalc_split_fov:
    # Wrap CG_CalcFovTan(fov_x, aspect, &tanHalfFovX, &tanHalfFovY).
    # For split views (CAMERA_SCOPE 1 or 2), preserve exact 1:1 geometry across the
    # 2:1 horizontal stretch: tanX' / tanY' = 2 * (tanX / tanY), with automatic
    # aspect-adaptive zoom-invariant scale s = min(1.50f, 2.75f / (tanX / tanY)).
    push dword ptr [esp + 0x10]
    push dword ptr [esp + 0x10]
    push dword ptr [esp + 0x10]
    push dword ptr [esp + 0x10]
    call .Lorigin + (0x514ea0 - PROBE_BASE)
    add esp, 16
    mov eax, dword ptr [CAMERA_SCOPE]
    dec eax
    cmp eax, 1
    ja .Lfov_done
    fld dword ptr [0x98f95c]
    fcomp dword ptr [FOV_MIN_TAN]
    fnstsw ax
    test ah, 0x45
    jnz .Lfov_done
    fld dword ptr [0x98f958]
    fcomp dword ptr [FOV_MIN_TAN]
    fnstsw ax
    test ah, 0x45
    jnz .Lfov_done
    fld dword ptr [0x98f95c]
    fmul dword ptr [FOV_CAP_NUM]
    fdiv dword ptr [0x98f958]          # st(0) = cap = 2.75f / (tanX / tanY)
    fld dword ptr [FOV_BASE_SCALE]     # st(0) = 1.50f, st(1) = cap
    fcom st(1)
    fnstsw ax
    test ah, 0x45                      # 1.50f <= cap?
    jnz .Lfov_use_base_scale
    fstp st(0)                         # keep cap
    jmp .Lfov_apply_scale
.Lfov_use_base_scale:
    fstp st(1)                         # keep 1.50f
.Lfov_apply_scale:
    fld dword ptr [0x98f958]
    fmul st(0), st(1)
    fstp dword ptr [0x98f958]
    fmul dword ptr [FOV_HALF]
    fmul dword ptr [0x98f95c]
    fstp dword ptr [0x98f95c]
.Lfov_done:
    ret
.Lfov_min_tan:
    .float 0.001
.Lfov_cap_num:
    .float 2.35
.Lfov_base_scale:
    .float 1.32
.Lfov_half:
    .float 0.50
    .equ FOV_MIN_TAN, PROBE_BASE + .Lfov_min_tan - .Lorigin
    .equ FOV_CAP_NUM, PROBE_BASE + .Lfov_cap_num - .Lorigin
    .equ FOV_BASE_SCALE, PROBE_BASE + .Lfov_base_scale - .Lorigin
    .equ FOV_HALF, PROBE_BASE + .Lfov_half - .Lorigin

    .org G_INIT_GAME_ENTRY, 0xcc
.Lg_init_local_coop:
    # Completely decouple Solo Play from Split Screen:
    # Only admit 2 local players when online==0, map is so_survival_*, AND
    # user explicitly entered Split Screen (splitSessionActive!=0) or splitscreen dvar==1.
    mov dword ptr [0x9310f0], 1
    pushfd
    pushad
    xor eax, eax
    mov edi, SPAWN_STATE
    mov ecx, 6
    cld
    rep stosd
    mov byte ptr [GUEST_LISTENER + 0x38], 0
    # Restore com_maxfps and g_singleplayerAntilag cleanly before checking split admission
    cmp dword ptr [SAVED_MAXFPS_VALID], 0
    je .Lg_init_check_antilag
    mov eax, dword ptr [0x176b540]
    test eax, eax
    jz .Lg_init_clear_maxfps
    mov ecx, dword ptr [SAVED_MAXFPS]
    mov dword ptr [eax + 0xc], ecx
.Lg_init_clear_maxfps:
    mov dword ptr [SAVED_MAXFPS_VALID], 0
.Lg_init_check_antilag:
    mov eax, dword ptr [0x12cfb70]
    test eax, eax
    jz .Lg_init_check_mode
    mov byte ptr [eax + 0xc], 1
.Lg_init_check_mode:
    cmp byte ptr [0xa98aac], 0
    jne .Lg_init_done
    mov eax, dword ptr [0x1e06e80]
    test eax, eax
    jz .Lg_init_done
    mov eax, dword ptr [eax + 0xc]
    test eax, eax
    jz .Lg_init_done
    cmp dword ptr [eax], 0x735f6f73       # "so_s"
    jne .Lg_init_done
    cmp dword ptr [eax + 4], 0x69767275   # "urvi"
    jne .Lg_init_done
    cmp dword ptr [eax + 8], 0x5f6c6176   # "val_"
    jne .Lg_init_done
    # Explicit dvar "splitscreen" == 1?
    mov edi, 0x8441dc                      # "splitscreen"
    call .Lorigin + (0x62abe0 - PROBE_BASE)
    test eax, eax
    jz .Lg_init_check_menu
    cmp byte ptr [eax + 0xc], 0
    jne .Lg_init_enable_split
.Lg_init_check_menu:
#if MENU_DATA_ADDRESS
    cmp dword ptr [MENU_DATA_ADDRESS + 64], 0
    jne .Lg_init_enable_split
    jmp .Lg_init_done                      # Menu UI active: NEVER hijack Solo Play on solo_play==0!
#else
    mov edi, 0x857e4c                      # Dvar_FindVar("solo_play")
    call .Lorigin + (0x62abe0 - PROBE_BASE)
    test eax, eax
    jz .Lg_init_done
    cmp byte ptr [eax + 0xc], 0
    jne .Lg_init_done
#endif
.Lg_init_enable_split:
    mov dword ptr [0x9310f0], 2
    push 0
    push 0x857e4c                          # "solo_play"
    call .Lorigin + (0x44d700 - PROBE_BASE)
    add esp, 8
    push 0
    push 0x833ba0                          # "ui_online_coop"
    call .Lorigin + (0x44d700 - PROBE_BASE)
    add esp, 8
.Lg_init_done:
    popad
    popfd
    ret

    .org CLIENT_SPAWN_POINT_ENTRY, 0xcc
.Lclient_spawn_point:
    push dword ptr [esp + 8]
    push dword ptr [esp + 8]
    call .Lorigin + (0x466ad0 - PROBE_BASE)
    add esp, 8
    push eax
    push ebx
    mov eax, dword ptr [ebp + 8]
    sub eax, 0x1197ad8
    jb .Lspawn_point_done
    xor edx, edx
    mov ecx, 0x270
    div ecx
    test edx, edx
    jnz .Lspawn_point_done
    cmp eax, 1
    jb .Lspawn_point_done
    cmp eax, 4
    jae .Lspawn_point_done
    mov ebx, eax
    call .Llocal_survival_split
    test eax, eax
    jz .Lspawn_point_done
    push SPAWN_STATE
    push dword ptr [esp + 20]          # angles
    push dword ptr [esp + 20]          # origin
    push ebx                           # slot
    push 0                             # mode 0: SelectSpawnPoint
    mov eax, SPAWN_SELECT_ADDRESS
    call eax
    add esp, 20
.Lspawn_point_done:
    pop ebx
    pop eax
    ret

    .org CLIENT_END_FRAME_ENTRY, 0xcc
.Lclient_end_frame_hook:
    push dword ptr [esp + 4]
    call .Lorigin + (0x45bb20 - PROBE_BASE)
    add esp, 4
    mov eax, dword ptr [esp + 4]
    sub eax, 0x1197ad8
    jb .Lend_frame_done
    xor edx, edx
    mov ecx, 0x270
    div ecx
    test edx, edx
    jnz .Lend_frame_done
    cmp eax, 1
    jb .Lend_frame_done
    cmp eax, 4
    jae .Lend_frame_done
    bt dword ptr [SPAWN_STATE], eax
    jc .Lend_frame_done
    push eax
    call .Llocal_survival_split
    pop ecx
    test eax, eax
    jz .Lend_frame_done
    push SPAWN_STATE
    push 0
    push 0
    push ecx
    push 1                             # mode 1: post-script spawn separation
    mov eax, SPAWN_SELECT_ADDRESS
    call eax
    add esp, 20
.Lend_frame_done:
    ret

.Lis_ui_active:
    test dword ptr [P1_CONNECTION_STATE - 8], 0x10
    jnz .Lui_is_active
    cmp dword ptr [0x1c00ed4], 0
    jg .Lui_is_active
    xor eax, eax
    ret
.Lui_is_active:
    mov eax, 1
    ret

    .org KEY_FILTER_ENTRY, 0xcc
.Lfilter_guest_keys_down:
    pushfd
    push 0xE0000000                      # P2 keyboard filter + WM_KEYDOWN
    jmp .Lfilter_guest_keys_common

    .org KEY_FILTER_UP_ENTRY, 0xcc
.Lfilter_guest_keys_up:
    pushfd
    push 0xC0000000                      # P2 keyboard filter + WM_KEYUP
.Lfilter_guest_keys_common:
    # Hooked from MainWndProc MapKey calls (0x401d55 WM_KEYDOWN, 0x401d8c WM_KEYUP):
    # edx = wParam (VK), eax = lParam. Swallow P2 dedicated keys during live split-screen!
    push edx
    push eax
    call .Lis_ui_active
    test eax, eax
    jnz .Lkey_pass_through
    call .Llocal_survival_split
    test eax, eax
    jz .Lkey_pass_through
    cmp dword ptr [P2_CONNECTION_STATE], 6
    jne .Lkey_pass_through
    mov eax, dword ptr [esp]             # lParam
    mov edx, dword ptr [esp + 4]         # VK
    mov ecx, dword ptr [esp + 8]         # filter flags (0xE0000000 or 0xC0000000)
    push 0
    push ecx
    push 0
#if MENU_DATA_ADDRESS
    push dword ptr [MENU_DATA_ADDRESS + 40]
#else
    push 0
#endif
    push GUEST_INPUT_STATE
    push 0
    push eax                             # lParam
    push edx                             # VK
    mov eax, GUEST_INPUT_ADDRESS
    call eax
    add esp, 32
    test eax, eax
    jz .Lkey_pass_through
    add esp, 12                          # Drop saved eax, edx, filter flags
    popfd
    xor eax, eax                         # Return al=0 -> MainWndProc ignores key for P1!
    ret
.Lkey_pass_through:
    pop eax
    pop edx
    add esp, 4                           # Drop filter flags
    popfd
    jmp .Lorigin + (0x62fd70 - PROBE_BASE)

    .org SND_DIST_SQ_ENTRY, 0xcc
.Lsnd_dist_sq:
    cmp byte ptr [GUEST_LISTENER + 0x38], 0
    je .Lsnd_dist_stock
    sub esp, 4
    mov eax, esp
    push eax                             # out float*
    push GUEST_LISTENER
    push dword ptr [esp + 16]            # origin
    push 1                               # mode 1: nearestListenerDistSq
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    fld dword ptr [esp]
    add esp, 4
    ret
.Lsnd_dist_stock:
    sub esp, 0x14
    cmp byte ptr [0x2816930], 0
    jmp .Lorigin + (0x5381ea - PROBE_BASE)

    .org SND_3D_UPDATE_ENTRY, 0xcc
.Lsnd_3d_update:
    cmp byte ptr [GUEST_LISTENER + 0x38], 0
    je .Lsnd_3d_update_stock
    push GUEST_LISTENER
    push dword ptr [esp + 12]            # arg2: soundOrigin
    push dword ptr [esp + 12]            # arg1: channelIdx
    push 2                               # mode 2: updateMiles3DPosition(viaHandle=false)
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    ret
.Lsnd_3d_update_stock:
    sub esp, 0x18
    push esi
    mov esi, dword ptr [esp + 0x24]
    jmp .Lorigin + (0x4c72f8 - PROBE_BASE)

    .org SND_3D_PAN_ENTRY, 0xcc
.Lsnd_3d_pan:
    cmp byte ptr [GUEST_LISTENER + 0x38], 0
    je .Lsnd_3d_pan_stock
    push GUEST_LISTENER
    push dword ptr [esp + 16]            # arg3: soundOrigin
    push dword ptr [esp + 12]            # arg1: channelIdx
    push 3                               # mode 3: updateMiles3DPosition(viaHandle=true)
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    ret
.Lsnd_3d_pan_stock:
    sub esp, 0x18
    mov ecx, dword ptr [esp + 0x20]
    jmp .Lorigin + (0x47fd47 - PROBE_BASE)

    .org SND_NEAREST_DIST_ENTRY, 0xcc
.Lsnd_nearest_dist:
    # Drop-in replacement for Vec3Distance(origin, 0x28168f8) in SND_Attenuate (0x4147ab),
    # SND_GetChannelVolume (0x62d3b0), and SND_StartAliasSample (0x6b269a).
    cmp byte ptr [GUEST_LISTENER + 0x38], 0
    je .Lsnd_dist_native
    push eax
    push ecx
    push edx
    sub esp, 4
    mov edx, esp                         # out float*
    push edx
    push GUEST_LISTENER
    push dword ptr [esp + 28]            # arg0: soundOrigin
    push 6                               # mode 6: nearestListenerDist
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    fld dword ptr [esp]
    add esp, 4
    pop edx
    pop ecx
    pop eax
    ret
.Lsnd_dist_native:
    jmp .Lorigin + (0x442f80 - PROBE_BASE)

    .org SND_IS_IN_RANGE_ENTRY, 0xcc
.Lsnd_is_in_range_dist:
    # Hooked at 0x6b2bfc inside SND_IsInRange: computes nearest active listener distSq
    # into [esp] without clobbering edx (origin), ecx (alias), or eax (flags).
    cmp byte ptr [GUEST_LISTENER + 0x38], 0
    je .Lsnd_in_range_stock
    pushfd
    push eax
    push ecx
    push edx
    mov eax, esp
    add eax, 16                          # caller [esp] holds distSq
    push eax
    push GUEST_LISTENER
    push edx                             # origin
    push 1                               # mode 1: nearestListenerDistSq
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    pop edx
    pop ecx
    pop eax
    popfd
    jmp .Lorigin + (0x6b2c41 - PROBE_BASE)
.Lsnd_in_range_stock:
    fld dword ptr [0x28168f8]
    jmp .Lorigin + (0x6b2c02 - PROBE_BASE)

    .org SND_STOP_OLDEST_ENTRY, 0xcc
.Lsnd_stop_oldest_dist:
    # Hooked at 0x6b23b7 inside SND_StopOldest: compares nearest-listener distSq
    # for candidate [edi+0x10] (st(1)) vs active channel [eax+0x2818024] (st(0)).
    cmp byte ptr [GUEST_LISTENER + 0x38], 0
    je .Lsnd_stop_oldest_stock
    pushfd
    push eax
    push ecx
    push edx
    sub esp, 8
    lea ecx, [edi + 0x10]
    lea edx, [esp]                       # dCandSq at [esp+0]
    push edx
    push GUEST_LISTENER
    push ecx
    push 1
    mov edx, AUDIO_HUD_ADDRESS
    call edx
    add esp, 16
    mov eax, dword ptr [esp + 16]        # caller eax (channelIdx * 0x10c)
    lea ecx, [eax + 0x2818024]
    lea edx, [esp + 4]                   # dChanSq at [esp+4]
    push edx
    push GUEST_LISTENER
    push ecx
    push 1
    mov edx, AUDIO_HUD_ADDRESS
    call edx
    add esp, 16
    fld dword ptr [esp]                  # st(1): candDistSq
    fld dword ptr [esp + 4]              # st(0): chanDistSq
    add esp, 8
    pop edx
    pop ecx
    pop eax
    popfd
    jmp .Lorigin + (0x6b2456 - PROBE_BASE)
.Lsnd_stop_oldest_stock:
    fld dword ptr [0x28168f8]
    jmp .Lorigin + (0x6b23bd - PROBE_BASE)

    .org SND_RESET_LISTENER_ENTRY, 0xcc
.Lsnd_reset_listener:
    cmp dword ptr [esp + 4], 0
    jne .Lsnd_reset_stock
    mov byte ptr [GUEST_LISTENER + 0x38], 0
.Lsnd_reset_stock:
    mov ecx, dword ptr [esp + 4]
    mov eax, ecx
    jmp .Lorigin + (0x48f0f6 - PROBE_BASE)

#if CAPTURE_SPLIT_FRAMES
    .org 0x1df0, 0xcc
    .float 128.0
#endif

    .org SCRPLACE_EPILOGUE_ENTRY, 0xcc
.Lscrplace_universal_epilogue:
    # Hooked at 0x583f62 (ScrPlace_SetupFloatViewport return): normalize ALL 2D viewports
    # to exact 1:1 proportions and clean edge docking for every monitor aspect ratio.
    fstp dword ptr [ebx + 0x68]
    cmp dword ptr [SCRPLACE_SAVED_FLAG], 0
    jne .Lscrplace_done
    pushfd
    pushad
    push 0
    push 0
    push ebx
    push 5                               # mode 5: applyUniversal2DViewport
    mov eax, AUDIO_HUD_ADDRESS
    call eax
    add esp, 16
    popad
    popfd
.Lscrplace_done:
    pop ebx
    ret

    .org RENDER_ASPECT_ENTRY, 0xcc
.Lrender_universal_aspect:
    # Hooked at 0x67a0ae inside R_ConfigureRenderer: replace 3-way aspect snapping
    # with exact display width/height ratio clamped to [0.75, 4.0] so ANY monitor aspect works!
    fild dword ptr [esp + 0x10]
    fidiv dword ptr [esp + 0x0c]
    fld dword ptr [ASPECT_MIN_CONST]
    fcomi st(0), st(1)
    jb .Laspect_check_max
    fstp st(1)
    jmp .Laspect_store
.Laspect_check_max:
    fstp st(0)
    fld dword ptr [ASPECT_MAX_CONST]
    fcomi st(0), st(1)
    ja .Laspect_pop_max
    fstp st(1)
    jmp .Laspect_store
.Laspect_pop_max:
    fstp st(0)
.Laspect_store:
    fstp dword ptr [esi + 0x14]
    jmp .Lorigin + (0x67a0fa - PROBE_BASE)
.Laspect_min_const:
    .float 0.75
.Laspect_max_const:
    .float 4.0
    .equ ASPECT_MIN_CONST, PROBE_BASE + .Laspect_min_const - .Lorigin
    .equ ASPECT_MAX_CONST, PROBE_BASE + .Laspect_max_const - .Lorigin

.Lsplit_setup_timing:
    mov eax, dword ptr [0x176b540]       # com_maxfps
    test eax, eax
    jz .Lfps_ok
    cmp dword ptr [SAVED_MAXFPS_VALID], 0
    jne .Lzero_maxfps
    mov ecx, dword ptr [eax + 0xc]
    mov dword ptr [SAVED_MAXFPS], ecx
    mov dword ptr [SAVED_MAXFPS_VALID], 1
.Lzero_maxfps:
    mov dword ptr [eax + 0xc], 0
.Lfps_ok:
    mov eax, dword ptr [0x1769f14]       # com_maxFrameTime
    test eax, eax
    jz .Lframetime_ok
    cmp dword ptr [eax + 0xc], 125
    jge .Lframetime_ok
    mov dword ptr [eax + 0xc], 125
.Lframetime_ok:
    mov eax, dword ptr [0x12cfb70]       # g_singleplayerAntilag
    test eax, eax
    jz .Lantilag_ok
    mov byte ptr [eax + 0xc], 0
.Lantilag_ok:
    ret

.Loverlay_p2_aim:
    cmp dword ptr [P2_CLIENT + 0x1070], 0
    jbe .Loverlay_done
    cmp dword ptr [0x1197d48 + 0x1d4], 0 # Do not override during scripted tagInfo link
    jne .Loverlay_done
    fld dword ptr [P2_CLIENT + 0x58]
    fadd dword ptr [SERVER_STATE_P2 + 0x60]
    fstp dword ptr [PREDICTED_STATE + 0x10c]
    fld dword ptr [P2_CLIENT + 0x5c]
    fadd dword ptr [SERVER_STATE_P2 + 0x64]
    fstp dword ptr [PREDICTED_STATE + 0x110]
.Loverlay_done:
    ret
#endif
#endif
