"""Sample the installed IW5SP build's local command and server entity state."""

import argparse
import ctypes as ct
from ctypes import wintypes as wt
import json
from pathlib import Path
import struct
import time

from build_input_test import (
    PLAYER_CONTEXT_MIN_OFFSET, align,
    CLIENT_BASE, CLIENT_OFFSET, CLIENT_STRIDE, CONNECTION_OFFSET, CONNECTION_STRIDE,
    EVENT_LOOP_START, INPUT_BASE, INPUT_STRIDE, INTERFACE_BASE, INTERFACE_OFFSET, INTERFACE_STRIDE,
    LOCAL_COUNT_IMMEDIATE, LOCAL_COUNT_INSTRUCTION, LOCAL_ENTITY_FREE_HEAD_OFFSET, LOCAL_ENTITY_POOL_OFFSET,
    LOCAL_ENTITY_POOL_STRIDE, LOCAL_HUD_INITIALIZATION_LIMIT, NATIVE_CALC_FOV_TAN,
    NATIVE_CLIENT_END_FRAME, NATIVE_CLIENT_SPAWN_SELECT, NATIVE_SNAPSHOT_PLAYER_FILTER,
    QUEUE_BASE, QUEUE_OFFSET, QUEUE_STRIDE,
    MENU_DATA_OFFSET, MENU_STORAGE_SIZE, MENU_JOIN_FRAME, MENU_OPEN,
    RENDER_PROBE_BUFFER_OFFSET, RENDER_PROBE_DATA_OFFSET, RENDER_PROBE_VIEW_STRIDE,
    RENDER_RESOURCE_ERROR, WORLD_FRAME_RESET, WORLD_VIEW_TARGET_INIT, WORLD_PRESENT_BUFFER, WORLD_PRESENT_RESULT,
    WORLD_POSTFX_PASS, MODEL_ARENA_ADDRESSES, MODEL_DRAW_RESERVATIONS, MODEL_VERTEX_RESERVATIONS,
    TARGET_STATE_OFFSET, VIEW_HISTORY_OFFSET, WORLD_VIEW_CALL, build_input_test,
)
from inspect_iw5 import inspect
from iw5_player_bindings import CG, CONTEXT_SIZE


IMAGE_BASE = 0x400000
SERVER_SLOTS = 0x1DFEC94
SERVER_STRIDE = 0x3E78
PLAYER_COUNT = 0x9310F0
COOP_ROUTE = 0xA98AAC
MAPNAME_DVAR = 0x1E06E80
FIRST_CONNECTION_STATE = 0xB36218
SERVER_PLAYER_CAPACITY = 0x1397EFC
SERVER_PLAYER_STATE_BASE = 0x1397ED0
FIRST_ENTITY_STATE_POINTER = 0x1197BE4
ENTITY_STRIDE = 0x270
MENU_STACK = 0x1C00E94
MENU_STACK_COUNT = 0x1C00ED4


def observe(read, connection_state=FIRST_CONNECTION_STATE, client_state=CLIENT_BASE, local_slots=1):
    def u32(address):
        return struct.unpack("<I", read(address, 4))[0]

    coop_route = read(COOP_ROUTE, 1)[0]
    player_count = u32(PLAYER_COUNT)
    server_capacity = u32(SERVER_PLAYER_CAPACITY)
    state_base = u32(SERVER_PLAYER_STATE_BASE)
    state_pointers = [u32(FIRST_ENTITY_STATE_POINTER + index * ENTITY_STRIDE) for index in range(2)]
    mapname = ""
    map_dvar = u32(MAPNAME_DVAR)
    if map_dvar:
        dvar_header = read(map_dvar, 16)
        map_string = struct.unpack_from("<I", dvar_header, 12)[0]
        if dvar_header[8] == 7 and map_string:
            mapname = read(map_string, 64).split(b"\0", 1)[0].decode("ascii", "replace")
    clients = []
    for slot in range(2):
        server = SERVER_SLOTS + slot * SERVER_STRIDE
        state = u32(server)
        entity = u32(server + 0x3E74)
        if state != 4 or not entity:
            clients.append({"slot": slot, "server_state": state})
            continue

        latest = read(server + 0x3E34, 0x40)
        row = {
            "slot": slot,
            "server_state": state,
            "entity_address": f"0x{entity:08x}",
            "entity_origin": list(struct.unpack("<3f", read(entity + 0xEC, 12))),
            "server_command_time": struct.unpack_from("<I", latest)[0],
            "server_movement_bytes": list(struct.unpack_from("<bb", latest, 0x1C)),
            "server_command_angles": list(struct.unpack_from("<3I", latest, 0x8)),
        }
        model_index, = struct.unpack("<H", read(entity + 0x25C, 2))
        if 0 < model_index < 0x400:
            model = u32(0x13C0220 + 4 * model_index)
            if model:
                name = u32(model)
                if name:
                    row["body_model"] = read(name, 80).split(b"\0", 1)[0].decode("ascii", "replace")
        row["stats_received_mask"] = read(server + 0x3E31, 1)[0]
        player_state = u32(entity + 0x10C)
        if player_state:
            row["server_player_angles"] = list(struct.unpack("<3f", read(player_state + 0x10C, 12)))
        if slot < local_slots:
            local = client_state + slot * CLIENT_STRIDE
            row["commands_generated"] = u32(local + 0x1070)
            delivered = u32(local + 0x1074)
            row["commands_delivered"] = delivered
            if delivered and not coop_route:
                command = read(local + 0x70 + 64 * (delivered & 63), 64)
                stable = (latest == read(server + 0x3E34, 64) and
                          delivered == u32(local + 0x1074))
                row["server_command_matches_local_history"] = latest == command if stable else None
        clients.append(row)
    return {
        "map": mapname,
        "coop_route": coop_route,
        "player_count": player_count,
        "first_local_connection_state": u32(connection_state),
        "server_player_capacity": server_capacity,
        "server_player_state_base": f"0x{state_base:08x}",
        "reserved_entity_state_pointers": [f"0x{value:08x}" for value in state_pointers],
        "clients": clients,
    }


def lifecycle_key(snapshot):
    header = (
        snapshot["map"],
        snapshot["coop_route"],
        snapshot["player_count"],
        snapshot["first_local_connection_state"],
        snapshot["server_player_capacity"],
        snapshot["server_player_state_base"],
        tuple(snapshot["reserved_entity_state_pointers"]),
    )
    clients = tuple((player["server_state"], player.get("entity_address"))
                    for player in snapshot["clients"])
    return header, clients


def observe_views(read, base, resolve_split_views=False, composite_views=False, specops_menu=False):
    data = base + RENDER_PROBE_DATA_OFFSET
    trace_size = 984 if composite_views else 108 if resolve_split_views else 36
    before = read(data, trace_size)
    context = base + (max(PLAYER_CONTEXT_MIN_OFFSET, align(MENU_DATA_OFFSET + MENU_STORAGE_SIZE, 16))
                      if specops_menu else PLAYER_CONTEXT_MIN_OFFSET)
    views = []
    for slot in range(2):
        address = base + RENDER_PROBE_BUFFER_OFFSET + slot * RENDER_PROBE_VIEW_STRIDE
        if composite_views:
            address = 0x98F948 if slot == 0 else context + 0x98F948 - CG
        rectangle = read(address, 0x48)
        views.append({
            "viewport": list(struct.unpack_from("<4i", rectangle)),
            "half_fov_tangents": list(struct.unpack_from("<2f", rectangle, 16)),
            "eye": list(struct.unpack_from("<3f", rectangle, 24)),
            "axes": list(struct.unpack_from("<9f", rectangle, 36)),
        })
    first, after_first, second, after_second, returned, caller, source, resource, errors = (
        struct.unpack_from("<9I", before))
    result = {
        "submitted_first": first,
        "view_count_after_first": after_first,
        "submitted_second": second,
        "view_count_after_second": after_second,
        "returned_second": returned,
        "resource_error": {"count": errors, "caller": f"0x{caller:08x}",
                           "source": f"0x{source:08x}", "resource_index": resource} if errors else None,
        "stable_sample": before == read(data, trace_size),
        "views": views,
    }
    if resolve_split_views:
        count, image = struct.unpack_from("<2I", before, 36)
        result["second_resolved_scene"] = {"count": count, "image": f"0x{image:08x}"}
        result["presented_frames"], result["postfx_bindings"], result["first_resolved_scene_count"] = (
            struct.unpack_from("<3I", before, 72))
        result["native_view_partitions"], = struct.unpack_from("<I", before, 104)
    if composite_views:
        status, first, second, composed, presented = struct.unpack_from("<5I", before, 124)
        result["compositor"] = {"status": f"0x{status:08x}", "updates": [first, second],
                                "composed": composed, "presented": presented}
        _, owner, first, second = struct.unpack_from("<4I", before, 176)
        result["camera_state"] = {"native_owner": owner, "applied": [first, second]}
        first, second, calls, first_call = struct.unpack_from("<4I", before, 204)
        result["script_split_screen"] = {"local_calls": calls, "first_game_time": first_call}
        skipped, published = struct.unpack_from("<2I", before, 224)
        result["prediction_routing"] = {"guest_replays_prevented": skipped,
                                        "guest_states_published": published}
        pad, source = struct.unpack_from("<2I", before, 576)
        result["guest_input"] = {"source": {0: "neutral", 1: "xinput", 2: "keyboard",
                                            3: "synthetic"}.get(source, "unknown"),
                                 "xinput_slot": pad - 1 if pad else None}
        vm_slots = []
        for vm_off in (484, 516):
            vm_idx, eflags, pm_type, pred_ent, dobj, cached_weap, pose_x_raw, third_p = struct.unpack_from("<6IfI", before, vm_off)
            vm_slots.append({
                "viewmodel_index": vm_idx,
                "eflags": f"0x{eflags:08x}",
                "pm_type": pm_type,
                "predicted_ent": f"0x{pred_ent:08x}",
                "viewmodel_dobj": f"0x{dobj:08x}",
                "cached_weapon": cached_weap,
                "pose_x": pose_x_raw,
                "third_person": third_p,
            })
        result["vm_diag"] = vm_slots
        # Capture builds count both the native visibility gate and the draw.
        # A non-null DObj alone gives no evidence that the renderer received it.
        submissions = []
        for offset in (920, 952):
            visited, enabled, submitted, obj, pose, flags = struct.unpack_from("<6I", before, offset)
            submissions.append({"visited": visited, "enabled": enabled, "submitted": submitted,
                                "object": hex(obj), "pose": hex(pose), "flags": hex(flags)})
        result["weapon_submissions"] = submissions
        reloc_mask, reloc_count, reloc_slot, reloc_x, reloc_y, reloc_z = struct.unpack_from("<3I3f", before, 800)
        p2_ent_flags = struct.unpack("<I", read(0x9AC1A4 + 0x17C, 4))[0]
        p2_client_dobj = struct.unpack("<H", read(context + CONTEXT_SIZE + 2, 2))[0]
        p2_takedamage = read(0x1197D48 + 0x125, 1)[0]
        p2_health = struct.unpack("<i", read(0x1197D48 + 0x150, 4))[0]
        result["spawn_state"] = {
            "relocated_mask": f"0x{reloc_mask:08x}",
            "relocated_count": reloc_count,
            "last_slot": reloc_slot,
            "last_origin": [reloc_x, reloc_y, reloc_z] if reloc_count else None,
            "p2_cg_next_valid": p2_ent_flags & 1,
            "p2_client_dobj": p2_client_dobj,
            "p2_takedamage": p2_takedamage,
            "p2_health": p2_health,
        }
        guest_snapshot = context + 0x984B88 - CG
        ready, = struct.unpack("<I", read(context + 0x388D8, 4))
        distance, hit = struct.unpack_from("<fI", before, 912)
        if ready:
            guest_state = read(guest_snapshot, 0x118)
            result["guest_snapshot"] = {
                "client_number": struct.unpack_from("<I", guest_state, 0x104)[0],
                "command_time": struct.unpack_from("<I", guest_state)[0],
                "forward_trace": {"distance": distance, "hit_entity": hit}
                if distance or hit else None,
                "origin": list(struct.unpack_from("<3f", guest_state, 0x1C)),
                "angles": list(struct.unpack_from("<3f", guest_state, 0x10C)),
            }
        if first or second:
            listener = read(0x28168F8, 0x3C)
            result["sound_listener"] = {
                "primary_updates": first,
                "guest_updates": second,
                "active": bool(listener[0x38]),
                "owner": struct.unpack_from("<I", listener, 0x34)[0],
                "origin": list(struct.unpack_from("<3f", listener)),
            }
    if resolve_split_views or composite_views:
        result["captures"] = {}
        captures = [("descent", 88), ("landing", 96)]
        if composite_views:
            captures.append(("active", 192))
        for name, offset in captures:
            frame, status = struct.unpack_from("<2I", before, offset)
            if frame:
                result["captures"][name] = {"view": frame, "status": f"0x{status:08x}"}
        if resolve_split_views and errors and caller == 0x686FAA:
            pass_site, material, technique, pass_index, backend, resource_image = struct.unpack_from(
                "<6I", before, 48)
            result["resource_error"].update({
                "pass_site": f"0x{pass_site:08x}",
                "material": f"0x{material:08x}",
                "technique": f"0x{technique:08x}",
                "pass_index": pass_index,
                "backend": f"0x{backend:08x}",
                "image": f"0x{resource_image:08x}",
            })
            if material:
                name_pointer, = struct.unpack("<I", read(material, 4))
                if name_pointer:
                    try:
                        result["resource_error"]["material_name"] = read(name_pointer, 72).split(
                            b"\0", 1)[0].decode("ascii", "replace")
                    except OSError:
                        # The map can release the material after the renderer reports it.
                        pass
    return result


def observe_specops_menu(read, base):
    storage = base + MENU_DATA_OFFSET
    (status, root_opens, _, _, profile_opens, join_opens, lobby_opens, saved_accounts,
     polls, connected, joined, _, _, _, _, get_pad_state) = struct.unpack("<16I", read(storage, 64))
    count, = struct.unpack("<I", read(MENU_STACK_COUNT, 4))
    stack = []
    if 0 < count <= 16:
        for menu in struct.unpack(f"<{count}I", read(MENU_STACK, count * 4)):
            if menu:
                name, = struct.unpack("<I", read(menu + 4, 4))
                if name:
                    stack.append(read(name, 64).split(b"\0", 1)[0].decode("ascii", "replace"))
    return {
        "patch_status": status,
        "root_opens": root_opens,
        "profile_opens": profile_opens,
        "join_opens": join_opens,
        "lobby_opens": lobby_opens,
        "native_stat_accounts": saved_accounts,
        "stack": stack,
        "xinput_loaded": bool(get_pad_state),
        "xinput_polls": polls,
        "connected_xinput_slots": [index for index in range(4) if connected & (1 << index)],
        "p2_xinput_slot": joined - 1 if 1 <= joined <= 4 else None,
        "p2_input_mode": "keyboard" if joined == 5 else ("xinput" if 1 <= joined <= 4 else ("playstation_dinput" if 6 <= joined <= 9 else None)),
    }


class ProcessReader:
    def __init__(self, pid):
        self.kernel = ct.WinDLL("kernel32", use_last_error=True)
        open_process = self.kernel.OpenProcess
        open_process.argtypes = (wt.DWORD, wt.BOOL, wt.DWORD)
        open_process.restype = wt.HANDLE
        self.handle = open_process(0x0400 | 0x0010, False, pid)
        if not self.handle:
            raise ct.WinError(ct.get_last_error())

    def __enter__(self):
        return self

    def __exit__(self, *_error):
        self.kernel.CloseHandle.argtypes = (wt.HANDLE,)
        self.kernel.CloseHandle(self.handle)

    def verify_image(self, input_test_stock=None, command_queues=False, connection=False,
                     client=False, two_player_probe=False, interface=False, guard_interface_events=False,
                     primary_hud_probe=False, local_entities=False, view_state=False, target_state=False,
                     second_command_probe=False, pulse_after_spawn=False, render_probe=False,
                     shared_render_context=False, specops_menu=False, resolve_split_views=False,
                     capture_split_frames=False, independent_input_probe=False, native_view_partition=False,
                     alternate_views=False, composite_views=False):
        query = self.kernel.QueryFullProcessImageNameW
        query.argtypes = (wt.HANDLE, wt.DWORD, wt.LPWSTR, ct.POINTER(wt.DWORD))
        query.restype = wt.BOOL
        path = ct.create_unicode_buffer(32768)
        size = wt.DWORD(len(path))
        if not query(self.handle, 0, path, ct.byref(size)):
            raise ct.WinError(ct.get_last_error())
        executable = Path(path.value)
        if executable.name.lower() != "iw5sp.exe":
            raise ValueError("The process must be the verified iw5sp.exe")

        input_test_base = None
        if input_test_stock is None:
            inspect(executable)
        else:
            expected, input_test_base = build_input_test(input_test_stock, command_queues,
                                                         connection, client, two_player_probe, interface,
                                                         guard_interface_events, primary_hud_probe,
                                                         local_entities, view_state, target_state,
                                                         second_command_probe, pulse_after_spawn, render_probe,
                                                         shared_render_context, specops_menu, resolve_split_views,
                                                         capture_split_frames, independent_input_probe,
                                                         native_view_partition, alternate_views, composite_views)
            if executable.read_bytes() != expected:
                raise ValueError("The process image differs from the reproducible input-test image")
        # The supported PE has a fixed image base. Confirm that the actual
        # instance also contains the mapped instructions before reading globals.
        anchors = {
            IMAGE_BASE: b"MZ",
            0x405D18: bytes.fromhex("33 C0 E9 91 88 17 00"),
            0x4426CC: bytes.fromhex("69 FF 78 3E 00 00 81 C7 C8 2A E0 01"),
            0x48D3A7: bytes.fromhex("69 DB 70 02 00 00"),
        }
        if input_test_base is not None:
            anchors[0x46478F] = b"\x05" + struct.pack("<I", input_test_base)
            if command_queues:
                anchors[0x50A480] = b"\x81\xC6" + struct.pack("<I", input_test_base + QUEUE_OFFSET)
            if connection:
                anchors[0x510694] = b"\xBE" + struct.pack("<I", input_test_base + CONNECTION_OFFSET)
            if client:
                anchors[0x57E5F4] = b"\x81\xC3" + struct.pack("<I", input_test_base + CLIENT_OFFSET)
            if two_player_probe:
                anchors[LOCAL_COUNT_IMMEDIATE] = struct.pack("<I", 2)
            if interface:
                anchors[0x4856CD] = b"\x68" + struct.pack("<I", 2 * INTERFACE_STRIDE)
                anchors[0x485A78] = b"\x8D\xB6" + struct.pack("<I", input_test_base + INTERFACE_OFFSET)
            if guard_interface_events:
                anchors[EVENT_LOOP_START] = bytes.fromhex("8B 4C 24 14 8B 34 81 85 F6 74 23")
            if primary_hud_probe:
                anchors[LOCAL_HUD_INITIALIZATION_LIMIT] = bytes.fromhex("83 FA 01 0F 9C C1")
            if local_entities:
                pool = input_test_base + LOCAL_ENTITY_POOL_OFFSET
                anchors[0x419E54] = b"\x8D\x9E" + struct.pack("<I", pool)
            if view_state:
                history = input_test_base + VIEW_HISTORY_OFFSET
                anchors[0x44CD99] = b"\x8D\x8E" + struct.pack("<I", history)
            if target_state:
                target = input_test_base + TARGET_STATE_OFFSET
                anchors[0x41CC93] = b"\x81\xC6" + struct.pack("<I", target)
            if second_command_probe:
                # The manifest fixes the PE file offset of the P1 command-frame tail.
                anchors[0x405D18] = executable.read_bytes()[0x5118:0x511F]
            if render_probe:
                offset = WORLD_VIEW_CALL - IMAGE_BASE - 0xC00
                anchors[WORLD_VIEW_CALL] = expected[offset:offset + 5]
                offset = RENDER_RESOURCE_ERROR - IMAGE_BASE - 0xC00
                anchors[RENDER_RESOURCE_ERROR] = expected[offset:offset + 11]
            if resolve_split_views:
                model_edits = [(address, 7) for address, _, _ in MODEL_ARENA_ADDRESSES]
                for limit, capacity, pointer, *_ in (*MODEL_VERTEX_RESERVATIONS, *MODEL_DRAW_RESERVATIONS):
                    model_edits.extend(((limit, 5), (capacity, 5), (pointer, 7)))
                for address, size in (*model_edits, (WORLD_VIEW_TARGET_INIT, 10),
                                      (WORLD_PRESENT_RESULT, 10), (WORLD_POSTFX_PASS, 8)):
                    offset = address - IMAGE_BASE - 0xC00
                    anchors[address] = expected[offset:offset + size]
            if composite_views:
                for address, size in (
                    (WORLD_FRAME_RESET, 6), (WORLD_PRESENT_RESULT, 10), (WORLD_POSTFX_PASS, 8),
                    (NATIVE_CALC_FOV_TAN, 5), (NATIVE_SNAPSHOT_PLAYER_FILTER, 5),
                    (NATIVE_CLIENT_SPAWN_SELECT, 5), (NATIVE_CLIENT_END_FRAME, 5),
                    (LOCAL_COUNT_INSTRUCTION, 10),
                ):
                    offset = address - IMAGE_BASE - 0xC00
                    anchors[address] = expected[offset:offset + size]
                anchors.pop(LOCAL_COUNT_IMMEDIATE, None)
            if capture_split_frames or composite_views:
                offset = WORLD_PRESENT_BUFFER - IMAGE_BASE - 0xC00
                anchors[WORLD_PRESENT_BUFFER] = expected[offset:offset + 6]
            if specops_menu:
                for address, size in ((MENU_OPEN, 7), (MENU_JOIN_FRAME, 6)):
                    offset = address - IMAGE_BASE - 0xC00
                    anchors[address] = expected[offset:offset + size]
        for address, expected in anchors.items():
            if self.read(address, len(expected)) != expected:
                raise ValueError(f"Unexpected live instructions at 0x{address:08x}")
        return input_test_base

    def has_exited(self):
        get_exit_code = self.kernel.GetExitCodeProcess
        get_exit_code.argtypes = (wt.HANDLE, ct.POINTER(wt.DWORD))
        get_exit_code.restype = wt.BOOL
        code = wt.DWORD()
        if not get_exit_code(self.handle, ct.byref(code)):
            raise ct.WinError(ct.get_last_error())
        return code.value != 259  # STILL_ACTIVE

    def read(self, address, size):
        read_process = self.kernel.ReadProcessMemory
        read_process.argtypes = (wt.HANDLE, ct.c_void_p, ct.c_void_p, ct.c_size_t,
                                 ct.POINTER(ct.c_size_t))
        read_process.restype = wt.BOOL
        data = ct.create_string_buffer(size)
        copied = ct.c_size_t()
        if not read_process(self.handle, address, data, size, ct.byref(copied)):
            raise ct.WinError(ct.get_last_error())
        if copied.value != size:
            raise OSError(f"Incomplete memory sample at 0x{address:08x}")
        return data.raw


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pid", type=int)
    parser.add_argument("--seconds", type=int, default=30)
    parser.add_argument("--transitions", action="store_true",
                        help="print changes to the map and player lifecycle states")
    parser.add_argument("--input-test-stock", type=Path,
                        help="verify the running input test against the original iw5sp.exe")
    parser.add_argument("--command-queues", action="store_true",
                        help="include the relocated command and snapshot queues")
    parser.add_argument("--connection-state", action="store_true",
                        help="include the relocated local connection states")
    parser.add_argument("--client-state", action="store_true",
                        help="include the relocated client state and user-command history")
    parser.add_argument("--two-player-probe", action="store_true",
                        help="validate the isolated two-player server admission probe")
    parser.add_argument("--interface-state", action="store_true",
                        help="include the relocated interface contexts")
    parser.add_argument("--guard-interface-events", action="store_true",
                        help="verify the interface event null-entry guard")
    parser.add_argument("--primary-hud-probe", action="store_true",
                        help="verify the test with HUD asset initialization limited to P1")
    parser.add_argument("--local-entities", action="store_true",
                        help="verify and observe the relocated local entity pools")
    parser.add_argument("--view-state", action="store_true",
                        help="verify the relocated view perturbation state")
    parser.add_argument("--target-state", action="store_true",
                        help="verify the relocated per-client target state")
    parser.add_argument("--second-command-probe", action="store_true",
                        help="verify the diagnostic sequence for the second local client")
    parser.add_argument("--pulse-after-spawn", action="store_true",
                        help="verify the delayed diagnostic pulse")
    parser.add_argument("--independent-input-probe", action="store_true",
                        help="verify the test of each player with the other idle")
    parser.add_argument("--render-probe", action="store_true",
                        help="verify and observe the two world view submissions")
    parser.add_argument("--shared-render-context", action="store_true",
                        help="verify the shared graphics context diagnostic")
    parser.add_argument("--resolve-split-views", action="store_true",
                        help="verify the shared resolved scene target and record successful presentations")
    parser.add_argument("--capture-split-frames", action="store_true",
                        help="verify the diagnostic swap-chain capture")
    parser.add_argument("--native-view-partition", action="store_true",
                        help="verify the native secondary view routing diagnostic")
    parser.add_argument("--alternate-views", action="store_true",
                        help="verify the alternating-camera diagnostic image")
    parser.add_argument("--composite-views", action="store_true",
                        help="verify and observe both composited cameras")
    parser.add_argument("--specops-menu", action="store_true",
                        help="verify and observe the local sign-in menu")
    args = parser.parse_args()
    if args.pid <= 0 or not 1 <= args.seconds <= 300:
        parser.error("Use a positive process ID and 1–300 seconds")
    if args.command_queues and args.input_test_stock is None:
        parser.error("--command-queues requires --input-test-stock")
    if args.connection_state and not args.command_queues:
        parser.error("--connection-state requires --command-queues")
    if args.client_state and not args.connection_state:
        parser.error("--client-state requires --connection-state")
    if args.two_player_probe and not args.client_state:
        parser.error("--two-player-probe requires --client-state")
    if args.interface_state and not args.client_state:
        parser.error("--interface-state requires --client-state")
    if args.guard_interface_events and not args.interface_state:
        parser.error("--guard-interface-events requires --interface-state")
    if args.primary_hud_probe and not (args.interface_state and args.two_player_probe):
        parser.error("--primary-hud-probe requires --interface-state and --two-player-probe")
    if args.local_entities and not args.interface_state:
        parser.error("--local-entities requires --interface-state")
    if args.view_state and not args.local_entities:
        parser.error("--view-state requires --local-entities")
    if args.target_state and not args.view_state:
        parser.error("--target-state requires --view-state")
    if args.second_command_probe and not (args.target_state and args.primary_hud_probe):
        parser.error("--second-command-probe requires --target-state and --primary-hud-probe")
    if args.pulse_after_spawn and not args.second_command_probe:
        parser.error("--pulse-after-spawn requires --second-command-probe")
    if args.render_probe and not args.pulse_after_spawn:
        parser.error("--render-probe requires --pulse-after-spawn")
    if args.shared_render_context and not args.render_probe:
        parser.error("--shared-render-context requires --render-probe")
    if args.independent_input_probe and not args.pulse_after_spawn:
        parser.error("--independent-input-probe requires --pulse-after-spawn")
    if args.capture_split_frames and not (args.resolve_split_views or args.composite_views):
        parser.error("--capture-split-frames requires a split-view presentation path")
    if args.native_view_partition and not args.resolve_split_views:
        parser.error("--native-view-partition requires --resolve-split-views")
    if args.alternate_views and (not args.render_probe or args.resolve_split_views):
        parser.error("--alternate-views requires the single-view render path")
    if args.composite_views and not args.alternate_views:
        parser.error("--composite-views requires --alternate-views")
    if args.resolve_split_views and not args.render_probe:
        parser.error("--resolve-split-views requires --render-probe")
    if args.specops_menu and args.input_test_stock is None:
        parser.error("--specops-menu requires --input-test-stock")
    try:
        with ProcessReader(args.pid) as reader:
            input_test_base = reader.verify_image(args.input_test_stock, args.command_queues,
                                                  args.connection_state, args.client_state,
                                                  args.two_player_probe, args.interface_state,
                                                  args.guard_interface_events, args.primary_hud_probe,
                                                  args.local_entities, args.view_state, args.target_state,
                                                  args.second_command_probe, args.pulse_after_spawn,
                                                  args.render_probe, args.shared_render_context, args.specops_menu,
                                                  args.resolve_split_views, args.capture_split_frames,
                                                  args.independent_input_probe, args.native_view_partition,
                                                  args.alternate_views, args.composite_views)
            connection_state = FIRST_CONNECTION_STATE
            if args.connection_state:
                connection_state = input_test_base + CONNECTION_OFFSET + 8
            client_state = input_test_base + CLIENT_OFFSET if args.client_state else CLIENT_BASE
            local_slots = 2 if args.client_state else 1
            started = time.monotonic()
            deadline = started + args.seconds
            previous = None
            read_failures = 0
            while time.monotonic() < deadline:
                try:
                    snapshot = observe(reader.read, connection_state, client_state, local_slots)
                    if input_test_base is not None:
                        snapshot["input_test"] = {
                            "stock_input_bytes_nonzero": sum(bool(value) for value in
                                                             reader.read(INPUT_BASE, INPUT_STRIDE)),
                            "relocated_input_bytes_nonzero": [
                                sum(bool(value) for value in
                                    reader.read(input_test_base + slot * INPUT_STRIDE, INPUT_STRIDE))
                                for slot in range(2)
                            ],
                        }
                    if args.command_queues:
                        queue_base = input_test_base + QUEUE_OFFSET
                        snapshot["queue_test"] = {
                            "stock_queue_bytes_nonzero": sum(bool(value) for value in
                                                             reader.read(QUEUE_BASE, QUEUE_STRIDE)),
                            "relocated_queue_bytes_nonzero": [
                                sum(bool(value) for value in
                                    reader.read(queue_base + slot * QUEUE_STRIDE, QUEUE_STRIDE))
                                for slot in range(2)
                            ],
                            "first_snapshot_sequence": struct.unpack(
                                "<I", reader.read(queue_base + 0x2010, 4))[0],
                        }
                    if args.connection_state:
                        snapshot["connection_test"] = {
                            "stock_state": struct.unpack("<I", reader.read(FIRST_CONNECTION_STATE, 4))[0],
                            "relocated_second_state": struct.unpack(
                                "<I", reader.read(connection_state + CONNECTION_STRIDE, 4))[0],
                        }
                    if args.client_state:
                        snapshot["client_test"] = {
                            "stock_commands_generated": struct.unpack(
                                "<I", reader.read(CLIENT_BASE + 0x1070, 4))[0],
                            "relocated_second_commands_generated": struct.unpack(
                                "<I", reader.read(client_state + CLIENT_STRIDE + 0x1070, 4))[0],
                            "relocated_second_commands_delivered": struct.unpack(
                                "<I", reader.read(client_state + CLIENT_STRIDE + 0x1074, 4))[0],
                        }
                    if args.interface_state:
                        interface = input_test_base + INTERFACE_OFFSET
                        font_addr = INTERFACE_BASE + INTERFACE_STRIDE
                        font_pointer = struct.unpack("<I", reader.read(font_addr, 4))[0]
                        snapshot["interface_test"] = {
                            "local_client_indices": [
                                struct.unpack("<I", reader.read(interface + slot * INTERFACE_STRIDE, 4))[0]
                                for slot in range(2)
                            ],
                            "legacy_adjacent_font_dvar_pointer": f"0x{font_pointer:08x}",
                        }
                    if args.local_entities:
                        heads_address = input_test_base + LOCAL_ENTITY_FREE_HEAD_OFFSET
                        free_heads = struct.unpack("<II", reader.read(heads_address, 8))
                        pool = input_test_base + LOCAL_ENTITY_POOL_OFFSET
                        snapshot["local_entity_test"] = {
                            "free_heads": [f"0x{head:08x}" for head in free_heads],
                            "free_heads_in_own_pool": [
                                pool + slot * LOCAL_ENTITY_POOL_STRIDE <= head <
                                pool + (slot + 1) * LOCAL_ENTITY_POOL_STRIDE
                                for slot, head in enumerate(free_heads)
                            ],
                        }
                    if args.render_probe:
                        snapshot["render_probe"] = observe_views(
                            reader.read, input_test_base, args.resolve_split_views, args.composite_views, args.specops_menu)
                    if args.specops_menu:
                        snapshot["specops_menu"] = observe_specops_menu(reader.read, input_test_base)
                    read_failures = 0
                except OSError as error:
                    if reader.has_exited():
                        print(json.dumps({"event": "process_exited",
                                          "seconds": round(time.monotonic() - started, 3)}), flush=True)
                        return
                    # A pointer can change between reads while the engine unloads a map.
                    read_failures += 1
                    if getattr(error, "winerror", None) != 299 or read_failures >= 5:
                        raise
                    time.sleep(0.2)
                    continue
                key = lifecycle_key(snapshot)
                if args.render_probe:
                    key = key, tuple(snapshot["render_probe"][field] > 0 for field in (
                        "submitted_first", "submitted_second", "returned_second"))
                if args.specops_menu:
                    key = key, tuple(snapshot["specops_menu"][field] for field in (
                        "patch_status", "stack", "p2_xinput_slot", "connected_xinput_slots"))
                if not args.transitions or key != previous:
                    snapshot["seconds"] = round(time.monotonic() - started, 3)
                    print(json.dumps(snapshot), flush=True)
                    previous = key
                time.sleep(0.2)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")


if __name__ == "__main__":
    main()
