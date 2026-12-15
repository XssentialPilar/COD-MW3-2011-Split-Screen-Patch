"""Build an isolated IW5SP image with separate local client storage."""

import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import tempfile

import pefile

from inspect_iw5 import BUILDS, CLIENT_REGIONS, client_references
import iw5_player_bindings as player_bindings


INPUT_BASE = 0xA98AD8
INPUT_STRIDE = 0x230
INPUT_SECTION = b".iw5in"
QUEUE_BASE = 0xA9BD90
QUEUE_STRIDE = 0x3618
QUEUE_OFFSET = 0x1000
CONNECTION_BASE = 0xB36210
CONNECTION_STRIDE = 0x188
CONNECTION_OFFSET = 0x8000
CLIENT_BASE = 0xB363B0
CLIENT_STRIDE = 0xBE5C
CLIENT_OFFSET = 0x9000
INTERFACE_BASE = 0x966178
INTERFACE_STRIDE = 0x2298
INTERFACE_OFFSET = 0x21000
INTERFACE_CLEAR_INSTRUCTION = 0x4856CD
EVENT_LOOP_START = 0x61D08A
EVENT_LOOP_BACKEDGE = 0x61D240
LOCAL_HUD_INITIALIZATION_LIMIT = 0x485A34
LOCAL_ENTITY_FREE_HEAD_OFFSET = 0x26000
LOCAL_ENTITY_POOL_OFFSET = 0x27000
LOCAL_ENTITY_POOL_STRIDE = 0x3200
LOCAL_ENTITY_ACTIVE_HEAD_OFFSET = 0x2E000
LOCAL_ENTITY_ACTIVE_HEAD_STRIDE = 0x64
VIEW_STATE_OFFSET = 0x2F000
VIEW_COUNTERS_OFFSET = 0x2F700
VIEW_HISTORY_OFFSET = 0x30000
VIEW_STATE_STRIDE = 0x348
TARGET_STATE_OFFSET = 0x31000
TARGET_STATE_STRIDE = 0xE60
COMMAND_PROBE_SECTION = b".iw5pr"
COMMAND_FRAME_TAIL = 0x405D1A
WORLD_VIEW_CALL = 0x44CADE
RENDER_RESOURCE_ERROR = 0x4764F0
RENDER_PROBE_ENTRY = 0x100
RENDER_PROBE_ERROR_ENTRY = 0x500
RENDER_PROBE_RESOLVE_ENTRY = 0x540
RENDER_PROBE_BINDING_TRACE_ENTRY = 0x5C0
RENDER_PROBE_PRESENT_ENTRY = 0x680
RENDER_PROBE_POSTFX_ENTRY = 0x6C0
RENDER_PROBE_CAPTURE_ENTRY = 0x800
RENDER_PROBE_FRAME_ENTRY = 0xA00
CAMERA_SCOPE_ENTRY = 0xA40
CAMERA_SELECT_ENTRY = 0xB00
CAMERA_VIEWER_ENTRY = 0xCE0
CAMERA_EFFECTS_ENTRY = 0xD20
CAMERA_LISTENER_ENTRY = 0xD60
COMPOSITOR_SHUTDOWN_ENTRY = 0xDC0
SCRIPT_SPLIT_SCREEN_ENTRY = 0xE00
SCRIPT_SPLIT_SCREEN_BUILTIN = 0x92C8B4
SURVIVAL_PRECACHE_ENTRY = 0xE80
SURVIVAL_BODY_ENTRY = 0xF00
NATIVE_GAME_FRAME = 0x57F787
NATIVE_CAMERA_STATE_LOAD = 0x42C49B
NATIVE_SCENE_VIEWER = 0x424F69
NATIVE_ACTOR_VIEWER = 0x4FB921
NATIVE_SCENE_EFFECTS = 0x42C59E
NATIVE_ENTITY_EXCLUDE = 0x424F49
CAMERA_ENTITY_EXCLUDE_ENTRY = 0x1640
CAMERA_FOV_ENTRY = 0x16C0
G_INIT_GAME_ENTRY = 0x1780
CLIENT_SPAWN_POINT_ENTRY = 0x1860
CLIENT_END_FRAME_ENTRY = 0x1910
KEY_FILTER_ENTRY = 0x19C0
KEY_FILTER_UP_ENTRY = 0x19E0
SND_DIST_SQ_ENTRY = 0x1A70
SND_3D_UPDATE_ENTRY = 0x1AD0
SND_3D_PAN_ENTRY = 0x1B30
SND_NEAREST_DIST_ENTRY = 0x1BA0
SND_IS_IN_RANGE_ENTRY = 0x1C10
SND_STOP_OLDEST_ENTRY = 0x1C80
SND_RESET_LISTENER_ENTRY = 0x1D40
SCRPLACE_EPILOGUE_ENTRY = 0x1E10
RENDER_ASPECT_ENTRY = 0x1E70
NATIVE_SOUND_LISTENER = 0x42C8F7
NATIVE_CALC_FOV_TAN = 0x5748CD
NATIVE_SNAPSHOT_PLAYER_FILTER = 0x6528C7  # Stock filter excludes all locally projected players.
NATIVE_CLIENT_SPAWN_SELECT = 0x43C192
NATIVE_CLIENT_END_FRAME = 0x52EFA0
NATIVE_WM_KEYDOWN_MAPKEY = 0x401D55
NATIVE_WM_KEYUP_MAPKEY = 0x401D8C
NATIVE_SND_DIST_SQ = 0x5381E0
NATIVE_SND_3D_UPDATE = 0x4C72F0
NATIVE_SND_3D_PAN = 0x47FD40
NATIVE_SND_ATTENUATE_DIST = 0x4147AB
NATIVE_SND_CHAN_VOL_DIST = 0x62D3B0
NATIVE_SND_START_ALIAS_DIST = 0x6B269A
NATIVE_SND_IS_IN_RANGE = 0x6B2BFC
NATIVE_SND_STOP_OLDEST = 0x6B23B7
NATIVE_SND_RESET_LISTENER = 0x48F0F0
NATIVE_SCRPLACE_EPILOGUE = 0x583F62
NATIVE_RENDER_ASPECT = 0x67A0AE
PLAYER_CONTEXT_MIN_OFFSET = 0x43000
PRIMARY_PREDICTION_ENTRY = 0x1000
PRIMARY_POST_PREDICTION_ENTRY = 0x10A0
LOCAL_ENTITY_PROJECT_ENTRY = 0x2400
SPLIT_COMPOSITOR_ENTRY = 0x2900
WORLD_FRAME_RESET = 0x47C695
RENDER_TARGET_SHUTDOWN = 0x67A560
WORLD_PRESENT_BUFFER = 0x691EE2
WORLD_PRESENT_RESULT = 0x691EFA
WORLD_POSTFX_PASS = 0x4E0B5F
WORLD_VIEW_TARGET_INIT = 0x6843DE
RENDER_PROBE_DATA_OFFSET = 0x33000
RENDER_PROBE_BUFFER_OFFSET = 0x33400
RENDER_PROBE_VIEW_STRIDE = 0x4B40
BACKEND_DATA_BASE = 0x21DDF80
BACKEND_DATA_STRIDE = 0x16CD00
SPLIT_MODEL_ARENA_SIZE = 0x40000
MODEL_ARENA_ADDRESSES = (
    (0x46A839, "8D 8C 30", 0xE6580),
    (0x46A869, "8D 8C 30", 0xCB580),
    (0x66CB4E, "8D 8C 30", 0xE6580),
    (0x66CB69, "8D 84 30", 0xCB580),
    (0x66CC0A, "8D 8C 38", 0xE6580),
    (0x66CC33, "8D 8C 38", 0xCB580),
)
MODEL_VERTEX_RESERVATIONS = (
    (0x66B60B, 0x66B616, 0x66B635, "8D 84 42"),
    (0x66B9E5, 0x66B9F2, 0x66BA05, "8D 84 46"),
    (0x66BC42, 0x66BC4F, 0x66BC62, "8D 84 46"),
    (0x66BEB2, 0x66BEBF, 0x66BED2, "8D 84 46"),
    (0x66C135, 0x66C142, 0x66C155, "8D 84 46"),
    (0x66C395, 0x66C3A2, 0x66C3B5, "8D 84 46"),
)
MODEL_DRAW_RESERVATIONS = (
    (0x66B678, 0x66B686, 0x66B6A2),
    (0x66BA37, 0x66BA41, 0x66BA54),
    (0x66BC94, 0x66BC9E, 0x66BCB5),
    (0x66BF04, 0x66BF0E, 0x66BF21),
    (0x66C187, 0x66C191, 0x66C1A4),
    (0x66C3E7, 0x66C3F1, 0x66C404),
)
MENU_OPEN = 0x4D01C0
MENU_JOIN_FRAME = 0x44C1D0
MENU_JOIN_ENTRY = 0x40
MENU_DATA_OFFSET = 0x3D400
MENU_OWNER_OFFSET = 0xE0200  # split_local_menu.h
ARMORY_OFFSET = MENU_OWNER_OFFSET + 0x4300
MENU_STORAGE_SIZE = ARMORY_OFFSET + 0x470000  # includes private runtime language tables and the Options menu
LOCAL_COUNT_INSTRUCTION = 0x515FBC
LOCAL_COUNT_IMMEDIATE = 0x515FC2
INPUT_REGION = (
    "input", INPUT_BASE, INPUT_STRIDE, 0, 74,
    "c42b007e9f9a80bfa1b19122c8b44a89e559e77ba0dd1d09e993444304c7a786",
    {0x41D336, 0x46746B, 0x51B797, 0x72C28C, 0x761665},
)
QUEUE_REGION = (
    "local command queue", QUEUE_BASE, QUEUE_STRIDE, QUEUE_OFFSET, 9,
    "6f6a61d1baec0fb1d5072c6b6cda1cd238be5b0110b614c449c788dd1f3c6ce7",
    {0x44EB88, 0x45258B, 0x49A0CC, 0x4F8638, 0x5312FB, 0x547BDA, 0x55EB7F, 0x560BDE,
     0x576DB2, 0x5A1654, 0x5DCC72, 0x5DCCBF, 0x624A38, 0x624A6F, 0x624AA2, 0x63E3AF,
     0x6754D2, 0x6B5555, 0x6DCEA4, 0x6E50F5, 0x729D55, 0x73711D, 0x7393ED, 0x74183A,
     0x749443, 0x755D7F, 0x7796AC, 0x7A7CB3, 0x7B4C5A, 0x7B8011, 0x7B81E1, 0x7B8537},
)
CONNECTION_REGION = (
    "connection state", CONNECTION_BASE, CONNECTION_STRIDE, CONNECTION_OFFSET, 105,
    "f9fc16053e41e63bfdd9f84701ee72f8f9cd04cd0e443e4abb5b5626d419df37",
    set(),
)
CONNECTION_BOUND_OPERANDS = {(0x48B50C, 0xB363A0), (0x5106C1, 0xB36398)}
CLIENT_REGION = (
    "client state", CLIENT_BASE, CLIENT_STRIDE, CLIENT_OFFSET, 66,
    "e295179eff04e43c8088f3f247431fd7395c6d959c31b5253b346dc208ce7d8b",
    {
        # Relative calls/jumps, instruction bytes crossing fields, and small offsets.
        0x40649B, 0x4300C6, 0x434E57, 0x43C8AD, 0x45B252, 0x473B17, 0x473B2E, 0x4875C9,
        0x48762D, 0x48768F, 0x4876F7, 0x487787, 0x4978BE, 0x4984E7, 0x4AA425, 0x4DB5BC,
        0x4E043A, 0x4E634F, 0x4EEEB8, 0x4FBD48, 0x503DBA, 0x5041F3, 0x514E94, 0x5180B7,
        0x518C47, 0x52139E, 0x521CEB, 0x53F7CF, 0x545230, 0x5674D1, 0x5731F6, 0x573CE4,
        0x582C00, 0x5B0267, 0x5B62C4, 0x5B6CB4, 0x5C45FA, 0x5C4615, 0x5EBE9B, 0x5F20F7,
        0x5F4956, 0x60017E, 0x604B4A, 0x6284F5, 0x62AAF4, 0x63BEE8, 0x6426F9, 0x642EFC,
        0x6474C1, 0x64A344, 0x6709BC, 0x673548, 0x673E74, 0x685387, 0x69D7F0, 0x6AC802,
        0x6AE856, 0x6BCDEF, 0x6BDCCF, 0x6BEB9F, 0x6BFA7F, 0x6C1931, 0x6D6195, 0x6E4914,
        0x6E4DF7, 0x6E7311, 0x6E733C, 0x6EC6CD, 0x70A391, 0x7208CD, 0x72091F, 0x726899,
        0x73BA88, 0x7429AD, 0x742A44, 0x74903E, 0x74AE4E, 0x75D09C, 0x7618FA, 0x76D16D,
        0x77832E, 0x778B54, 0x77F7BA, 0x786B87, 0x788B94, 0x795930, 0x7A042F, 0x7A7A8B,
        0x7A7D75, 0x7A7F39, 0x7A7F98, 0x7A7FCD, 0x7A8043, 0x7A80A2, 0x7A8101, 0x7A81E7,
        0x7A8220, 0x7A82FF, 0x7A832F, 0x7AEB44, 0x7B0E6B, 0x7B6F0E, 0x7CBAB3, 0x7CC457,
        0x7CD35F, 0x7CD3B0,
        # Numeric lookup tables, locale data, and PE resource data.
        0x88E7EE, 0x8AEBBF, 0x8E7A46, 0x8E7E47, 0x8E8248, 0x8E8649, 0x8FD7BE,
        0x92C29A, 0x92F47A, 0x931D66, 0x931D68, 0x9322E6, 0x939E0A, 0x93A136, 0x93A138,
        0x93A94A, 0x93E17A, 0x940E66, 0x947636, 0x948F06, 0x94A692, 0x94C3CE, 0x2834BC3,
    },
)


INTERFACE_REGION = (
    "interface context", INTERFACE_BASE, INTERFACE_STRIDE, INTERFACE_OFFSET, 35,
    "8fda62fe664a3ac283e15a790f26fe21f06b69c0230c298dafb44356fc753f1c",
    {
        # Relative branches and calls, small numeric arguments, and packed table data.
        0x4435CF, 0x462C97, 0x46C8DC, 0x49C1F6, 0x4A9B9C, 0x4BF676, 0x4C78DE,
        0x4E0003, 0x4EF1D2, 0x4F6CB4, 0x50CD7C, 0x52718C, 0x528662, 0x534865,
        0x55AAF6, 0x5620A9, 0x5A2563, 0x5AA71C, 0x5B25EA, 0x5B5962, 0x5DD14C,
        0x5FE00B, 0x6225EC, 0x6319E7, 0x63A5F9, 0x67E40C, 0x6A1CA7, 0x6D8A9C,
        0x6DDEF2, 0x6E9206, 0x6EBA63, 0x6F8B43, 0x7657BC, 0x77041A, 0x774820,
        0x776AD0, 0x7773D8, 0x77C83E, 0x794B81, 0x79C765, 0x79C7D5, 0x79C9FE,
        0x79CAD8, 0x79F36A, 0x7A6795, 0x7BD304, 0x7D18D8, 0x88C9C9, 0x8C7A05,
        0x933D5F, 0x93840F,
    },
)
LOCAL_ENTITY_REGIONS = (
    ("local entity free-list head", 0x962EEC, 4, LOCAL_ENTITY_FREE_HEAD_OFFSET, 8,
     "dea6e364b0d0817097899981c71d1f02cbc353b52d4e250bf8417957649dae31", set()),
    ("local entity pool", 0x962EF0, LOCAL_ENTITY_POOL_STRIDE, LOCAL_ENTITY_POOL_OFFSET, 2,
     "095209495228a3e0f6261535161183c05cd21bcaed911fa05c9a815f7d53f661",
     {0x57897C, 0x5BBD76, 0x617179, 0x64765A, 0x69A500, 0x6D18AC, 0x6D23F7,
      0x6EAA5B, 0x768920, 0x77484D, 0x786E27, 0x7D1D79, 0x84CA19, 0x887B09}),
    ("local entity active-list head", 0x9660F0, LOCAL_ENTITY_ACTIVE_HEAD_STRIDE,
     LOCAL_ENTITY_ACTIVE_HEAD_OFFSET, 8,
     "80395b0dfe2ea5e6ffd945ea6520334655d527332dfea61ab90604d5f0249a64", set()),
)
VIEW_STATE_REGIONS = (
    ("view perturbation state", 0xA863B8, VIEW_STATE_STRIDE, VIEW_STATE_OFFSET, 7,
     "52da19ed1647c50b5e9d10a6f1ac89aaf489dd85fc4710787fa74448e8fa71de", {0x6FF9C8}),
    ("view perturbation counters", 0xA86704, 0x10, VIEW_COUNTERS_OFFSET, 8,
     "bbc9c615f0607df84cbb4e4be5d125884a27e931555a216f6f7f12809af909ae", set()),
    ("view perturbation history", 0xA86718, VIEW_STATE_STRIDE, VIEW_HISTORY_OFFSET, 6,
     "6b2c58b83374634c95c4326b823343d5d33001de3042e9bde144936a6e5a4ef0",
     {0x40B443, 0x46C684, 0x49E328, 0x4B4FC1, 0x4B8C7A, 0x50117B, 0x531338, 0x6DB54A,
      0x6FC884, 0x7710C0, 0x77DFCC, 0x77EF21, 0x781A25, 0x781E93, 0x7999DD, 0x79B239,
      0x7ADB1F, 0x7B248D, 0x7B24C6}),
)
TARGET_STATE_REGION = (
    "local target state", 0x94D290, TARGET_STATE_STRIDE, TARGET_STATE_OFFSET, 25,
    "d3567ed6404bfced5cc9bf693e6edb686b4645939aa0905eb255136739e398e2",
    {0x54C652},
)


def align(value, alignment):
    return (value + alignment - 1) // alignment * alignment


def assemble_command_probe(code_address, p2_connection_state, p2_client, pulse_after_spawn,
                           render_probe_data=0, shared_render_context=False, resolve_split_views=False,
                           capture_split_frames=False, independent_input_probe=False, native_view_partition=False,
                           alternate_views=False, composite_views=False,
                           guest_input_address=0, menu_data_address=0, spawn_select_address=0,
                           audio_hud_address=0, context_address=0, context_data=0,
                           spatial_address=0, spatial_data=0, hud_data=0, scene_address=0):
    source = Path(__file__).with_name("second_player_command_probe.S")
    with tempfile.NamedTemporaryFile(suffix=".obj", delete=False) as temporary:
        target = Path(temporary.name)
    try:
        subprocess.run([
            "i686-w64-mingw32-clang", "-c", str(source), "-o", str(target),
            f"-DPROBE_BASE={code_address:#x}",
            f"-DP2_CONNECTION_STATE={p2_connection_state:#x}",
            f"-DP2_CLIENT={p2_client:#x}",
            f"-DPULSE_AFTER_SPAWN={int(pulse_after_spawn)}",
            f"-DINDEPENDENT_INPUT_PROBE={int(independent_input_probe)}",
            f"-DRENDER_PROBE_DATA={render_probe_data:#x}",
            f"-DRENDER_PROBE_ENTRY={RENDER_PROBE_ENTRY:#x}",
            f"-DRENDER_PROBE_ERROR_ENTRY={RENDER_PROBE_ERROR_ENTRY:#x}",
            f"-DRENDER_PROBE_RESOLVE_ENTRY={RENDER_PROBE_RESOLVE_ENTRY:#x}",
            f"-DRENDER_PROBE_BINDING_TRACE_ENTRY={RENDER_PROBE_BINDING_TRACE_ENTRY:#x}",
            f"-DRENDER_PROBE_PRESENT_ENTRY={RENDER_PROBE_PRESENT_ENTRY:#x}",
            f"-DRENDER_PROBE_POSTFX_ENTRY={RENDER_PROBE_POSTFX_ENTRY:#x}",
            f"-DRENDER_PROBE_CAPTURE_ENTRY={RENDER_PROBE_CAPTURE_ENTRY:#x}",
            f"-DRESOLVE_SPLIT_VIEWS={int(resolve_split_views)}",
            f"-DCAPTURE_SPLIT_FRAMES={int(capture_split_frames)}",
            f"-DNATIVE_VIEW_PARTITION={int(native_view_partition)}",
            f"-DALTERNATE_VIEWS={int(alternate_views)}",
            f"-DCOMPOSITE_VIEWS={int(composite_views)}",
            f"-DCOMPOSITOR_ADDRESS={code_address + SPLIT_COMPOSITOR_ENTRY:#x}",
            f"-DRENDER_PROBE_FRAME_ENTRY={RENDER_PROBE_FRAME_ENTRY:#x}",
            f"-DCAMERA_SCOPE_ENTRY={CAMERA_SCOPE_ENTRY:#x}",
            f"-DCAMERA_SELECT_ENTRY={CAMERA_SELECT_ENTRY:#x}",
            f"-DCAMERA_VIEWER_ENTRY={CAMERA_VIEWER_ENTRY:#x}",
            f"-DCAMERA_EFFECTS_ENTRY={CAMERA_EFFECTS_ENTRY:#x}",
            f"-DCAMERA_LISTENER_ENTRY={CAMERA_LISTENER_ENTRY:#x}",
            f"-DCAMERA_ENTITY_EXCLUDE_ENTRY={CAMERA_ENTITY_EXCLUDE_ENTRY:#x}",
            f"-DCAMERA_FOV_ENTRY={CAMERA_FOV_ENTRY:#x}",
            f"-DG_INIT_GAME_ENTRY={G_INIT_GAME_ENTRY:#x}",
            f"-DCLIENT_SPAWN_POINT_ENTRY={CLIENT_SPAWN_POINT_ENTRY:#x}",
            f"-DCLIENT_END_FRAME_ENTRY={CLIENT_END_FRAME_ENTRY:#x}",
            f"-DKEY_FILTER_ENTRY={KEY_FILTER_ENTRY:#x}",
            f"-DKEY_FILTER_UP_ENTRY={KEY_FILTER_UP_ENTRY:#x}",
            f"-DSND_DIST_SQ_ENTRY={SND_DIST_SQ_ENTRY:#x}",
            f"-DSND_3D_UPDATE_ENTRY={SND_3D_UPDATE_ENTRY:#x}",
            f"-DSND_3D_PAN_ENTRY={SND_3D_PAN_ENTRY:#x}",
            f"-DSND_NEAREST_DIST_ENTRY={SND_NEAREST_DIST_ENTRY:#x}",
            f"-DSND_IS_IN_RANGE_ENTRY={SND_IS_IN_RANGE_ENTRY:#x}",
            f"-DSND_STOP_OLDEST_ENTRY={SND_STOP_OLDEST_ENTRY:#x}",
            f"-DSND_RESET_LISTENER_ENTRY={SND_RESET_LISTENER_ENTRY:#x}",
            f"-DSCRPLACE_EPILOGUE_ENTRY={SCRPLACE_EPILOGUE_ENTRY:#x}",
            f"-DRENDER_ASPECT_ENTRY={RENDER_ASPECT_ENTRY:#x}",
            f"-DCOMPOSITOR_SHUTDOWN_ENTRY={COMPOSITOR_SHUTDOWN_ENTRY:#x}",
            f"-DSCRIPT_SPLIT_SCREEN_ENTRY={SCRIPT_SPLIT_SCREEN_ENTRY:#x}",
            f"-DSURVIVAL_PRECACHE_ENTRY={SURVIVAL_PRECACHE_ENTRY:#x}",
            f"-DSURVIVAL_BODY_ENTRY={SURVIVAL_BODY_ENTRY:#x}",
            f"-DPRIMARY_PREDICTION_ENTRY={PRIMARY_PREDICTION_ENTRY:#x}",
            f"-DPRIMARY_POST_PREDICTION_ENTRY={PRIMARY_POST_PREDICTION_ENTRY:#x}",
            f"-DGUEST_INPUT_ADDRESS={guest_input_address:#x}",
            f"-DMENU_DATA_ADDRESS={menu_data_address:#x}",
            f"-DSPAWN_SELECT_ADDRESS={spawn_select_address:#x}",
            f"-DAUDIO_HUD_ADDRESS={audio_hud_address:#x}",
            f"-DPLAYER_CONTEXT_ENTRY={context_address:#x}",
            f"-DLOCAL_SCENE_ENTRY={scene_address:#x}",
            f"-DLOCAL_ENTITY_PROJECT_ENTRY={LOCAL_ENTITY_PROJECT_ENTRY:#x}",
            f"-DPLAYER_CONTEXT_DATA={context_data:#x}",
            f"-DSPATIAL_AUDIO_ENTRY={spatial_address:#x}",
            f"-DSPATIAL_AUDIO_DATA={spatial_data:#x}",
            f"-DHUD_DATA={hud_data:#x}",
            f"-DRENDER_PROBE_BUFFER_DELTA={RENDER_PROBE_BUFFER_OFFSET - RENDER_PROBE_DATA_OFFSET:#x}",
            f"-DRENDER_PROBE_VIEW_STRIDE={RENDER_PROBE_VIEW_STRIDE:#x}",
            f"-DP1_CONNECTION_STATE={p2_connection_state - CONNECTION_STRIDE:#x}",
            f"-DSECOND_VIEW_CLIENT={0 if shared_render_context else 1}",
        ], check=True)
        obj = target.read_bytes()
    finally:
        target.unlink(missing_ok=True)

    machine, sections, _, _, _, optional_size, _ = struct.unpack_from("<HHIIIHH", obj)
    if machine != 0x14C or optional_size:
        raise ValueError("Expected an x86 COFF object for the command probe")
    for section in range(sections):
        offset = 20 + section * 40
        name, _, _, raw_size, raw_start, _, _, relocations, _, _ = struct.unpack_from(
            "<8sIIIIIIHHI", obj, offset)
        if name.rstrip(b"\0") == b".text":
            if relocations or not raw_size or raw_start + raw_size > len(obj):
                raise ValueError("The command probe is not a self-contained x86 code section")
            return obj[raw_start:raw_start + raw_size]
    raise ValueError("The command probe has no .text section")


def assemble_native_component(code_address, source_name, entry_name, defines=()):
    source = Path(__file__).with_name(source_name)
    with tempfile.TemporaryDirectory(prefix="iw5-native-build-") as temporary:
        temp = Path(temporary)
        code = temp / "compositor.o"
        script = temp / "layout.ld"
        output = temp / "compositor.bin"
        script.write_text(f"""
            ENTRY({entry_name})
            SECTIONS {{
                . = {code_address:#x};
                .text : {{ KEEP(*(.entry)) *(.text .text.*) *(.rodata .rodata.*) }}
                /DISCARD/ : {{ *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }}
            }}
            ASSERT({entry_name} == {code_address:#x}, "Unexpected native component entry")
        """, encoding="ascii")
        subprocess.run([
            "clang++", "--target=i686-unknown-none-elf", "-march=i686", "-mno-sse", "-mno-sse2",
            "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror", "-ffreestanding", "-fno-pic",
            "-fno-exceptions", "-fno-rtti", "-fno-stack-protector", "-fms-extensions", "-fshort-wchar",
            *defines, "-c", str(source), "-o", str(code),
        ], check=True)
        subprocess.run(["ld.lld.exe", "-m", "elf_i386", "--oformat=binary", "-T", str(script),
                        str(code), "-o", str(output)], check=True)
        result = output.read_bytes()
    # The following component is aligned after the actual byte count.
    limit = 0x6800 if source_name == "split_guest_input.cpp" else 0x4000
    if not 32 <= len(result) <= limit:
        raise ValueError(f"Unexpected binary size for {source_name} ({len(result):#x})")
    return result


def assemble_menu_probe(code_address, data_address, guest_input_address=0,
                        guest_input_state_address=0, p1_keycatchers_address=0, context_address=0, hud_address=0):
    sources = Path(__file__).parent
    with tempfile.TemporaryDirectory(prefix="iw5-menu-build-") as temporary:
        temp = Path(temporary)
        from menu_languages import compile_catalog
        compile_catalog(sources.parent / "assets/languages.json", temp / "menu_strings.inc")
        code = temp / "menu.o"
        entry = temp / "entry.o"
        script = temp / "layout.ld"
        output = temp / "menu.bin"
        script.write_text(f"""
            ENTRY(specops_menu_entry)
            original_menu_body = {MENU_OPEN + 7:#x};
            original_join_frame_body = {MENU_JOIN_FRAME + 6:#x};
            original_cache_body = 0x617D28;
            original_eval_body = 0x617D93;
            SECTIONS {{
                . = {code_address:#x};
                .text : {{ KEEP(*(.entry)) *(.text .text.*) *(.rodata .rodata.*) }}
                /DISCARD/ : {{ *(.comment) *(.note*) *(.eh_frame*) *(.llvm_addrsig) }}
            }}
            ASSERT(specops_menu_entry == {code_address:#x}, "Unexpected menu entry")
            original_hud_selection = 0x566e50;
            ASSERT(specops_join_frame == {code_address + MENU_JOIN_ENTRY:#x}, "Unexpected join entry")
        """, encoding="ascii")
        extra_defs = []
        if guest_input_address:
            extra_defs.extend([
                f"-DGUEST_INPUT_ADDRESS={guest_input_address:#x}",
                f"-DINPUT_CONTEXT={context_address:#x}",
                f"-DINPUT_HUD={hud_address:#x}",
                f"-DGUEST_INPUT_STATE_ADDRESS={guest_input_state_address:#x}",
                f"-DP1_KEYCATCHERS_ADDRESS={p1_keycatchers_address:#x}",
                f"-DGUEST_RECEIVED_SEQUENCE={p1_keycatchers_address - CONNECTION_OFFSET + QUEUE_OFFSET + QUEUE_STRIDE + 0x2010:#x}",
            ])
        subprocess.run([
            "clang++", "--target=i686-unknown-none-elf", "-march=i686", "-mno-sse", "-mno-sse2",
            "-std=c++20", "-O2", "-Wall", "-Wextra", "-Werror", "-ffreestanding", "-fno-pic",
            "-fno-exceptions", "-fno-rtti", "-fno-stack-protector", "-fshort-wchar",
            f"-DMENU_DATA_ADDRESS={data_address:#x}", "-I", str(temp), *extra_defs,
            "-c", str(sources / "specops_menu_probe.cpp"), "-o", str(code),
        ], check=True)
        tiles = (sources.parent / "assets/xbox/buttons.bgra").resolve()
        if tiles.stat().st_size != 24 * 4 * sum(n*n for n in (128, 64, 32, 16)):
            raise ValueError("Invalid Xbox prompt tiles")
        ps = (sources.parent / "assets/playstation/buttons.bgra").resolve()
        catalog = json.loads(ps.with_name("index.json").read_text(encoding="utf8"))
        primary = ("button_color_cross button_color_circle button_color_square button_color_triangle "
                   "3_button_select 3_button_start trigger_l1 trigger_r1 trigger_l2 trigger_r2 button_l3 button_r3 "
                   "dpad_up dpad_down dpad_left dpad_right stick_l_up stick_l_down stick_l_left stick_l_right "
                   "stick_r_up stick_r_down stick_r_left stick_r_right 4_button_share 4_button_options "
                   "5_button_create 5_button_options").split()
        if (len(catalog) != 136 or len(set(catalog)) != 136 or
                catalog[:28] != ["playstation" + ("" if s[0].isdigit() else "_") + s for s in primary] or
                not all(re.fullmatch("[a-z0-9_]+", s) for s in catalog) or
                ps.stat().st_size != 28 * 87040 + 108 * 21504):
            raise ValueError("Invalid PlayStation catalog or tiles. Run node assets/playstation/build.mjs")
        names = temp / "ps_names.bin"
        names.write_bytes(b"".join(s.encode("ascii")+b"\0" for s in catalog))
        subprocess.run(["clang++", "--target=i686-unknown-none-elf", *extra_defs, "-c",
                        f'-DXBOX_TILES="{tiles.as_posix()}"',
                        f'-DPS_TILES="{ps.as_posix()}"', f'-DPS_NAMES="{names.as_posix()}"',
                        str(sources / "specops_menu_entry.S"), "-o", str(entry)], check=True)
        subprocess.run(["ld.lld.exe", "-m", "elf_i386", "--oformat=binary", "-T", str(script),
                        str(entry), str(code), "-o", str(output)], check=True)
        result = output.read_bytes()
        code_bytes = len(result) - sum(p.stat().st_size for p in (tiles, ps, names))
    # The dynamically sized menu image also contains the localized text and
    # the pointer table. Keep the code guard separate from the new catalog budget.
    if not 32 <= code_bytes <= 0x22000 + 0x10000 or result[:2] != b"\x9c\x60" or result[MENU_JOIN_ENTRY:MENU_JOIN_ENTRY+2] != b"\x9c\x60":
        raise ValueError(f"Invalid native menu image ({len(result):#x} bytes)")
    return result


def checked_operands(pe, decoded, region, candidates):
    name, old_base, stride, _, count, digest, false_matches = region
    image_base = pe.OPTIONAL_HEADER.ImageBase
    original_rva = old_base - image_base
    section = pe.get_section_by_rva(original_rva)
    if section is None or pe.get_section_by_rva(original_rva + stride - 1) is not section:
        raise ValueError(f"Original {name} crosses image sections")
    file_backed_size = min(stride, max(0, section.VirtualAddress + section.SizeOfRawData - original_rva))
    if file_backed_size and any(pe.get_data(original_rva, file_backed_size)):
        raise ValueError(f"Expected a zero-initialized original {name} block")
    inventory = hashlib.sha256()
    operands = {}
    for ref in decoded:
        if ref.region != name:
            continue
        raw = ref.instruction_bytes
        encoded = struct.pack("<I", ref.operand_va)
        inventory.update(struct.pack("<IIB", ref.instruction_va, ref.operand_va, len(raw)))
        inventory.update(raw)
        if raw.count(encoded) != 1 or pe.get_data(ref.instruction_va - image_base, len(raw)) != raw:
            raise ValueError(f"Unverified operand in instruction 0x{ref.instruction_va:X}")
        operands[ref.instruction_va + raw.index(encoded)] = ref.operand_va
    if len(operands) != count or inventory.hexdigest() != digest:
        raise ValueError(f"Decoded {name} operands differ from the reviewed inventory")

    matches = {address for address, value in candidates if old_base <= value < old_base + stride}
    if name == "connection state":
        matches.update(address for address, value in candidates
                       if (address, value) in CONNECTION_BOUND_OPERANDS)
    if matches != operands.keys() | false_matches:
        raise ValueError(f"Unexpected {name} address or encoded byte match outside the checked operands")
    return operands


def build_input_test(stock, include_queue=False, include_connection=False, include_client=False,
                     two_player_probe=False, include_interface=False, guard_interface_events=False,
                     primary_hud_probe=False, include_local_entities=False, include_view_state=False,
                     include_target_state=False, second_command_probe=False, pulse_after_spawn=False,
                     render_probe=False, shared_render_context=False, specops_menu=False,
                     resolve_split_views=False, capture_split_frames=False, independent_input_probe=False,
                     native_view_partition=False, alternate_views=False, composite_views=False):
    if include_connection and not include_queue:
        raise ValueError("The connection test includes the relocated command queues")
    if include_client and not include_connection:
        raise ValueError("The client test includes the relocated connection blocks")
    if two_player_probe and not include_client:
        raise ValueError("The two-player probe requires all four relocated client regions")
    if include_interface and not include_client:
        raise ValueError("The interface test includes the relocated client state")
    if guard_interface_events and not include_interface:
        raise ValueError("The event test requires relocated interface contexts")
    if primary_hud_probe and not (include_interface and two_player_probe):
        raise ValueError("The primary HUD test requires two players and relocated interface contexts")
    if include_local_entities and not include_interface:
        raise ValueError("The local entity test includes the relocated interface contexts")
    if include_view_state and not include_local_entities:
        raise ValueError("The view-state test includes the relocated local entity pools")
    if include_target_state and not include_view_state:
        raise ValueError("The target-state test includes the relocated view state")
    if second_command_probe and not (include_target_state and primary_hud_probe):
        raise ValueError("The command probe requires the two-player test with the primary HUD")
    if pulse_after_spawn and not second_command_probe:
        raise ValueError("The delayed pulse requires the second local client's command probe")
    if independent_input_probe and not pulse_after_spawn:
        raise ValueError("The independent input test requires the delayed command probe")
    if render_probe and not pulse_after_spawn:
        raise ValueError("The render probe requires the delayed two-player Resistance test")
    if shared_render_context and not render_probe:
        raise ValueError("The shared renderer context requires the two-view probe")
    if resolve_split_views and not render_probe:
        raise ValueError("The split-view resolve test requires the two-view probe")
    if capture_split_frames and not (resolve_split_views or composite_views):
        raise ValueError("Frame capture requires a split-view presentation path")
    if native_view_partition and not resolve_split_views:
        raise ValueError("The native view partition test requires split-view resolve")
    if alternate_views and (not render_probe or resolve_split_views):
        raise ValueError("Alternating views require the unmodified single-view render path")
    if composite_views and not alternate_views:
        raise ValueError("The compositor requires alternating views")
    original = stock.read_bytes()
    if hashlib.sha256(original).hexdigest() != BUILDS["iw5sp.exe"][0]:
        raise ValueError("The original IW5SP image does not match the verified x86 build")
    pe = pefile.PE(data=original, fast_load=True)
    opt = pe.OPTIONAL_HEADER
    if pe.FILE_HEADER.Machine != 0x14C or opt.Magic != 0x10B or opt.ImageBase != 0x400000:
        raise ValueError("Expected the fixed-base IW5SP x86 image")
    if opt.DATA_DIRECTORY[5].Size or opt.DllCharacteristics & 0x40:
        raise ValueError("Unexpected image base relocations")

    candidates = []
    for section in pe.sections:
        raw = section.get_data()
        start_va = opt.ImageBase + section.VirtualAddress
        for match in re.finditer(rb"(?=[\s\S][\s\S][\x94\x96\xA8\xA9\xB3\xB4]\x00)", raw):
            value = struct.unpack_from("<I", raw, match.start())[0]
            candidates.append((start_va + match.start(), value))

    section_start = opt.SizeOfImage
    last = pe.sections[-1]
    if section_start != align(last.VirtualAddress + last.Misc_VirtualSize, opt.SectionAlignment):
        raise ValueError("Expected the new writable section to follow the existing image")
    section_header = last.get_file_offset() + 40
    executable_probe = second_command_probe or specops_menu
    added_headers_size = 80 if executable_probe else 40
    end_headers = section_header + added_headers_size
    if end_headers > opt.SizeOfHeaders or any(original[section_header:end_headers]):
        raise ValueError("No unused section-header space")

    staged = bytearray(original)
    new_input = opt.ImageBase + section_start
    regions_to_decode = CLIENT_REGIONS + (player_bindings.REGIONS if composite_views else ())
    decoded = list(client_references(stock, regions_to_decode))
    regions = [INPUT_REGION]
    if include_queue:
        regions.append(QUEUE_REGION)
    if include_connection:
        regions.append(CONNECTION_REGION)
    if include_client:
        regions.append(CLIENT_REGION)
    if include_interface:
        regions.append(INTERFACE_REGION)
    if include_local_entities:
        regions.extend(LOCAL_ENTITY_REGIONS)
    if include_view_state:
        regions.extend(VIEW_STATE_REGIONS)
    if include_target_state:
        regions.append(TARGET_STATE_REGION)
    virtual_size = 0
    for region in regions:
        _, old_base, stride, destination, *_ = region
        if destination < virtual_size:
            raise ValueError("Relocated local data regions overlap")
        for operand_va, target in checked_operands(pe, decoded, region, candidates).items():
            offset = pe.get_offset_from_rva(operand_va - opt.ImageBase)
            struct.pack_into("<I", staged, offset, new_input + destination + target - old_base)
        virtual_size = destination + 2 * stride
    if include_interface:
        clear_rva = INTERFACE_CLEAR_INSTRUCTION - opt.ImageBase
        stock_clear = bytes.fromhex("68 98 22 00 00 6A 00 68 78 61 96 00 E8 02 1B 2B 00")
        if pe.get_data(clear_rva, len(stock_clear)) != stock_clear:
            raise ValueError("The original interface-context reset could not be verified")
        size_offset = pe.get_offset_from_rva(clear_rva + 1)
        struct.pack_into("<I", staged, size_offset, 2 * INTERFACE_STRIDE)
    if two_player_probe:
        stock_count = bytes.fromhex("C7 05 F0 10 93 00 01 00 00 00")
        count_rva = LOCAL_COUNT_INSTRUCTION - opt.ImageBase
        if pe.get_data(count_rva, len(stock_count)) != stock_count:
            raise ValueError("The original player-count initialization could not be verified")
        count_offset = pe.get_offset_from_rva(LOCAL_COUNT_IMMEDIATE - opt.ImageBase)
        struct.pack_into("<I", staged, count_offset, 2)
    edits = []
    if guard_interface_events:
        # A null entry has no action. Continue through the existing loop increment.
        # The original six-byte alignment instruction leaves room for the null check.
        edits.extend((
            (EVENT_LOOP_START, "8D 9B 00 00 00 00 8B 4C 24 14 8B 34 81 0F B6 46 04",
             "8B 4C 24 14 8B 34 81 85 F6 74 23 0F B6 46 04 90 90"),
            (EVENT_LOOP_BACKEDGE, "0F 8C 4A FE FF FF", "0F 8C 44 FE FF FF"),
            (0x61D0B8, "E9 76 01 00 00", "E9 76 01 00 00"),
            (0x61D233, "8B 44 24 10 40 3B 44 24 18 89 44 24 10",
             "8B 44 24 10 40 3B 44 24 18 89 44 24 10"),
        ))
    if primary_hud_probe:
        # The PC loader indexes one-slot menu definitions by localClientNum.
        # Register assets once. The composite build instantiates J2 at 485B59.
        edits.append((LOCAL_HUD_INITIALIZATION_LIMIT, "3B 15 F0 10 93 00 0F 9C C1",
                      "83 FA 01 0F 9C C1 90 90 90"))
    for address, original_hex, patched_hex in edits:
        rva = address - opt.ImageBase
        expected = bytes.fromhex(original_hex)
        replacement = bytes.fromhex(patched_hex)
        if len(expected) != len(replacement) or pe.get_data(rva, len(expected)) != expected:
            raise ValueError(f"Unverified interface instruction at 0x{address:X}")
        offset = pe.get_offset_from_rva(rva)
        staged[offset:offset + len(replacement)] = replacement

    render_data = 0
    if render_probe:
        if RENDER_PROBE_DATA_OFFSET < virtual_size:
            raise ValueError("Render probe overlaps relocated player data")
        render_data = new_input + RENDER_PROBE_DATA_OFFSET
        virtual_size = RENDER_PROBE_BUFFER_OFFSET + 2 * RENDER_PROBE_VIEW_STRIDE
    if specops_menu:
        if MENU_DATA_OFFSET < virtual_size:
            raise ValueError("Menu data overlaps relocated player or camera data")
        virtual_size = MENU_DATA_OFFSET + MENU_STORAGE_SIZE
    context_data = 0
    spatial_data = 0
    hud_data = 0
    if composite_views:
        context_offset = max(PLAYER_CONTEXT_MIN_OFFSET, align(virtual_size, 16))
        context_data = new_input + context_offset
        virtual_size = context_offset + player_bindings.CONTEXT_SIZE + player_bindings.HANDLE_MAP_SIZE
        spatial_data = new_input + align(virtual_size,16)
        audio_layout = Path(__file__).with_name("split_audio_layout.h").read_text()
        audio_bytes = int(next(line.split()[-1] for line in audio_layout.splitlines()
                               if line.startswith("#define AUDIO_STORAGE_BYTES ")))
        virtual_size = spatial_data - new_input + audio_bytes
        hud_data = new_input + virtual_size
        virtual_size += 0x80000  # guest HUD menus, transition data and item windows
        virtual_size += 440
    if resolve_split_views:
        # Native model commands reserve space in two adjacent scratch arrays.
        # Two views can reserve more than either array holds. Keep the allocator
        # and its per-frame counters, but separate the arrays in both backends.
        arena_offset = align(virtual_size, 64)
        model_arenas = {
            0xCB580: new_input + arena_offset,
            0xE6580: new_input + arena_offset + SPLIT_MODEL_ARENA_SIZE,
        }
        model_edits = [(address, instruction, native_offset, model_arenas[native_offset] - BACKEND_DATA_BASE)
                       for address, instruction, native_offset in MODEL_ARENA_ADDRESSES]
        # These two producers clamp their writes to the legacy single-view
        # capacities. Increase both limits along with their backing arrays.
        index_start = arena_offset + 2 * SPLIT_MODEL_ARENA_SIZE
        draw_start = index_start + SPLIT_MODEL_ARENA_SIZE
        arena_end = draw_start + 2 * SPLIT_MODEL_ARENA_SIZE
        if arena_end - arena_offset > BACKEND_DATA_STRIDE:
            raise ValueError("Split-screen model arenas overlap the other backend")
        for limit, capacity, address, instruction in MODEL_VERTEX_RESERVATIONS:
            model_edits.extend((
                (limit, "3D", 0xD400, 2 * 0xD400),
                (capacity, "B9", 0xD400, 2 * 0xD400),
                (address, instruction, 0x77180, new_input + index_start - BACKEND_DATA_BASE),
            ))
        for limit, capacity, address in MODEL_DRAW_RESERVATIONS:
            model_edits.extend((
                (limit, "3D", 0x2680, 2 * 0x2680),
                (capacity, "B9", 0x2680, 2 * 0x2680),
                (address, "8D 84 40", 0x12330, (new_input + draw_start - BACKEND_DATA_BASE) // 8),
            ))
        for address, instruction, native_offset, relocated in model_edits:
            rva = address - opt.ImageBase
            prefix = bytes.fromhex(instruction)
            expected = prefix + struct.pack("<I", native_offset)
            if pe.get_data(rva, len(expected)) != expected:
                raise ValueError(f"Unverified model arena address at 0x{address:X}")
            offset = pe.get_offset_from_rva(rva + len(prefix))
            struct.pack_into("<I", staged, offset, relocated)
        virtual_size = BACKEND_DATA_STRIDE + arena_end
    # A read/write, non-executable PE section with zero backing on disk.
    struct.pack_into("<8sIIIIIIHHI", staged, section_header, INPUT_SECTION, virtual_size,
                     section_start, 0, 0, 0, 0, 0, 0, 0xC0000080)
    image_size = align(section_start + virtual_size, opt.SectionAlignment)
    section_count = pe.FILE_HEADER.NumberOfSections + 1
    if executable_probe:
        code_rva = image_size
        code_va = opt.ImageBase + code_rva
        code = b""
        guest_input_address = 0
        spawn_select_address = 0
        audio_hud_address = 0
        context_address = 0
        spatial_address = 0
        scene_address = 0
        if composite_views:
            local_menu = new_input + MENU_DATA_OFFSET if specops_menu else 0
            menu_define = f"-DMENU_DATA_ADDRESS={local_menu:#x}"
            compositor = assemble_native_component(code_va + SPLIT_COMPOSITOR_ENTRY,
                                                   "split_view_present.cpp", "compose_split_view")
            guest_input_offset = align(SPLIT_COMPOSITOR_ENTRY + len(compositor), 16)
            guest_input_address = code_va + guest_input_offset
            guest_input = assemble_native_component(guest_input_address,
                                                    "split_guest_input.cpp", "build_guest_input",
                                                    (menu_define, f"-DINPUT_CONTEXT={code_va+0x27f0:#x}"))
            spawn_select_offset = align(guest_input_offset + len(guest_input), 16)
            spawn_select_address = code_va + spawn_select_offset
            spawn_select = assemble_native_component(spawn_select_address,
                                                     "split_spawn_select.cpp", "handle_split_spawn", (menu_define,))
            audio_hud_offset = align(spawn_select_offset + len(spawn_select), 16)
            audio_hud_address = code_va + audio_hud_offset
            audio_hud = assemble_native_component(audio_hud_address,
                                                  "split_hud_placement.cpp", "split_hud",
                                                  (f"-DHUD_DATA={hud_data:#x}",
                                                   f"-DHUD_INTERFACE={new_input+INTERFACE_OFFSET:#x}"))
            context_offset = align(audio_hud_offset + len(audio_hud), 16)
            context_address = code_va + context_offset
            context = assemble_native_component(context_address, "split_player_context.cpp",
                                                "split_player_context",
                                                (menu_define, f"-DPLAYER_CONTEXT_DATA={context_data:#x}",
                                                 f"-DLOCAL_CLIENT_BASE={new_input + CLIENT_OFFSET:#x}",
                                                 f"-DLOCAL_CLIENT_STRIDE={CLIENT_STRIDE:#x}",
                                                 f"-DLOCAL_CONNECTION_BASE={new_input + CONNECTION_OFFSET:#x}",
                                                 f"-DLOCAL_ENTITY_PROJECT={code_va + LOCAL_ENTITY_PROJECT_ENTRY:#x}"))
            spatial_offset = align(context_offset + len(context),16)
            spatial_address = code_va + spatial_offset
            spatial = assemble_native_component(spatial_address, "split_spatial_audio.cpp", "spatial_audio",
                                                (f"-DSPATIAL_AUDIO_DATA={spatial_data:#x}",))
            scene_offset = align(spatial_offset + len(spatial), 16)
            scene_address = code_va + scene_offset
            scene = assemble_native_component(scene_address, "split_local_scene.cpp", "submit_local_scene",
                (f"-DVIEW_STORAGE={new_input + RENDER_PROBE_BUFFER_OFFSET:#x}",
                 f"-DVIEW_STRIDE={RENDER_PROBE_VIEW_STRIDE:#x}",
                 f"-DTRACE_LOCAL_SCENE={int(capture_split_frames or independent_input_probe)}",
                 f"-DVIEW_COUNTS={render_data + 984:#x}"))
        if second_command_probe:
            connection = new_input + CONNECTION_OFFSET + CONNECTION_STRIDE + 8
            client = new_input + CLIENT_OFFSET + CLIENT_STRIDE
            code = assemble_command_probe(code_va, connection, client, pulse_after_spawn, render_data,
                                          shared_render_context, resolve_split_views, capture_split_frames,
                                          independent_input_probe, native_view_partition, alternate_views,
                                          composite_views, guest_input_address,
                                          new_input + MENU_DATA_OFFSET if specops_menu else 0,
                                          spawn_select_address, audio_hud_address, context_address, context_data,
                                          spatial_address, spatial_data, hud_data, scene_address)
        if composite_views:
            if len(code) > SPLIT_COMPOSITOR_ENTRY:
                raise ValueError("The command probe overlaps the compositor")
            code += b"\xCC" * (SPLIT_COMPOSITOR_ENTRY - len(code))
            code += compositor
            code += b"\xCC" * (guest_input_offset - len(code))
            code += guest_input
            code += b"\xCC" * (spawn_select_offset - len(code))
            code += spawn_select
            code += b"\xCC" * (audio_hud_offset - len(code))
            code += audio_hud
            code += b"\xCC" * (context_offset - len(code))
            code += context
            code += b"\xCC" * (spatial_offset - len(code))
            code += spatial
            code += b"\xCC" * (scene_offset - len(code))
            code += scene
            if specops_menu:
                pose_offset = align(len(code), 16)
                pose_address = code_va + pose_offset
                code += b"\xCC" * (pose_offset - len(code))
                code += assemble_native_component(pose_address, "split_campaign_pose.cpp",
                                                  "campaign_pose", (menu_define,))
            routes_offset = align(len(code), 16)
            routes_address = code_va + routes_offset
            code += b"\xCC" * (routes_offset - len(code))
            code += assemble_native_component(routes_address, "split_audio_events.S", "split_audio_routes",
                                              (f"-DAUDIO_ROUTES_BASE={routes_address:#x}",
                                               f"-DPLAYER_CONTEXT_ENTRY={context_address:#x}",
                                               f"-DSPATIAL_AUDIO_ENTRY={spatial_address:#x}",
                                               f"-DSPATIAL_AUDIO_DATA={spatial_data:#x}",
                                               f"-DPLAYER_CONTEXT_DATA={context_data:#x}",
                                               "-Wno-unused-command-line-argument"))
            code = bytearray(code)
            player_bindings.bind_player_contexts(pe, staged, decoded, context_data, code_va, code, context_address)
        if specops_menu:
            menu_offset = align(len(code), 16)
            menu_address = code_va + menu_offset
            code += b"\xCC" * (menu_offset - len(code))
            code += assemble_menu_probe(
                menu_address,
                new_input + MENU_DATA_OFFSET,
                guest_input_address,
                (render_data + 560) if render_data else 0,
                new_input + CONNECTION_OFFSET,
                context_address, audio_hud_address,
            )
            if composite_views:
                for site, original, entry in (
                    # Preserve the engine's original lookup as the fallback.
                    *((site, 0x4FF000, 0x290) for site in (0x46DF93, 0x53A8A4, 0x549229, 0x61355F)),
                    (0x627F8B, 0x539500, 0x2A0), (0x628090, 0x539500, 0x2A0),
                    *((site, 0x5323C0, 0x2C0) for site in (0x4DB3FA,0x49D11D,0x511A0A,0x57C1AF)),
                    *((site, 0x47DFA0, 0x2D0) for site in (0x41DFD7,0x4E93CF,0x49D193)),
                    # Apply one layout pass before stock line wrapping and alignment.
                    (0x61F25E, 0x54C240, 0x2E0),
                    (0x61F303, 0x434480, 0x320),
                    (0x61F35D, 0x47B220, 0x340),
                    (0x429DEA, 0x4E9350, 0x360),
                    (0x444691, 0x4E9350, 0x360),
                    (0x4D98DB, 0x4DFD30, 0x370),  # native menu key dispatch
                    (0x6259C8, 0x623C60, 0x3C0),  # evaluated sidebar decorations
                    (0x61A2F0, 0x47A4B0, 0x3E0),  # local store containment
                    # Item window bounds for hover, confirmation and button events.
                    *((site, 0x61A2D0, 0x410) for site in (0x623AD8, 0x623C29, 0x4E028D, 0x624757)),
                    (0x4786D7, 0x4D48F0, 0x400),  # align Campaign cursor tip
                    (0x5386D0, 0x52E810, 0x440),  # pointer moved
                    (0x682828, 0x6826D0, 0x300),  # complete in-game dialogue text
                    (0x423B7A, 0x4343A0, 0x270),  # compass arc in the active HUD
                    (0x61522E, 0x4A2860, 0x280),  # stance opacity in the same HUD
                    (0x57F58E, 0x416150, 0x100),  # active camera's in-game UI
                    (0x55FE7B, 0x416150, 0x100),  # HUD overlays suppressed by a private menu
                    (0x41424E, 0x427050, 0x3F0),  # scripted HUD elements with hide-in-menu flag
                    (0x57F5AC, 0x4B6640, 0x180), (0x57F5B9, 0x478540, 0x180),
                    (0x6147EA, 0x4B75E0, 0x110), (0x61491A, 0x4B75E0, 0x110),
                    (0x64E6C3, 0x52D7B0, 0x120),  # seed the local server's profile
                    (0x613B83, 0x4566D0, 0x170),  # integer HUD local variable
                    (0x61F70C, 0x4D6DA0, 0x190), (0x61F6C7, 0x4D6DA0, 0x190),
                    (0x4E89B4, 0x566E50, 0x1A0),
                    (0x501684, 0x4E2370, 0x1C0), (0x4FC6DA, 0x446D40, 0x1D0),
                    *((site, 0x51B100, 0x1E0) for site in (0x428FAC,0x51F6AE,0x5342E1)),
                    (0x4D1C3D, 0x6824F0, 0x1F0),
                    (0x43873E, 0x4AF140, 0x200), # PC binding script notification
                    (0x438EB9, 0x4A5F70, 0x210), (0x438ED5, 0x4A5F70, 0x210),
                    (0x62E7EB, 0x47E700, 0x220), (0x54BA30, 0x541020, 0x230),
                    (0x57E493, 0x416150, 0x240), # physical PC controls in private stores
                    *((site,0x410AD0,0x250) for site in (0x438930,0x43894E,0x43896C,0x43898A)),
                    *((site,0x44EC40,0x260) for site in (0x43893F,0x43895D,0x43897B,0x438999)),
                    (0x4DDAD5, 0x4B4FF0, 0xE0), (0x4DEB8C, 0x56D4F0, 0xF0),
                    (0x56C1BD, 0x414B50, 0x60), (0x56C297, 0x488FB0, 0x80),
                    (0x56E5C0, 0x52BF60, 0xA0), (0x56C307, 0x4AB920, 0xB0),
                    *((site, 0x457C90, 0xD0) for site in (
                        0x61AF38, 0x61CC28, 0x56C16F, 0x56C206, 0x56C241, 0x56C2AE, 0x56C31E)),
                ):
                    rva = site - opt.ImageBase
                    if pe.get_data(rva,5) != b"\xe8" + struct.pack("<i",original-site-5):
                        raise ValueError(f"Unexpected script menu call at {site:#x}")
                    pos = pe.get_offset_from_rva(rva)+1
                    struct.pack_into("<i",staged,pos,menu_address+entry-site-5)
                for site, original, entry in (
                    (0x617D21, "8B BC 24 28 01 00 00", 0x130),
                    (0x617D8C, "8B 8C 24 30 01 00 00", 0x150),
                ):
                    rva = site - opt.ImageBase
                    if pe.get_data(rva, 7) != bytes.fromhex(original):
                        raise ValueError(f"Unexpected UI expression instruction at {site:#x}")
                    pos = pe.get_offset_from_rva(rva)
                    staged[pos:pos+7] = b"\xe9" + struct.pack("<i", menu_address+entry-site-5) + b"\x90\x90"
            menu_rva = MENU_OPEN - opt.ImageBase
            if pe.get_data(menu_rva, 7) != bytes.fromhex("51 53 55 56 33 ED 57"):
                raise ValueError("The original menu-open entry could not be verified")
            hook = pe.get_offset_from_rva(menu_rva)
            staged[hook:hook + 7] = b"\xE9" + struct.pack("<i", menu_address - MENU_OPEN - 5) + b"\x90\x90"
            join_rva = MENU_JOIN_FRAME - opt.ImageBase
            if pe.get_data(join_rva, 6) != bytes.fromhex("8B 4C 24 08 8B C1"):
                raise ValueError("The original UI frame entry could not be verified")
            join_hook = pe.get_offset_from_rva(join_rva)
            join_distance = menu_address + MENU_JOIN_ENTRY - MENU_JOIN_FRAME - 5
            staged[join_hook:join_hook + 6] = b"\xE9" + struct.pack("<i", join_distance) + b"\x90"
        raw_start = align(len(staged), opt.FileAlignment)
        raw_size = align(len(code), opt.FileAlignment)
        staged.extend(bytes(raw_start - len(staged)))
        staged.extend(code)
        staged.extend(bytes(raw_size - len(code)))
        struct.pack_into("<8sIIIIIIHHI", staged, section_header + 40, COMMAND_PROBE_SECTION,
                         len(code), code_rva, raw_size, raw_start, 0, 0, 0, 0, 0x60000020)
        image_size = align(code_rva + len(code), opt.SectionAlignment)
        section_count += 1
        struct.pack_into("<I", staged, opt.get_field_absolute_offset("SizeOfCode"), opt.SizeOfCode + raw_size)
        if second_command_probe:
            tail_rva = COMMAND_FRAME_TAIL - opt.ImageBase
            if pe.get_data(tail_rva - 2, 7) != bytes.fromhex("33 C0 E9 91 88 17 00"):
                raise ValueError("The original P1 command-frame tail could not be verified")
            struct.pack_into("<i", staged, pe.get_offset_from_rva(tail_rva + 1),
                             code_va - (COMMAND_FRAME_TAIL + 5))
        if render_probe:
            render_rva = WORLD_VIEW_CALL - opt.ImageBase
            if pe.get_data(render_rva, 5) != bytes.fromhex("E8 1D 63 04 00"):
                raise ValueError("The native world render call could not be verified")
            struct.pack_into("<i", staged, pe.get_offset_from_rva(render_rva + 1),
                             code_va + RENDER_PROBE_ENTRY - (WORLD_VIEW_CALL + 5))
            error_rva = RENDER_RESOURCE_ERROR - opt.ImageBase
            if pe.get_data(error_rva, 11) != bytes.fromhex("8B 44 24 08 8B 0C 85 2C 35 1D 02"):
                raise ValueError("The native render resource error entry could not be verified")
            error_offset = pe.get_offset_from_rva(error_rva)
            entry = RENDER_PROBE_BINDING_TRACE_ENTRY if resolve_split_views else RENDER_PROBE_ERROR_ENTRY
            jump = code_va + entry - (RENDER_RESOURCE_ERROR + 5)
            staged[error_offset:error_offset + 11] = b"\xe9" + struct.pack("<i", jump) + b"\x90" * 6
        if resolve_split_views:
            target_rva = WORLD_VIEW_TARGET_INIT - opt.ImageBase
            if pe.get_data(target_rva, 10) != bytes.fromhex("C7 83 80 09 00 00 10 00 00 00"):
                raise ValueError("The native world target initialization could not be verified")
            target_offset = pe.get_offset_from_rva(target_rva)
            jump = code_va + RENDER_PROBE_RESOLVE_ENTRY - (WORLD_VIEW_TARGET_INIT + 5)
            staged[target_offset:target_offset + 10] = b"\xE9" + struct.pack("<i", jump) + b"\x90" * 5
        if resolve_split_views or composite_views:
            present_rva = WORLD_PRESENT_RESULT - opt.ImageBase
            if pe.get_data(present_rva, 10) != bytes.fromhex("89 45 EC C7 45 FC FF FF FF FF"):
                raise ValueError("The native swap-chain response could not be verified")
            present_offset = pe.get_offset_from_rva(present_rva)
            jump = code_va + RENDER_PROBE_PRESENT_ENTRY - (WORLD_PRESENT_RESULT + 5)
            staged[present_offset:present_offset + 10] = b"\xE9" + struct.pack("<i", jump) + b"\x90" * 5
            postfx_rva = WORLD_POSTFX_PASS - opt.ImageBase
            if pe.get_data(postfx_rva, 8) != bytes.fromhex("83 C4 38 E8 B9 2C F8 FF"):
                raise ValueError("The native world postprocessing transition could not be verified")
            postfx_offset = pe.get_offset_from_rva(postfx_rva)
            jump = code_va + RENDER_PROBE_POSTFX_ENTRY - (WORLD_POSTFX_PASS + 5)
            staged[postfx_offset:postfx_offset + 8] = b"\xE9" + struct.pack("<i", jump) + b"\x90" * 3
        if composite_views:
            builtin_rva = SCRIPT_SPLIT_SCREEN_BUILTIN - opt.ImageBase
            if pe.get_data(builtin_rva, 12) != struct.pack("<3I", 0x11F, 0x5DEA10, 0):
                raise ValueError("The native issplitscreen script builtin could not be verified")
            builtin_pointer = pe.get_offset_from_rva(builtin_rva + 4)
            struct.pack_into("<I", staged, builtin_pointer, code_va + SCRIPT_SPLIT_SCREEN_ENTRY)
            for site, stock_instruction, entry in (
                (0x4B249D, "E8 5E 7F 00 00", 0x1EC0),
                (0x4B24F4, "E8 C7 34 00 00", 0x1EE0),
                (0x5B63DD, "E8 1E 40 F0 FF", 0x1EC0),
                (0x5B660F, "E8 AC F3 EF FF", 0x1EE0),
                (0x5CC3EC, "E8 BF 9E E9 FF", 0x2040), # first-person hand archive
                (0x5CCD82, "E8 E9 05 E6 FF", 0x2080), # restore hands of archive owner
                (0x539B63, "E8 28 C3 01 00", 0x20C0), # client state archive
                (0x51B45E, "E8 8D DB F4 FF", 0x2100), # per-seat snapshot update
                (0x5304C3, "E8 28 8B F3 FF", 0x2100),
                (0x48C805, "E8 96 85 FE FF", 0x2140), # first world snapshot
                (0x530515, "E8 C6 31 EF FF", 0x2180), # end of snapshot
                (0x57F75F, "E8 1C 24 FB FF", 0x21C0), # seat frame and event history
                (0x52DF27, "E8 F4 68 F3 FF", 0x2200), # viewmodel teardown
                (0x538064, "E8 B7 C7 F2 FF", 0x2200),
                (0x4F3D09, "E8 D2 34 24 00", 0x2240), # cg level reset
                (0x4F3F55, "E8 B6 23 02 00", 0x2380),
                (0x4F3FCE, "E8 8D 7F 03 00", 0x2340),
                (0x485B59, "E8 A2 9E F8 FF", 0x24F0), # both HUD lists registered
                (NATIVE_GAME_FRAME, "E8 F4 FD FF FF", CAMERA_SCOPE_ENTRY),
                (NATIVE_CAMERA_STATE_LOAD, "A1 90 4C 98 00", CAMERA_SELECT_ENTRY),
                (0x442D1C, "E8 6F 13 FE FF", 0x2860), # shared world shake, independent cameras
                (0x42C3AE, "A1 A0 50 98 00", 0xC70), # per-seat shellshock update
                (0x42C409, "D9 EE 83 C4 10", 0xCB8), # return to the shared frame
                (0x42C375, "E8 76 AC 07 00", 0x2880), # advance this camera's vision blends
                (0x42C387, "E8 C4 44 08 00", 0x1DA0), # previous seat's visibility origin
                (0x42C87F, "E8 AC 8F 14 00", 0x1DD0), # camera of the submitting local player
                (0x42C890, "E8 EB AA 09 00", 0x2480), # first-person pose for that same view
                (NATIVE_SCENE_VIEWER, "E8 72 6E 13 00", CAMERA_VIEWER_ENTRY),
                (NATIVE_ACTOR_VIEWER, "E8 BA 04 06 00", CAMERA_VIEWER_ENTRY),
                (NATIVE_SCENE_EFFECTS, "E8 FD E8 0C 00", CAMERA_EFFECTS_ENTRY),
                (NATIVE_SOUND_LISTENER, "E8 34 4F 07 00", CAMERA_LISTENER_ENTRY),
                (0x571025, "E8 06 08 F3 FF", 0x1F90),
                (NATIVE_CALC_FOV_TAN, "E8 CE 05 FA FF", CAMERA_FOV_ENTRY),
                (NATIVE_CLIENT_SPAWN_SELECT, "E8 39 A9 02 00", CLIENT_SPAWN_POINT_ENTRY),
                (NATIVE_CLIENT_END_FRAME, "E8 7B CB F2 FF", CLIENT_END_FRAME_ENTRY),
                (NATIVE_WM_KEYDOWN_MAPKEY, "E8 16 E0 22 00", KEY_FILTER_ENTRY),
                (NATIVE_WM_KEYUP_MAPKEY, "E8 DF DF 22 00", KEY_FILTER_UP_ENTRY),
                (NATIVE_SND_ATTENUATE_DIST, "E8 D0 E7 02 00", SND_NEAREST_DIST_ENTRY),
                (NATIVE_SND_CHAN_VOL_DIST, "E8 CB 5B E1 FF", SND_NEAREST_DIST_ENTRY),
                (NATIVE_SND_START_ALIAS_DIST, "E8 E1 08 D9 FF", SND_NEAREST_DIST_ENTRY),
                (0x54C5FC, "E8 5F F3 01 00", PRIMARY_PREDICTION_ENTRY),
                (0x4C3044, "E8 27 5E FF FF", PRIMARY_POST_PREDICTION_ENTRY),
                *(((0x4C7470, "E8 8B 73 FB FF", 0x1F00),
                   (0x47EB07, "E8 24 CA 0A 00", 0x1F40)) if capture_split_frames else ()),
            ):
                original_instruction = bytes.fromhex(stock_instruction)
                rva = site - opt.ImageBase
                if pe.get_data(rva, 5) != original_instruction:
                    raise ValueError(f"Unverified split-screen call site at 0x{site:X}")
                offset = pe.get_offset_from_rva(rva)
                opcode = b"\xE8" if original_instruction[0] == 0xE8 else b"\xE9"
                jump = code_va + entry - (site + 5)
                staged[offset:offset + 5] = opcode + struct.pack("<i", jump)
            # Inline adapters replay whole verified native instructions.
            for site, stock_hex, entry in (
                (0x458655, "8B 72 0C DC 15 60 86 85 00", 0x2418),
                (0x5774C4, "D9 83 38 03 00 00", 0x24B0), # first-person ADS blend (x87)
                (0x562077, "05 00 F8 FF FF", 0x1E60),
                (0x4F3D8E, "8B 44 24 34 8B 0D 30 61 A7 00", 0x22C0),
                (0x4F3F04, "81 C5 60 26 00 00", 0x22E0),
                (0x48571F, "69 C0 98 22 00 00", 0x2300),
                (0x48579B, "81 C7 60 26 00 00", 0x2320),
                (0x4F3FFB, "81 C7 60 26 00 00", 0x2360),
                (0x539510, "83 3D C4 CE 7B 01 00", 0x23C0),
                (0x6B2C66, "D9 05 28 69 81 02", 0x2000),
                (0x4649D1, "B8 70 DD B4 00", 0x15D0),
                (0x4649D7, "B8 90 DC B4 00", 0x15A0),
                (0x47A4B0, "B8 90 DC B4 00", 0x15A0),
            ):
                expected = bytes.fromhex(stock_hex)
                offset = pe.get_offset_from_rva(site - opt.ImageBase)
                if staged[offset:offset + len(expected)] != expected:
                    raise ValueError(f"Unverified player lifetime instruction at {site:#x}")
                distance = code_va + entry - site - 5
                staged[offset:offset + len(expected)] = (b"\xE9" + struct.pack("<i", distance)).ljust(len(expected), b"\x90")
            for site, stock, entry in (
                (0x41411A, "E8 71 FF 00 00", 0xA0), # personal camera shakes
                (0x4BCB85, "E8 06 75 F6 FF", 0xA0),
                (0x505740, "E8 4B E9 F1 FF", 0xA0),
                (0x562F93, "E8 F8 10 EC FF", 0xA0),
                (0x44CB71, "E8 AA D4 11 00", 0xA8), # guest damage feedback
                (0x42C9A3, "E8 88 37 07 00", 0xB0), # camera-local target projection
                (0x42C404, "E8 B7 D9 07 00", 0x88), # logical effects client
                (0x4A9DE7, "E8 94 69 0C 00", 0x90), # update shared effect mix
                (0x4A9E0D, "E8 1E 69 0C 00", 0x98), # release only after both end
                (0x42C47D, "E8 8E 6B 09 00", 0x78),
                (0x42694A, "E8 81 B8 09 00", 0x00),
                (0x44CB7B, "E8 30 D7 11 00", 0x08),
                (0x45B957, "FF 81 94 00 00 00", 0x80),
                (0x63F6DE, "FF 86 94 00 00 00", 0x10),
                (0x42814B, "E8 60 D0 00 00", 0x18),
                (0x6B2E00, "83 EC 50 53 83 CB FF", 0x20),
                (0x4506AB, "E8 80 AB FB FF", 0x28),
                (0x40F0C0, "B8 30 69 81 02", 0x30),
                (0x6B3FA0, "B8 30 69 81 02", 0x38),
                (0x4C4D2E, "8B F0 A1 34 69 81 02", 0x40),
                (0x531794, "E8 57 5B F9 FF", 0x68),
                (0x62D7A9, "E8 E2 2A E3 FF", 0x70),
                (0x535211, "89 56 0C 8B 07", 0x48),
                (0x6B22CA, "83 7C 24 18 00", 0x50),
                (0x6B3449, "8D 0C B5 F8 68 81 02", 0x58),
                (0x6B5FA5, "D9 04 95 F8 68 81 02 8D 04 95 F8 68 81 02", 0x60),
            ):
                original = bytes.fromhex(stock)
                pos = pe.get_offset_from_rva(site - opt.ImageBase)
                if staged[pos:pos + len(original)] != original:
                    raise ValueError(f"Unexpected audio instruction at {site:#x}")
                opcode = b"\xe8" if original[0] == 0xe8 else b"\xe9"
                patch = opcode + struct.pack("<i", routes_address + entry - site - 5)
                staged[pos:pos + len(original)] = patch.ljust(len(original), b"\x90")
            # Dual-camera 3D audio + universal 2D aspect/HUD hooks
            for site, stock_hex, entry in (
                (0x546BF6, "83 C4 1C C3 CC", 0x2840),
                (NATIVE_SND_DIST_SQ, "83 EC 14 80 3D 30 69 81 02 00", SND_DIST_SQ_ENTRY),
                (NATIVE_SND_3D_UPDATE, "83 EC 18 56 8B 74 24 24", SND_3D_UPDATE_ENTRY),
                (NATIVE_SND_3D_PAN, "83 EC 18 8B 4C 24 20", SND_3D_PAN_ENTRY),
                (NATIVE_SND_IS_IN_RANGE, "D9 05 F8 68 81 02", SND_IS_IN_RANGE_ENTRY),
                (NATIVE_SND_STOP_OLDEST, "D9 05 F8 68 81 02", SND_STOP_OLDEST_ENTRY),
                (NATIVE_SND_RESET_LISTENER, "8B 4C 24 04 8B C1", SND_RESET_LISTENER_ENTRY),
            ):
                expected = bytes.fromhex(stock_hex)
                rva = site - opt.ImageBase
                if pe.get_data(rva, len(expected)) != expected:
                    raise ValueError(f"Unverified audio hook site at 0x{site:X}")
                off = pe.get_offset_from_rva(rva)
                jump = code_va + entry - (site + 5)
                staged[off:off + len(expected)] = b"\xE9" + struct.pack("<i", jump) + b"\x90" * (len(expected) - 5)
            # Native local players are submitted by CG_AddLocalPlayers. Preserve the
            # stock snapshot filter so the general scene cannot draw a second body.
            # Upgrade G_InitGame local count init to also force solo_play=0 & ui_online_coop=0 in local Survival.
            if two_player_probe:
                ginit_rva = LOCAL_COUNT_INSTRUCTION - opt.ImageBase
                ginit_off = pe.get_offset_from_rva(ginit_rva)
                ginit_jump = code_va + G_INIT_GAME_ENTRY - (LOCAL_COUNT_INSTRUCTION + 5)
                staged[ginit_off:ginit_off + 10] = b"\xE8" + struct.pack("<i", ginit_jump) + b"\x90" * 5
                if specops_menu:
                    for site in (0x47bfb9,0x4bdac4):
                        offset = pe.get_offset_from_rva(site - opt.ImageBase)
                        if staged[offset:offset+5] != b"\xe8"+struct.pack("<i",0x630b50-site-5):
                            raise ValueError(f"Unexpected skeleton builder at {site:#x}")
                        staged[offset:offset+5] = b"\xe8"+struct.pack("<i",pose_address-site-5)
                    offset = pe.get_offset_from_rva(0x5bbed0 - opt.ImageBase)
                    if staged[offset:offset+5] != b"\xe8"+struct.pack("<i",0x42cc20-0x5bbed5):
                        raise ValueError("Unexpected player model lookup")
                    staged[offset:offset+5] = b"\xe8"+struct.pack("<i",code_va+0x1550-0x5bbed5)
                    offset = pe.get_offset_from_rva(0x52ef07 - opt.ImageBase)
                    if staged[offset:offset+5] != b"\xe8"+struct.pack("<i",0x5c4750-0x52ef0c):
                        raise ValueError("Unexpected campaign actor update")
                    staged[offset:offset+5] = b"\xe8"+struct.pack("<i",code_va+0x2610-0x52ef0c)
                    offset = pe.get_offset_from_rva(0x55f8a9 - opt.ImageBase)
                    if staged[offset:offset+5] != b"\xe8"+struct.pack("<i",0x4fc8e0-0x55f8ae):
                        raise ValueError("Unexpected overhead label lookup")
                    staged[offset:offset+5] = b"\xe8"+struct.pack("<i",code_va+0x2648-0x55f8ae)
                    for target, literal, sites in (
                        (0x2680,0x853fb8,(0x48083f,0x48089e,0x6199dc,0x61a054)),
                        (0x26b0,0x867e0c,(0x549a76,)),
                        (0x26e0,0x865074,(0x61a079,)),
                        (0x2710,0x838988,(0x61a119,0x64e4ac)),
                        (0x2740,0x8669c0,(0x61a153,0x64e46c)),
                        (0x2770,0x843610,(0x55661e,)),
                    ):
                        for site in sites:
                            offset = pe.get_offset_from_rva(site - opt.ImageBase)
                            if staged[offset:offset+5] != b"\x68"+struct.pack("<I",literal):
                                raise ValueError(f"Unexpected campaign path at {site:#x}")
                            staged[offset:offset+5] = b"\xe8"+struct.pack("<i",code_va+target-site-5)
            exclude_rva = NATIVE_ENTITY_EXCLUDE - opt.ImageBase
            exclude_expected = bytes.fromhex("A9 00 00 00 10 74 04 85 DB 74 60 A9 00 00 00 20 74 05 83 FB 01 74 54")
            if pe.get_data(exclude_rva, len(exclude_expected)) != exclude_expected:
                raise ValueError("The native entity visibility flags could not be verified")
            exclude_offset = pe.get_offset_from_rva(exclude_rva)
            exclude_jump = code_va + CAMERA_ENTITY_EXCLUDE_ENTRY - (NATIVE_ENTITY_EXCLUDE + 5)
            staged[exclude_offset:exclude_offset + len(exclude_expected)] = (
                b"\xE9" + struct.pack("<i", exclude_jump) + b"\x90" * (len(exclude_expected) - 5)
            )
            shutdown_rva = RENDER_TARGET_SHUTDOWN - opt.ImageBase
            expected = bytes.fromhex("56 57 33 FF 39 3D F4 05 1D 02")
            if pe.get_data(shutdown_rva, len(expected)) != expected:
                raise ValueError("The native render-target shutdown could not be verified")
            offset = pe.get_offset_from_rva(shutdown_rva)
            jump = code_va + COMPOSITOR_SHUTDOWN_ENTRY - (RENDER_TARGET_SHUTDOWN + 5)
            staged[offset:offset + len(expected)] = b"\xe9" + struct.pack("<i", jump) + b"\x90" * 5
            reset_rva = WORLD_FRAME_RESET - opt.ImageBase
            if pe.get_data(reset_rva, 6) != bytes.fromhex("89 98 48 19 04 00"):
                raise ValueError("The native frame reset could not be verified")
            offset = pe.get_offset_from_rva(reset_rva)
            jump = code_va + RENDER_PROBE_FRAME_ENTRY - (WORLD_FRAME_RESET + 5)
            staged[offset:offset + 6] = b"\xE9" + struct.pack("<i", jump) + b"\x90"
        if capture_split_frames or composite_views:
            capture_rva = WORLD_PRESENT_BUFFER - opt.ImageBase
            if pe.get_data(capture_rva, 6) != bytes.fromhex("8B 80 FC 05 1D 02"):
                raise ValueError("The native swap-chain load could not be verified")
            capture_offset = pe.get_offset_from_rva(capture_rva)
            jump = code_va + RENDER_PROBE_CAPTURE_ENTRY - (WORLD_PRESENT_BUFFER + 5)
            staged[capture_offset:capture_offset + 6] = b"\xE9" + struct.pack("<i", jump) + b"\x90"


    struct.pack_into("<H", staged, pe.FILE_HEADER.get_field_absolute_offset("NumberOfSections"),
                     section_count)
    for field, value in (
        ("SizeOfImage", image_size),
        ("SizeOfUninitializedData", opt.SizeOfUninitializedData + virtual_size),
    ):
        struct.pack_into("<I", staged, opt.get_field_absolute_offset(field), value)

    staged_pe = pefile.PE(data=bytes(staged), fast_load=True)
    added = staged_pe.sections[len(pe.sections)]
    if (added.Name.rstrip(b"\0") != INPUT_SECTION or added.VirtualAddress != section_start or
            added.Misc_VirtualSize != virtual_size or added.SizeOfRawData != 0 or
            added.Characteristics != 0xC0000080):
        raise ValueError("The test section did not round-trip through the PE parser")
    if executable_probe:
        executable = staged_pe.sections[-1]
        if (executable.Name.rstrip(b"\0") != COMMAND_PROBE_SECTION or executable.VirtualAddress != code_rva or
                executable.Characteristics != 0x60000020 or executable.get_data()[:len(code)] != code):
            raise ValueError("The command-probe section did not round-trip through the PE parser")
    struct.pack_into("<I", staged, opt.get_field_absolute_offset("CheckSum"),
                     staged_pe.generate_checksum())
    return bytes(staged), new_input


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("stock", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--command-queues", action="store_true",
                        help="also relocate the local command and snapshot queues")
    parser.add_argument("--connection-state", action="store_true",
                        help="also relocate the local connection blocks (requires --command-queues)")
    parser.add_argument("--client-state", action="store_true",
                        help="also relocate client state and user-command history (requires --connection-state)")
    parser.add_argument("--two-player-probe", action="store_true",
                        help="test local server admission for two players in an isolated copy")
    parser.add_argument("--interface-state", action="store_true",
                        help="also relocate and clear two interface contexts (requires --client-state)")
    parser.add_argument("--guard-interface-events", action="store_true",
                        help="skip unassigned menu event entries (requires --interface-state)")
    parser.add_argument("--primary-hud-probe", action="store_true",
                        help="register PC HUD assets once (composite views build a private guest HUD)")
    parser.add_argument("--local-entities", action="store_true",
                        help="also relocate the local entity pools and list heads")
    parser.add_argument("--view-state", action="store_true",
                        help="also relocate indexed view perturbation state, counters and history")
    parser.add_argument("--target-state", action="store_true",
                        help="also relocate the per-client target state")
    parser.add_argument("--second-command-probe", action="store_true",
                        help="send a short diagnostic sequence to an active second local client")
    parser.add_argument("--pulse-after-spawn", action="store_true",
                        help="delay and pace the diagnostic sequence past the initial Resistance descent")
    parser.add_argument("--independent-input-probe", action="store_true",
                        help="keep P2's command clock active and exercise each player separately")
    parser.add_argument("--render-probe", action="store_true",
                        help="submit two camera views in a local Survival match")
    parser.add_argument("--shared-render-context", action="store_true",
                        help="compare two cameras with the same local graphics context")
    parser.add_argument("--resolve-split-views", action="store_true",
                        help="bind the native resolved scene for both Survival views and their postprocessing")
    parser.add_argument("--capture-split-frames", action="store_true",
                        help="save the diagnostic swap chain during descent and landing")
    parser.add_argument("--native-view-partition", action="store_true",
                        help="exercise the native secondary view backend path")
    parser.add_argument("--alternate-views", action="store_true",
                        help="render one native camera per frame to isolate the two-view crash")
    parser.add_argument("--composite-views", action="store_true",
                        help="show both alternating cameras in independent screen halves")
    parser.add_argument("--specops-menu", action="store_true",
                        help="add the native Spec Ops profile, split-screen entry and local join menus")
    args = parser.parse_args()
    try:
        stock, output = args.stock.resolve(strict=True), args.output.resolve()
        if output.name.lower() != "iw5sp.exe" or output.is_relative_to(stock.parent):
            raise ValueError("Choose iw5sp.exe in a directory outside the original installation")
        payload, address = build_input_test(stock, args.command_queues, args.connection_state,
                                            args.client_state, args.two_player_probe, args.interface_state,
                                            args.guard_interface_events, args.primary_hud_probe,
                                            args.local_entities, args.view_state, args.target_state,
                                            args.second_command_probe, args.pulse_after_spawn,
                                            args.render_probe, args.shared_render_context,
                                            args.specops_menu, args.resolve_split_views, args.capture_split_frames,
                                            args.independent_input_probe, args.native_view_partition,
                                            args.alternate_views, args.composite_views)
        with output.open("xb") as file:
            file.write(payload)
        print(f"Built {output}")
        print(f"P1 input 0x{address:08X}, P2 input 0x{address + INPUT_STRIDE:08X}")
        if args.command_queues:
            print(f"P1 queue 0x{address + QUEUE_OFFSET:08X}, "
                  f"P2 queue 0x{address + QUEUE_OFFSET + QUEUE_STRIDE:08X}")
        if args.connection_state:
            print(f"P1 connection 0x{address + CONNECTION_OFFSET:08X}, "
                  f"P2 connection 0x{address + CONNECTION_OFFSET + CONNECTION_STRIDE:08X}")
        if args.client_state:
            print(f"P1 client 0x{address + CLIENT_OFFSET:08X}, "
                  f"P2 client 0x{address + CLIENT_OFFSET + CLIENT_STRIDE:08X}")
        if args.interface_state:
            print(f"P1 interface 0x{address + INTERFACE_OFFSET:08X}, "
                  f"P2 interface 0x{address + INTERFACE_OFFSET + INTERFACE_STRIDE:08X}")
        if args.local_entities:
            pool = address + LOCAL_ENTITY_POOL_OFFSET
            print(f"P1 local entity pool 0x{pool:08X}, "
                  f"P2 local entity pool 0x{pool + LOCAL_ENTITY_POOL_STRIDE:08X}")
        if args.view_state:
            view = address + VIEW_STATE_OFFSET
            print(f"P1 view perturbation state 0x{view:08X}, "
                  f"P2 view perturbation state 0x{view + VIEW_STATE_STRIDE:08X}")
        if args.target_state:
            target = address + TARGET_STATE_OFFSET
            print(f"P1 local target state 0x{target:08X}, "
                  f"P2 local target state 0x{target + TARGET_STATE_STRIDE:08X}")
        print(f"SHA-256 {hashlib.sha256(payload).hexdigest()}")
    except (OSError, ValueError, pefile.PEFormatError, subprocess.CalledProcessError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
