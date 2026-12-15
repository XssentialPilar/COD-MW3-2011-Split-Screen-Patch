// x86 adapters for the stock SP transition, entity-event and Miles entry points.
#include "split_audio_layout.h"
.intel_syntax noprefix
.section .entry,"ax"
.global split_audio_routes
split_audio_routes:
.Lbase:
.macro entry offset, label
    .org \offset, 0xcc
    jmp \label
.endm
entry 0x00,.Lbackup
entry 0x08,.Ldispatch
entry 0x10,.Lproject
entry 0x18,.Lworld
entry 0x20,.Lalias
entry 0x28,.Lhand
entry 0x30,.Lany
entry 0x38,.Lactive
entry 0x40,.Lclock
entry 0x48,.Lvoice
entry 0x50,.Lcandidate
entry 0x58,.Llocal1
entry 0x60,.Llocal2
entry 0x68,.LstartSample
entry 0x70,.LstreamMap
entry 0x78,.LafterPrediction
entry 0x80,.LdirectEvent
entry 0x88,.LeffectClient
entry 0x90,.LeffectApply
entry 0x98,.LeffectClear
entry 0xa0,.LpersonalShake
entry 0xa8,.Ldamage
entry 0xb0,.LviewTargets
.equ AUDIO, SPATIAL_AUDIO_DATA
.equ OWNER, PLAYER_CONTEXT_DATA + 0x388d4
.equ READY, PLAYER_CONTEXT_DATA + 0x388d8
.equ GUEST_DELTA, PLAYER_CONTEXT_DATA - 0x96f098
.macro nativejmp target
    jmp .Lbase + (\target - AUDIO_ROUTES_BASE)
.endm
.macro nativecall target
    call .Lbase + (\target - AUDIO_ROUTES_BASE)
.endm

// PC event callbacks use physical client zero even inside the guest cg.
// Only redirect the native, per-client presentation calls on its owner thread.
.macro guestOnly fallback
    cmp dword ptr [READY],1
    jne \fallback
    mov eax,dword ptr fs:[0x24]
    cmp eax,[OWNER]
    jne \fallback
.endm
.LpersonalShake:
    guestOnly 1f
    mov dword ptr [esp+4],1
1:  nativejmp 0x424090
.LviewTargets:
    guestOnly 1f
    mov dword ptr [esp+4],1
1:  nativejmp 0x4a0130
.Ldamage:
    guestOnly 1f
    // The native comparison at 44CB45 has accepted the guest event.
    // Commit only here, never in a snapshot backup before the guest draws.
    mov eax,[GUEST_DELTA+0x984cd4]
    mov [GUEST_DELTA+0x9a1a20],eax
    mov dword ptr [esp+4],1
1:  nativejmp 0x56a020

.LeffectClient:
    // 4D15B0 takes an explicit client index even with cg already bound.
    cmp dword ptr [PLAYER_CONTEXT_DATA + 0x388e0],2
    jne 1f
    mov dword ptr [esp+4],1
1:  nativejmp 0x4a9dc0

.macro effectRoute stock
    cmp dword ptr [0x9310f0],2
    jne 1f
    cmp dword ptr [READY],1
    je .LeffectMix
1:  nativejmp \stock
.endm
.LeffectApply:
    effectRoute 0x570780
.LeffectClear:
    effectRoute 0x570730
.LeffectMix:
    // The healthy seat's clear is also a mix tick. Keep submitting the
    // active loop to Miles on those frames, without interrupting its fade.
    pushad
    push dword ptr [OWNER]
    push 0
    push 21
    nativecall PLAYER_CONTEXT_ENTRY
    add esp,8
    test eax,eax
    jz 1f
    mov ebx,[0xa86184]
    sub ebx,[eax+4]
    push dword ptr [eax+8]
    mov eax,[eax]
    nativecall 0x570780
    add esp,4
    jmp 2f
1:  nativecall 0x570730
2:  pop dword ptr [OWNER]
    popad
    ret

.LafterPrediction:
    // 4C3010 publishes the guest after host prediction. Both poses enter the
    // audio scene here, before 42C49B selects a camera for presentation.
    nativecall 0x4c3010
    pushfd
    cmp dword ptr [0x9310f0],2
    jne 1f
    cmp dword ptr [READY],0
    je 1f
    pushad
    push 0
    push GUEST_DELTA+0x984b88
    push 0x984b88
    push 9
    nativecall SPATIAL_AUDIO_ENTRY
    add esp,16
    popad
1:  popfd
    ret

.Lbackup:
    cmp dword ptr [0x9310f0],2
    jne 1f
    cmp dword ptr [READY],0
    je 1f
    mov eax,[esp+4]
    mov ecx,[esp+8]
    mov edx,[eax+0x10]
    mov [ecx],edx
    cmp ecx,GUEST_DELTA+0x9a1a1c
    je 2f
    mov edx,[eax+0x14c]
    mov [ecx+4],edx
2:  ret
1:  nativejmp 0x4c21d0

.Ldispatch:
    cmp dword ptr [0x9310f0],2
    jne .Lsingle
    cmp dword ptr [READY],0
    je .Lsingle
    cmp dword ptr [0x98f8dc],0
    je .Lsingle
    cmp dword ptr [GUEST_DELTA+0x98f8dc],0
    je .Lsingle
    mov eax,[OWNER]
    test eax,eax
    jz 1f
    cmp eax,dword ptr fs:[0x24]
    jne .Lsingle
1:  pushad
    push dword ptr [OWNER]
    push dword ptr [AUDIO + AUDIO_EVENT_THREAD]
    push dword ptr [AUDIO + AUDIO_EVENT_SEAT]
    xor ebp,ebp
.Lseat:
    mov esi,0x984b88
    mov ebx,0x9a1a1c
    mov edi,[0x98f8dc]
    mov eax,dword ptr fs:[0x24]
    mov [AUDIO + AUDIO_EVENT_THREAD],eax
    mov [AUDIO + AUDIO_EVENT_SEAT],ebp
    test ebp,ebp
    jnz 2f
    mov dword ptr [OWNER],0
    jmp 3f
2:  mov [OWNER],eax
    add esi,GUEST_DELTA
    add ebx,GUEST_DELTA
    mov edi,[GUEST_DELTA+0x98f8dc]
3:  push dword ptr [edi+0xd4]
    mov eax,[esi+0xdc]
    sub eax,[ebx+0x1c]
    cmp eax,4
    jbe 4f
    mov eax,[esi+0xdc]
    sub eax,4
    mov [ebx+0x1c],eax
4:  push ebx
    push 0
    nativecall 0x56a2b0
    add esp,8
    pop dword ptr [edi+0xd4]
    // Commit just the ten event words. Damage transitions use their own clock.
    mov edi,ebx
    add edi,8
    lea edx,[esi+0xdc]
    add esi,0xb0
    mov ecx,5
    rep movsd
    mov esi,edx
    movsd
    add esi,4
    mov ecx,4
    rep movsd
    inc ebp
    cmp ebp,2
    jne .Lseat
    pop dword ptr [AUDIO + AUDIO_EVENT_SEAT]
    pop dword ptr [AUDIO + AUDIO_EVENT_THREAD]
    pop dword ptr [OWNER]
    popad
    ret
.Lsingle: nativejmp 0x56a2b0

.Lproject:
    pushfd
    cmp dword ptr [0x9310f0],2
    jne 2f
    cmp esi,0x1197d48
    je 1f
    cmp esi,0x9ac1a4+0xcc
    je 1f
    cmp esi,0x1197ad8
    je 1f
    cmp esi,0x9ac010+0xcc
    jne 2f
1:  push edx
    push ecx
    mov edx,[esi+0x94]
    mov ecx,edx
    and ecx,63
    shl ecx,4
    add ecx,AUDIO + AUDIO_MIRRORS
    cmp esi,0x1197d48
    je 3f
    cmp esi,0x9ac1a4+0xcc
    jne 4f
3:  add ecx,1024
4:  mov dword ptr [ecx+12],0
    mov [ecx],edx
    mov [ecx+4],ebx
    mov [ecx+8],eax
    mov dword ptr [ecx+12],1
    pop ecx
    pop edx
2:  popfd
    inc dword ptr [esi+0x94]
    nativejmp 0x63f6e4

.LdirectEvent:
    // A scripted/world-only producer can reuse an ordinal after an entity reset.
    pushfd
    push eax
    push edx
    cmp dword ptr [0x9310f0],2
    jne 3f
    mov edx,AUDIO+AUDIO_MIRRORS
    cmp ecx,0x1197ad8
    je 2f
    cmp ecx,0x9ac010+0xcc
    je 2f
    add edx,1024
    cmp ecx,0x1197d48
    je 2f
    cmp ecx,0x9ac1a4+0xcc
    jne 3f
2:  mov eax,[ecx+0x94]
    and eax,63
    shl eax,4
    mov dword ptr [edx+eax+12],0
3:  pop edx
    pop eax
    popfd
    inc dword ptr [ecx+0x94]
    nativejmp 0x45b95d

.Lworld:
    cmp dword ptr [0x9310f0],2
    jne .LworldStock
    cmp dword ptr [READY],0
    je .LworldStock
    cmp esi,0x9ac1a4
    je 1f
    cmp esi,0x9ac010
    jne .LworldStock
1:  mov eax,edi
    and eax,63
    shl eax,4
    add eax,AUDIO + AUDIO_MIRRORS
    cmp esi,0x9ac1a4
    jne 2f
    add eax,1024
2:  cmp dword ptr [eax+12],1
    jne .LworldStock
    cmp [eax],edi
    jne .LworldStock
    cmp [eax+4],ebx
    jne .LworldStock
    mov ecx,[esi+0xd4]
    cmp [eax+8],ecx
    jne .LworldStock
    push dword ptr [AUDIO + AUDIO_MUTE_THREAD]
    mov eax,dword ptr fs:[0x24]
    mov [AUDIO + AUDIO_MUTE_THREAD],eax
    .rept 4
    push dword ptr [esp+20]
    .endr
    nativecall 0x4351b0
    add esp,16
    pop dword ptr [AUDIO + AUDIO_MUTE_THREAD]
    ret
.LworldStock: nativejmp 0x4351b0

.Lalias:
    push eax
    mov eax,dword ptr fs:[0x24]
    cmp eax,[AUDIO + AUDIO_MUTE_THREAD]
    pop eax
    jne 2f
    mov eax,[esp+0x20]
    test eax,eax
    je 1f
    mov dword ptr [eax],-1
1:  mov eax,-1
    ret
2:  cmp byte ptr [AUDIO+56],0
    je .LaliasNative
    cmp dword ptr [esp],0x6b3469
    jne .LaliasNative
    push dword ptr [AUDIO+AUDIO_UI_THREAD]
    push eax
    mov eax,dword ptr fs:[0x24]
    mov [AUDIO+AUDIO_UI_THREAD],eax
    pop eax
    .rept 13
    push dword ptr [esp+56]
    .endr
    call .LaliasNative
    add esp,52
    pop dword ptr [AUDIO+AUDIO_UI_THREAD]
    ret
.LaliasNative:
    sub esp,0x50
    push ebx
    or ebx,-1
    nativejmp 0x6b2e07

.Lhand:
    mov eax,[esp+4]
    sub eax,2
    cmp eax,1
    ja 1f
    cmp byte ptr [AUDIO+56],0
    je 1f
    push dword ptr [esp+12]
    push dword ptr [esp+12]
    push 0
    push 10
    nativecall SPATIAL_AUDIO_ENTRY
    add esp,16
    test eax,eax
    jz 1f
    ret
1:  nativejmp 0x40b230
.Lany:
    mov eax,0x2816930
    cmp byte ptr [AUDIO+56],0
    jne 1f
    nativejmp 0x40f0c5
1:  nativejmp 0x40f0d7
.Lactive:
    mov eax,0x2816930
    cmp byte ptr [AUDIO+56],0
    jne 1f
    nativejmp 0x6b3fa5
1:  nativejmp 0x6b3fc0
.Lclock:
    mov esi,eax
    mov eax,[0x2816934]
    cmp byte ptr [AUDIO+56],0
    je 1f
    sub esi,eax
    cmp esi,8
    jb 2f
    add esi,eax
1:  nativejmp 0x4c4d35
2:  nativejmp 0x4c4e67

.Lvoice:
    mov [esi+0x0c],edx
    mov eax,[esp+0x4c]
    call .Lclassify
    mov eax,[edi]
    nativejmp 0x535216
.LstartSample:
    pushad
    mov eax,ebp
    mov edx,[esi+0xc]
    call .Lclassify
    popad
    cmp byte ptr [AUDIO+56],0
    je 1f
    push esi
    push dword ptr [esp+12]
    push ebp
    push 11
    nativecall SPATIAL_AUDIO_ENTRY
    add esp,16
    ret
1:  nativejmp 0x4c72f0
.LstreamMap:
    cmp byte ptr [AUDIO+56],0
    je 1f
    ret
1:  nativejmp 0x460290
.Lclassify:
    cmp eax,AUDIO_VOICES
    jae 4f
    mov dword ptr [AUDIO + AUDIO_LOCAL_FLAGS+eax*4],0
    cmp byte ptr [AUDIO+56],0
    je 4f
    push ecx
    mov ecx,dword ptr fs:[0x24]
    cmp ecx,[AUDIO + AUDIO_UI_THREAD]
    jne 1f
    mov ecx,3
    jmp 3f
1:  cmp edx,0x800
    jb 2f
    cmp edx,0x803
    ja 2f
    lea ecx,[edx-0x800]
    shr ecx,1
    inc ecx
    jmp 3f
2:  cmp ecx,[AUDIO+AUDIO_EVENT_THREAD]
    jne 5f
    cmp edx,[AUDIO+AUDIO_EVENT_SEAT]
    jne 5f
    lea ecx,[edx+1]
3:  mov [AUDIO+AUDIO_LOCAL_FLAGS+eax*4],ecx
5:  pop ecx
4:  ret
.Lcandidate:
    cmp byte ptr [AUDIO+56],0
    je 1f
    cmp esi,AUDIO_VOICES
    jae 1f
    cmp dword ptr [AUDIO + AUDIO_LOCAL_FLAGS+esi*4],0
    je 1f
    // A loop can live indefinitely. Protect only finite, local transients.
    mov ecx,ebp
    test ecx,ecx
    je 1f
    test byte ptr [ecx+0x3c],1
    jnz 1f
    nativejmp 0x6b2316
1:  cmp dword ptr [esp+0x18],0
    nativejmp 0x6b22cf

.macro selectOrigin index, out
    lea \out,[\index*4+0x28168f8]
    cmp byte ptr [AUDIO+56],0
    je 2f
    cmp \index,15
    je 1f
    test \index,\index
    jne 2f
    mov \out,AUDIO+64
    push edx
    mov edx,dword ptr fs:[0x24]
    cmp edx,[OWNER]
    pop edx
    jne 2f
1:  mov \out,AUDIO
2:
.endm
.Llocal1:
    pushfd
    selectOrigin esi, ecx
    popfd
    nativejmp 0x6b3450
.Llocal2:
    pushfd
    selectOrigin edx, eax
    popfd
    fld dword ptr [eax]
    nativejmp 0x6b5fb3
