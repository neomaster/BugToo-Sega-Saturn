import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import java.io.*;
import java.util.*;

public class DumpAiVm extends GhidraScript {
    private DecompInterface decomp;
    private PrintWriter out;

    private void dumpAt(long addrVal, String label) throws Exception {
        Address a = toAddr(addrVal);
        Function f = getFunctionContaining(a);
        if (f == null) {
            disassemble(a);
            f = createFunction(a, label);
        }
        if (f == null) {
            out.printf("!! Could not create/find function at 0x%08X (%s)%n", addrVal, label);
            return;
        }
        out.println("====================================================================");
        out.printf("FUNCTION %s [%s] @ %s (size=%d)%n", f.getName(), label, f.getEntryPoint(), f.getBody().getNumAddresses());
        out.println("====================================================================");
        DecompileResults res = decomp.decompileFunction(f, 30, monitor);
        if (res != null && res.decompileCompleted() && res.getDecompiledFunction() != null) {
            out.println(res.getDecompiledFunction().getC());
        } else {
            out.println("// decompilation failed");
        }
    }

    @Override
    public void run() throws Exception {
        String outPath = getScriptArgs()[0];
        out = new PrintWriter(new FileWriter(outPath));
        decomp = new DecompInterface();
        decomp.openProgram(currentProgram);
        Memory mem = currentProgram.getMemory();

        out.println("# Bug Too! (USA, MK-81040) — AIAI VM Table & Interpreter (FUN_06017784)");
        out.println();

        // 1. Read the 124 literal pool entries at 0x06017A78 .. 0x06017C64
        // In FUN_06017784, puVar1 = DAT_06017A74; *puVar1 = DAT_06017A78; puVar1[1] = ...
        long tableTarget = mem.getInt(toAddr(0x06017A74L)) & 0xFFFFFFFFL;
        out.printf("AI VM Jump Table Base RAM = 0x%08X%n%n", tableTarget);
        out.println("=== 124 AI VM OPCODE/CALLBACK ENTRIES (0..123) ===");

        Map<Long, String> firstFuncs = new LinkedHashMap<>();
        for (int idx = 0; idx < 124; idx++) {
            long litVa = 0x06017A78L + (long)idx * 4L;
            long val = mem.getInt(toAddr(litVa)) & 0xFFFFFFFFL;
            Address targetAddr = toAddr(val);
            Function f = getFunctionAt(targetAddr);
            if (f == null && val >= 0x06004000L && val < 0x06035000L) {
                f = getFunctionContaining(targetAddr);
            }
            String desc = (f != null) ? (f.getName() + " (size=" + f.getBody().getNumAddresses() + ")") : "(data/label)";
            out.printf("  [%3d] 0x%08X  %s%n", idx, val, desc);
            if (val >= 0x06004000L && val < 0x06035000L && firstFuncs.size() < 12) {
                firstFuncs.putIfAbsent(val, String.format("ai_op_%03d", idx));
            }
        }

        // 2. Find -AICODE- string and xrefs to it
        out.println("\n=== -AICODE- XREFS & INTERPRETER ===");
        Address aicode = find(currentProgram.getMinAddress(), "-AICODE-".getBytes("ASCII"));
        if (aicode != null) {
            long target = aicode.getOffset();
            out.printf("-AICODE- @ 0x%08X%n", target);
            byte[] pat = new byte[] {
                (byte)((target >> 24) & 0xFF),
                (byte)((target >> 16) & 0xFF),
                (byte)((target >> 8) & 0xFF),
                (byte)(target & 0xFF)
            };
            Address cur = currentProgram.getMinAddress();
            while (cur != null) {
                Address found = find(cur, pat);
                if (found == null) break;
                out.printf("  ptr32 @ %s%n", found);
                cur = found.add(4);
            }
        }

        // Also locate xrefs to tableTarget (the AI VM table in RAM)
        byte[] tpat = new byte[] {
            (byte)((tableTarget >> 24) & 0xFF),
            (byte)((tableTarget >> 16) & 0xFF),
            (byte)((tableTarget >> 8) & 0xFF),
            (byte)(tableTarget & 0xFF)
        };
        Address cur = currentProgram.getMinAddress();
        Set<Address> callers = new LinkedHashSet<>();
        while (cur != null) {
            Address found = find(cur, tpat);
            if (found == null) break;
            Function f = getFunctionContaining(found);
            out.printf("  tableTarget ptr32 @ %s in %s%n", found, f != null ? f.getName() + "@" + f.getEntryPoint() : "(unknown)");
            if (f != null && f.getEntryPoint().getOffset() != 0x06017784L) {
                callers.add(f.getEntryPoint());
            }
            cur = found.add(4);
        }

        for (Address ca : callers) {
            dumpAt(ca.getOffset(), "ai_vm_caller_" + ca);
        }

        // Dump FUN_06018d34 (998B right after 06017784) which likely hosts AI interpreter/dispatcher
        dumpAt(0x06018D34L, "ai_interp_06018d34");

        for (Map.Entry<Long, String> e : firstFuncs.entrySet()) {
            dumpAt(e.getKey(), e.getValue());
        }

        out.close();
        decomp.dispose();
    }
}
