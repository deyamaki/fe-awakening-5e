// Ghidra headless script to selectively disassemble and decompile target ARM32 functions.
import ghidra.app.script.GhidraScript;
import ghidra.app.decompiler.DecompInterface;
import ghidra.app.decompiler.DecompileResults;
import ghidra.app.cmd.disassemble.DisassembleCommand;
import ghidra.app.cmd.function.CreateFunctionCmd;
import ghidra.program.model.address.Address;
import ghidra.program.model.listing.Function;
import java.io.FileWriter;
import java.io.PrintWriter;

public class DecompileTargets extends GhidraScript {
    @Override
    public void run() throws Exception {
        String[] args = getScriptArgs();
        if (args.length < 2) {
            println("Usage: DecompileTargets.java <out_file> <hex_addr1> [hex_addr2 ...]");
            return;
        }
        String outPath = args[0];

        DecompInterface ifc = new DecompInterface();
        ifc.openProgram(currentProgram);

        try (PrintWriter pw = new PrintWriter(new FileWriter(outPath))) {
            for (int i = 1; i < args.length; i++) {
                long rawAddr = Long.decode(args[i]);
                Address addr = toAddr(rawAddr & ~1L);

                DisassembleCommand dis = new DisassembleCommand(addr, null, true);
                dis.applyTo(currentProgram, monitor);

                Function fn = getFunctionAt(addr);
                if (fn == null) {
                    CreateFunctionCmd cfc = new CreateFunctionCmd(addr);
                    cfc.applyTo(currentProgram, monitor);
                    fn = getFunctionAt(addr);
                }
                if (fn == null) {
                    fn = getFunctionContaining(addr);
                }
                if (fn == null) {
                    pw.println("// FAILED to create/find function at " + args[i]);
                    continue;
                }

                DecompileResults res = ifc.decompileFunction(fn, 60, monitor);
                pw.println("// ============================================================");
                pw.println("// Function: " + fn.getName() + " @ " + fn.getEntryPoint() + " (requested " + args[i] + ")");
                pw.println("// ============================================================");
                if (res != null && res.decompileCompleted()) {
                    pw.println(res.getDecompiledFunction().getC());
                } else {
                    pw.println("// Decompile failed: " + (res != null ? res.getErrorMessage() : "null"));
                }
            }
        }
        ifc.dispose();
        println("Wrote decompilation to " + outPath);
    }
}
