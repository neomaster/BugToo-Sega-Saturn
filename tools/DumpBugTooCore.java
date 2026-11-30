import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.mem.*;
import java.io.*;
import java.util.*;

public class DumpBugTooCore extends GhidraScript {
    private DecompInterface decomp;
    private PrintWriter out;

    private void dumpFunction(Function f, String label) {
        if (f == null) return;
        out.println("====================================================================");
        out.printf("FUNCTION %s @ %s (size=%d)%n", f.getName() + " [" + label + "]", f.getEntryPoint(), f.getBody().getNumAddresses());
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
        String outPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : "ghidra-core.txt";
        out = new PrintWriter(new FileWriter(outPath));
        decomp = new DecompInterface();
        decomp.openProgram(currentProgram);

        Listing listing = currentProgram.getListing();
        Memory mem = currentProgram.getMemory();
        ReferenceManager refMgr = currentProgram.getReferenceManager();

        out.println("# Bug Too! (USA, MK-81040 V1.000) — 0.BIN Ghidra SH-2 Analysis");
        out.printf("Functions discovered: %d%n%n", currentProgram.getFunctionManager().getFunctionCount());

        // Search key string VAs and find xrefs (both direct and literal-pool pointers!)
        String[] needles = new String[] {
            "ERROR: UNKNOWN CHUNK IN BFF",
            "CHEAT SCREEN",
            "LEVEL: %d - %s",
            "BUG_TOO_SAV",
            "INTRO2.AVI",
            "DEMO.AVI",
            "DESERT1.BFF",
            "ANCNTSEL.BFF",
            "TITLE.BFF",
            "LEGALS.BFF",
            "DUCKPLAY.BFF",
            "NO COIN IN THIS LEVEL",
            "OPTIONS",
            "VDP-1 Timeout"
        };

        Set<Address> dumpedFuncs = new LinkedHashSet<>();

        // Dump entry function @ 0x06004000
        Address entryAddr = toAddr(0x06004000L);
        Function entryFn = getFunctionContaining(entryAddr);
        if (entryFn == null) entryFn = createFunction(entryAddr, "_start");
        if (entryFn != null) {
            dumpedFuncs.add(entryFn.getEntryPoint());
            dumpFunction(entryFn, "entry_06004000");
        }

        // Scan 4-byte aligned pointers in memory for each needle string address
        Address minAddr = currentProgram.getMinAddress();
        Address maxAddr = currentProgram.getMaxAddress();
        for (String needle : needles) {
            Address strAddr = find(minAddr, needle.getBytes("ASCII"));
            if (strAddr == null) {
                out.printf("[STRING NOT FOUND] %s%n", needle);
                continue;
            }
            long target = strAddr.getOffset();
            out.printf("%n[STRING] \"%s\" @ 0x%08X%n", needle, target);

            // Direct xrefs
            ReferenceIterator rit = refMgr.getReferencesTo(strAddr);
            while (rit.hasNext()) {
                Reference r = rit.next();
                Function f = getFunctionContaining(r.getFromAddress());
                out.printf("  xref from %s in %s%n", r.getFromAddress(), f != null ? f.getName() + "@" + f.getEntryPoint() : "(no func)");
                if (f != null && !dumpedFuncs.contains(f.getEntryPoint()) && dumpedFuncs.size() < 28) {
                    dumpedFuncs.add(f.getEntryPoint());
                    dumpFunction(f, "ref:" + needle);
                }
            }

            // Also scan for 32-bit big-endian literal pool entries holding target
            byte[] pat = new byte[] {
                (byte)((target >> 24) & 0xFF),
                (byte)((target >> 16) & 0xFF),
                (byte)((target >> 8) & 0xFF),
                (byte)(target & 0xFF)
            };
            Address cur = minAddr;
            int hits = 0;
            while (cur != null && hits < 8) {
                Address found = find(cur, pat);
                if (found == null) break;
                hits++;
                Function f = getFunctionContaining(found);
                out.printf("  ptr32 @ %s in %s%n", found, f != null ? f.getName() + "@" + f.getEntryPoint() : "(data/table)");
                // Check refs to that literal pool slot
                ReferenceIterator prit = refMgr.getReferencesTo(found);
                while (prit.hasNext()) {
                    Reference pr = prit.next();
                    Function pf = getFunctionContaining(pr.getFromAddress());
                    out.printf("    -> used at %s in %s%n", pr.getFromAddress(), pf != null ? pf.getName() + "@" + pf.getEntryPoint() : "(no func)");
                    if (pf != null && !dumpedFuncs.contains(pf.getEntryPoint()) && dumpedFuncs.size() < 28) {
                        dumpedFuncs.add(pf.getEntryPoint());
                        dumpFunction(pf, "lit:" + needle);
                    }
                }
                cur = found.add(4);
            }
        }

        // Dump summary of top largest functions
        List<Function> all = new ArrayList<>();
        FunctionIterator fi = currentProgram.getFunctionManager().getFunctions(true);
        while (fi.hasNext()) all.add(fi.next());
        all.sort((a, b) -> Long.compare(b.getBody().getNumAddresses(), a.getBody().getNumAddresses()));
        out.println("\n=== TOP 40 LARGEST FUNCTIONS ===");
        for (int i = 0; i < Math.min(40, all.size()); i++) {
            Function f = all.get(i);
            out.printf("  %2d. %s @ %s size=%d%n", i+1, f.getName(), f.getEntryPoint(), f.getBody().getNumAddresses());
        }

        out.close();
        decomp.dispose();
    }
}
