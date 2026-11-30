// DumpAiOps.java - Disassemble and decompile all 160 -AICODE- VM handlers @ 0x060467B4
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import ghidra.program.model.listing.FunctionManager;
import ghidra.program.model.mem.Memory;
import java.io.File;
import java.io.FileWriter;
import java.io.PrintWriter;
import java.util.LinkedHashMap;
import java.util.Map;

public class DumpAiOps extends GhidraScript {
    @Override
    protected void run() throws Exception {
        File outFile = new File(getScriptArgs()[0]);
        Memory mem = currentProgram.getMemory();
        FunctionManager fm = currentProgram.getFunctionManager();
        DecompInterface ifc = new DecompInterface();
        ifc.openProgram(currentProgram);

        Map<Integer, Long> ops = new LinkedHashMap<>();
        for (int i = 0; i < 185; i++) {
            long va = mem.getInt(toAddr(0x060467B4L + i * 4L)) & 0xFFFFFFFFL;
            if (va < 0x06004000L || va >= 0x06047C3CL) break;
            ops.put(i, va);
            Address a = toAddr(va);
            if (fm.getFunctionAt(a) == null) {
                DisassembleCommand dcmd = new DisassembleCommand(a, null, true);
                dcmd.applyTo(currentProgram, monitor);
                createFunction(a, String.format("ai_bc_%02X", i));
            }
        }

        try (PrintWriter pw = new PrintWriter(new FileWriter(outFile))) {
            pw.printf("# -AICODE- VM Bytecode Opcode Handlers @ 0x060467B4 (%d opcodes)%n%n", ops.size());
            for (Map.Entry<Integer, Long> e : ops.entrySet()) {
                int idx = e.getKey();
                long va = e.getValue();
                Function f = fm.getFunctionAt(toAddr(va));
                pw.printf("=== op[0x%02X / %3d] @ 0x%08X (%s, sz=%d) ===%n",
                          idx, idx, va,
                          f != null ? f.getName() : "none",
                          f != null ? f.getBody().getNumAddresses() : 0);
                if (f != null) {
                    DecompileResults res = ifc.decompileFunction(f, 20, monitor);
                    if (res != null && res.getDecompiledFunction() != null) {
                        pw.println(res.getDecompiledFunction().getC());
                    }
                }
            }
        }
        println("Wrote " + outFile.getAbsolutePath());
    }
}
