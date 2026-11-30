import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class DumpBugTooDecoders extends GhidraScript {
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
        String outPath = getScriptArgs().length > 0 ? getScriptArgs()[0] : "ghidra-decoders.txt";
        out = new PrintWriter(new FileWriter(outPath));
        decomp = new DecompInterface();
        decomp.openProgram(currentProgram);

        long[] addrs = new long[] {
            0x060051F4L, // main init
            0x06005248L, // main loop
            0x06005B54L, // std level loop
            0x06005D84L, // duck avi callback
            0x06005E58L, // slideshow callback
            0x06005E80L, // credits callback
            0x06016BF0L, // BACK
            0x06016CB0L, // BMAP
            0x06016D38L, // BUGG
            0x06016E40L, // ACTR
            0x06017010L, // AIAI
            0x060170B8L, // PRGB
            0x06017188L, // PASS
            0x060174B0L, // LBIN
            0x060174F0L, // PAUS
            0x06017534L  // PLAY
        };
        String[] names = new String[] {
            "main_init", "main_loop", "level_std_loop", "level_duck_avi", "level_slideshow", "level_credits",
            "bff_BACK", "bff_BMAP", "bff_BUGG", "bff_ACTR", "bff_AIAI", "bff_PRGB", "bff_PASS",
            "bff_LBIN", "bff_PAUS", "bff_PLAY"
        };

        for (int i = 0; i < addrs.length; i++) {
            dumpAt(addrs[i], names[i]);
        }

        out.close();
        decomp.dispose();
    }
}
