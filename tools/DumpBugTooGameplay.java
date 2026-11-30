import ghidra.app.decompiler.*;
import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import java.io.*;

public class DumpBugTooGameplay extends GhidraScript {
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

        // 1. Decompile key gameplay, APC/actor spawn, sprite SEQ/COL, physics & camera functions
        long[] addrs = new long[] {
            0x06006EE0L, // large BMAP/3D or camera/render func
            0x06009C30L, // sprite/actor/palette renderer (1958B)
            0x06011AF8L, // huge engine/physics/collision func (3402B)
            0x06012BF0L, // huge engine/physics/camera func (2940B)
            0x060223CCL, // player/level update func (1266B)
            0x06023190L, // actor collision ("Bug collided with actor") (2310B)
            0x06021D90L, // level callback[0] (used by DESERT2, HAUNTED1, SPACE1, TITLE...)
            0x060222B0L, // level callback[0] (used by DESERT1, SPACE2)
            0x06022390L, // level callback[1] (used by almost all stages!)
            0x060049B0L, // level callback[2] (used by almost all stages!)
            0x0601FA70L  // world select hub callback[2] (used by ANCNTSEL..PSYCHSEL!)
        };
        String[] names = new String[] {
            "bmap_or_3d_06006ee0", "render_06009c30", "engine_06011af8", "engine_06012bf0",
            "level_upd_060223cc", "bug_coll_06023190", "cb0_default_06021d90",
            "cb0_desert1_060222b0", "cb1_common_06022390", "cb2_stage_060049b0",
            "cb2_worldsel_0601fa70"
        };

        for (int i = 0; i < addrs.length; i++) {
            dumpAt(addrs[i], names[i]);
        }

        out.close();
        decomp.dispose();
    }
}
