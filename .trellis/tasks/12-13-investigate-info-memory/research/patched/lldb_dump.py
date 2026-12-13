"""lldb module: dump every live list entry at one #info memory stop (diagnostic, read-only).

Used to trace the small ALLOC SIZE / ALLOC USED offsets between the baseline and
the PR #320 build. Works for both binaries: struct str_data and the first 72
bytes of struct memory_data have the same layout in both (build/offsets.txt and
../build/offsets.txt).

Environment:
  POOL_SNAPSHOT_OUT  output file, one JSON line per dumped entry, plus a header line
  DUMP_FORMAT        format prefix to stop on (default "#INFO MEMORY: ALLOC SIZE")
  DUMP_AT            which occurrence of that format to dump, 0-based (default 1)
"""
import json
import os
import struct

import lldb

GTD_MEMORY = 72
STR_FMT = "<iiihh"
STR_SIZE = 16
STR_FLAG_FREE = 4

_state = {"hits": 0, "gtd_addr": None}


def read(process, addr, size):
    err = lldb.SBError()
    data = process.ReadMemory(addr, size, err)

    return data if err.Success() else None


def on_tintin_printf2(frame, bp_loc, internal_dict):
    process = frame.GetThread().GetProcess()
    target = process.GetTarget()

    fmt_ptr = frame.FindRegister("x1").GetValueAsUnsigned()
    fmt = read(process, fmt_ptr, 64)
    fmt = fmt.split(b"\0")[0].decode("latin-1") if fmt else ""

    if not fmt.startswith(os.environ.get("DUMP_FORMAT", "#INFO MEMORY: ALLOC SIZE")):
        return False

    hit = _state["hits"]
    _state["hits"] += 1

    if hit != int(os.environ.get("DUMP_AT", "1")):
        return False

    if _state["gtd_addr"] is None:
        syms = target.FindSymbols("gtd")
        _state["gtd_addr"] = syms.GetContextAtIndex(0).GetSymbol().GetStartAddress().GetLoadAddress(target)

    gtd = struct.unpack("<Q", read(process, _state["gtd_addr"], 8))[0]
    mem = struct.unpack("<Q", read(process, gtd + GTD_MEMORY, 8))[0]
    lst, list_len = struct.unpack("<Qi", read(process, mem + 40, 12))
    ptrs = struct.unpack("<%dQ" % list_len, read(process, lst, 8 * list_len)) if list_len else ()

    with open(os.environ["POOL_SNAPSHOT_OUT"], "w") as out:
        out.write(json.dumps({"format": fmt, "occurrence": hit, "list_len": list_len}) + "\n")

        for slot, ptr in enumerate(ptrs):
            if ptr == 0:
                continue

            index, smax, slen, flags, _ = struct.unpack(STR_FMT, read(process, ptr, STR_SIZE))

            if flags & STR_FLAG_FREE:
                continue

            size = min(max(slen, 0), 200)
            body = (read(process, ptr + STR_SIZE, size) or b"") if size else b""

            out.write(json.dumps({"slot": slot, "max": smax, "len": slen, "flags": flags, "text": body.decode("latin-1")}) + "\n")

    return False
