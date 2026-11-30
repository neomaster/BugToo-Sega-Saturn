// DumpBackVdp2.java - Decompile 0.BIN bff_BACK and VDP2 scroll/cell setup
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;
import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;

public class DumpBackVdp2 extends GhidraScript {
    @Override
    protected void run() throws Exception {
        File outFile = new File(getScriptArgs()[0]);
        FunctionManager fm = currentProgram.getFunctionManager();
        DecompInterface ifc = new DecompInterface();
        ifc.openProgram(currentProgram);
        long[] vas = new long[] { 0x06016BF0L, 0x0600A7C0L, 0x0600A800L, 0x0600AA00L, 0x0600ACB4L };
        try (PrintWriter pw = new PrintWriter(new FileWriter(outFile))) {
            // Dump all functions in 0x0600A000..0x0600AF00 and 0x06016B80..0x06016CE0
            for (Function f : fm.getFunctions(true)) {
                long va = f.getEntryPoint().getOffset();
                if ((va >= 0x0600A200L && va <= 0x0600AE00L) || (va >= 0x06016B80L && va <= 0x06016CF0L)) {
                    pw.printf("=== %s @ 0x%08X (sz=%d) ===%n", f.getName(), va, f.getBody().getNumAddresses());
                    DecompileResults res = ifc.decompileFunction(f, 25, monitor);
                    if (res != null && res.getDecompiledFunction() != null) {
                        pw.println(res.getDecompiledFunction().getC());
                    }
                }
            }
        }
        println("Wrote " + outFile.getAbsolutePath());
    }
}
