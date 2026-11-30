import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class DumpBugTooCompression extends GhidraScript {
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

        long prgbDec = currentProgram.getMemory().getInt(toAddr(0x0601717CL)) & 0xFFFFFFFFL;
        long bmapDec = currentProgram.getMemory().getInt(toAddr(0x06016D28L)) & 0xFFFFFFFFL;
        long bmapInit = currentProgram.getMemory().getInt(toAddr(0x06016D30L)) & 0xFFFFFFFFL;
        long backPost = currentProgram.getMemory().getInt(toAddr(0x06016CACL)) & 0xFFFFFFFFL;

        out.printf("# PRGB decomp = 0x%08X, BMAP decomp = 0x%08X, BMAP init = 0x%08X, BACK post = 0x%08X%n%n",
            prgbDec, bmapDec, bmapInit, backPost);

        dumpAt(prgbDec, "prgb_decomp");
        if (bmapDec != prgbDec) dumpAt(bmapDec, "bmap_apc_decomp");
        dumpAt(bmapInit, "bmap_init");
        dumpAt(backPost, "back_post");

        out.close();
        decomp.dispose();
    }
}
