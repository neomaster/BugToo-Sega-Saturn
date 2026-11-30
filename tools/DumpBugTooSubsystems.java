import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.symbol.*;
import java.io.*;
import java.util.*;

public class DumpBugTooSubsystems extends GhidraScript {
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
        String outPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : "ghidra-subsystems.txt";
        out = new PrintWriter(new FileWriter(outPath));
        decomp = new DecompInterface();
        decomp.openProgram(currentProgram);

        // Read main() address from 0x06004040
        long mainAddr = currentProgram.getMemory().getInt(toAddr(0x06004040L)) & 0xFFFFFFFFL;
        out.printf("# main() @ 0x%08X%n%n", mainAddr);
        dumpAt(mainAddr, "main");

        // Key functions around BFF loader, RGB decoder, Options, Save, Game Loop
        long[] targets = new long[] {
            0x06016930L, // near ERROR: UNKNOWN CHUNK IN BFF (0x06016914)
            0x06016aa0L, // BFF chunk dispatch
            0x060170b0L, // near Error: RGB image too big
            0x06017288L, // large loader/decoder func
            0x06017784L, // large loader/decoder func
            0x060201f0L, // near OPTIONS
            0x06026eb8L, // near BUG_TOO_SAV
            0x060270bcL, // BUG_TOO_SAV
            0x0602a174L, // largest function (4160 bytes)
            0x06011af8L, // 2nd largest (3402 bytes)
            0x06012bf0L, // 3rd largest (2940 bytes)
            0x06023190L  // 4th largest (2310 bytes)
        };
        String[] labels = new String[] {
            "bff_loader_a", "bff_dispatch", "prgb_decode", "loader_17288", "loader_17784",
            "options_menu", "save_load_a", "save_check", "largest_2a174", "largest_11af8",
            "largest_12bf0", "largest_23190"
        };
        for (int i = 0; i < targets.length; i++) {
            dumpAt(targets[i], labels[i]);
        }

        // Also check xrefs to 0x06016914 (BFF error), 0x060470c0 (AVI table)
        out.println("\n=== XREFS TO AVI TABLE (0x060470c0) ===");
        Address aviTbl = toAddr(0x060470c0L);
        byte[] pat = new byte[] { 0x06, 0x04, 0x70, (byte)0xc0 };
        Address cur = currentProgram.getMinAddress();
        while (cur != null) {
            Address found = find(cur, pat);
            if (found == null) break;
            out.printf("  ref to 0x060470c0 @ %s%n", found);
            cur = found.add(4);
        }

        out.close();
        decomp.dispose();
    }
}
