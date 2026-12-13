"""lldb module: read-only snapshots of the tt++ string pool at each #info memory print.

Loaded by lldb_run.py with `command script import`. Nothing is evaluated in
the inferior; every value comes from SBProcess.ReadMemory / register reads
while the process is stopped at the first instruction of tintin_printf2().

The pristine baseline binary has no usable DWARF (it is linked with
-flto=auto and the temporary LTO object is gone), so struct layouts are
hard-coded below. They were produced by compiling offsetof() probes against
the baseline tintin.h on arm64 macOS (see environment.md) and are re-checked
at run time: every list entry must satisfy entry->index == its slot number.

Output: one JSON object per line in the file named by $POOL_SNAPSHOT_OUT.
"""
import json
import os
import struct
import time

import lldb

# struct tintin_data
GTD_DISPOSE_NEXT = 16
GTD_DISPOSE_LIST = 32
GTD_MEMORY = 72
# struct listroot
LISTROOT_USED = 20
# struct memory_data (72 bytes)
MEMORY_FMT = "<QiiQiii4xQiiQii"
MEMORY_KEYS = ("debug", "debug_len", "debug_max", "stack", "stack_len", "stack_cap", "stack_max",
               "list", "list_len", "list_max", "free", "free_len", "free_max")
# struct str_data (16 bytes): int index, max, len; short flags, blank
STR_FMT = "<iiihh"
STR_SIZE = 16

STR_FLAG_STACK = 1
STR_FLAG_LIST = 2
STR_FLAG_FREE = 4
NAME_SIZE = 256

PAGE = 16384

FULL_WALK_AT = ("STACK SIZE", "ALLOC SIZE", "FREED SIZE")

_state = {"seq": 0, "out": None, "entry_pc": None, "gtd_addr": None}


class Reader:
    """Page-cached reads, valid only while the process stays stopped."""

    def __init__(self, process):
        self.process = process
        self.pages = {}
        self.failed = 0

    def page(self, base):
        data = self.pages.get(base)

        if data is None:
            err = lldb.SBError()
            data = self.process.ReadMemory(base, PAGE, err)

            if not err.Success() or data is None or len(data) != PAGE:
                self.failed += 1
                data = b""

            self.pages[base] = data

        return data

    def read(self, addr, size):
        out = b""

        while size > 0:
            base = addr & ~(PAGE - 1)
            off = addr - base
            data = self.page(base)

            if not data:
                return None

            chunk = data[off:off + size]
            out += chunk
            addr += len(chunk)
            size -= len(chunk)

        return out

    def u64(self, addr):
        data = self.read(addr, 8)

        return None if data is None else struct.unpack("<Q", data)[0]

    def i32(self, addr):
        data = self.read(addr, 4)

        return None if data is None else struct.unpack("<i", data)[0]

    def cstr(self, addr, limit=4096):
        data = self.read(addr, limit)

        if data is None:
            return None

        end = data.find(b"\0")

        return data[:end if end >= 0 else limit].decode("latin-1")


def read_counters(rd, gtd):
    mem_addr = rd.u64(gtd + GTD_MEMORY)
    raw = rd.read(mem_addr, 72)
    mem = dict(zip(MEMORY_KEYS, struct.unpack(MEMORY_FMT, raw)))

    dispose_list = rd.u64(gtd + GTD_DISPOSE_LIST)

    mem["dispose_list_used"] = rd.i32(dispose_list + LISTROOT_USED)
    mem["dispose_next_set"] = int(rd.u64(gtd + GTD_DISPOSE_NEXT) != 0)

    return mem


def walk_pool(rd, mem):
    res = {}

    # stack entries: #info memory sums ->max over stack[0 .. stack_cap)
    stack_ptrs = struct.unpack("<%dQ" % mem["stack_cap"], rd.read(mem["stack"], 8 * mem["stack_cap"])) if mem["stack_cap"] else ()
    stack_max_sum = 0
    stack_bad = 0

    for slot, ptr in enumerate(stack_ptrs):
        index, smax, slen, flags, _ = struct.unpack(STR_FMT, rd.read(ptr, STR_SIZE))

        stack_max_sum += smax

        if index != slot or flags != STR_FLAG_STACK:
            stack_bad += 1

    res["stack_max_sum"] = stack_max_sum
    res["stack_entries_bad_index_or_flags"] = stack_bad

    # list entries
    n = mem["list_len"]
    list_ptrs = struct.unpack("<%dQ" % n, rd.read(mem["list"], 8 * n)) if n else ()

    live_cnt = live_max = live_len = 0
    flagged_cnt = flagged_max = flagged_len = 0
    null_slots = bad_index = bad_flags = 0
    strlen_mismatch = 0
    strlen_mismatch_examples = []
    flagged = set()
    hdr = {}

    for slot, ptr in enumerate(list_ptrs):
        if ptr == 0:
            null_slots += 1
            continue

        index, smax, slen, flags, _ = struct.unpack(STR_FMT, rd.read(ptr, STR_SIZE))

        hdr[slot] = (smax, slen, flags)

        if index != slot:
            bad_index += 1

        if flags == STR_FLAG_LIST:
            live_cnt += 1
            live_max += smax
            live_len += slen

            # same test as the "#ERROR: index" line in do_info()
            if smax != NAME_SIZE + 1:
                body = rd.read(ptr + STR_SIZE, max(smax, 1))
                end = body.find(b"\0")
                real = end if end >= 0 else len(body)

                if real != slen:
                    strlen_mismatch += 1

                    if len(strlen_mismatch_examples) < 5:
                        strlen_mismatch_examples.append({"index": slot, "strlen": real, "len": slen, "max": smax})
        elif flags == (STR_FLAG_LIST | STR_FLAG_FREE):
            flagged.add(slot)
            flagged_cnt += 1
            flagged_max += smax
            flagged_len += slen
        else:
            bad_flags += 1

    res.update({
        "list_null_slots": null_slots,
        "list_bad_index": bad_index,
        "list_bad_flags": bad_flags,
        "live_count": live_cnt,
        "live_max_sum": live_max,
        "live_len_sum": live_len,
        "live_strlen_mismatch": strlen_mismatch,
        "live_strlen_mismatch_examples": strlen_mismatch_examples,
        "flagged_free_count": flagged_cnt,
        "flagged_free_max_sum": flagged_max,
        "flagged_free_len_sum": flagged_len,
    })

    # free index array: #info memory sums ->max of list[free[i]] when flagged FREE
    m = mem["free_len"]
    free_idx = struct.unpack("<%di" % m, rd.read(mem["free"], 4 * m)) if m else ()

    out_of_bounds = not_flagged = 0
    free_max_sum = 0
    seen = set()
    duplicates = 0

    for idx in free_idx:
        if idx < 0 or idx >= n:
            out_of_bounds += 1
            continue

        if idx in seen:
            duplicates += 1

        seen.add(idx)

        entry = hdr.get(idx)

        if entry is None or entry[2] != (STR_FLAG_LIST | STR_FLAG_FREE):
            not_flagged += 1
        else:
            free_max_sum += entry[0]

    res.update({
        "free_array_out_of_bounds": out_of_bounds,
        "free_array_duplicates": duplicates,
        "free_array_points_to_unflagged": not_flagged,
        "free_array_max_sum": free_max_sum,
        "free_array_unique": len(seen),
        "flagged_not_in_free_array": len(flagged - seen),
    })

    return res


def on_tintin_printf2(frame, bp_loc, internal_dict):
    started = time.time()
    thread = frame.GetThread()
    process = thread.GetProcess()
    target = process.GetTarget()

    rd = Reader(process)

    fmt_ptr = frame.FindRegister("x1").GetValueAsUnsigned()
    fmt = rd.cstr(fmt_ptr, 256)

    if fmt is None or not (fmt.startswith("#INFO MEMORY:") or fmt.startswith("#ERROR: index") or fmt.startswith("error: found freed")):
        return False

    if _state["gtd_addr"] is None:
        syms = target.FindSymbols("gtd")
        _state["gtd_addr"] = syms.GetContextAtIndex(0).GetSymbol().GetStartAddress().GetLoadAddress(target)
        _state["entry_pc"] = frame.GetSymbol().GetStartAddress().GetLoadAddress(target)
        _state["out"] = open(os.environ["POOL_SNAPSHOT_OUT"], "w")

    sp = frame.GetSP()
    raw = rd.read(sp, 8)

    rec = {
        "seq": _state["seq"],
        "format": fmt,
        "at_function_entry": frame.GetPC() == _state["entry_pc"],
        # Apple arm64: variadic arguments are passed on the stack, 8 bytes each,
        # so the first one is at [sp] on entry.
        "vararg0_raw64_signed": struct.unpack("<q", raw)[0],
        "vararg0_low32_signed": struct.unpack("<i", raw[:4])[0],
    }

    _state["seq"] += 1

    gtd = rd.u64(_state["gtd_addr"])
    mem = read_counters(rd, gtd)

    rec["counters"] = {k: v for k, v in mem.items() if k not in ("debug", "stack", "list", "free")}

    # POOL_WALK=0 skips the per-entry walk (used for the synthetic >2 GiB run,
    # where reading every string through the debugger would take too long).
    if os.environ.get("POOL_WALK", "1") != "0" and any(tag in fmt for tag in FULL_WALK_AT):
        rec["walk"] = walk_pool(rd, mem)

    rec["memory_read_failures"] = rd.failed
    rec["stop_seconds"] = round(time.time() - started, 3)

    _state["out"].write(json.dumps(rec, sort_keys=True) + "\n")
    _state["out"].flush()

    return False
