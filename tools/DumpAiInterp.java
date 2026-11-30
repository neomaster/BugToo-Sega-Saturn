// DumpAiInterp.java - Decompile -AICODE- interpreter and BMAP/VDP1 renderers
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;
import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.HashSet;
import java.util.Set;

public class DumpAiInterp extends GhidraScript {
    private void dumpRange(PrintWriter pw, DecompInterface ifc, FunctionManager fm,
                           long startVa, long endVa, String title) throws Exception {
        pw.println("=== " + title + " ===");
        Set<Long> seen = new HashSet<>();
        for (Function f : fm.getFunctions(true)) {
            long va = f.getEntryPoint().getOffset();
            if (va >= startVa && va <= endVa && seen.add(va)) {
                pw.printf("FUNCTION %s @ 0x%08X (size=%d)%n", f.getName(), va, f.getBody().getNumAddresses());
                DecompileResults res = ifc.decompileFunction(f, 30, monitor);
                if (res != null && res.getDecompiledFunction() != null) {
                    pw.println(res.getDecompiledFunction().getC());
                }
            }
        }
    }

    @Override
    protected void run() throws Exception {
        File outFile = new File(getScriptArgs()[0]);
        DecompInterface ifc = new DecompInterface();
        ifc.openProgram(currentProgram);
        FunctionManager fm = currentProgram.getFunctionManager();
        try (PrintWriter pw = new PrintWriter(new FileWriter(outFile))) {
            dumpRange(pw, ifc, fm, 0x06006040L, 0x06007B00L, "BMAP INIT & RENDER (0x06006040..0x06007B00)");
            dumpRange(pw, ifc, fm, 0x0601A2C0L, 0x0601D000L, "-AICODE- INTERPRETER (0x0601A2C0..0x0601D000)");
        }
        println("Wrote " + outFile.getAbsolutePath());
    }
}
