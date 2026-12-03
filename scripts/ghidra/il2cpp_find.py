# Ghidra: find il2cpp name-blob base ref -> resolver -> parallel fn address array
from ghidra.program.model.mem import MemoryAccessException

mem = currentProgram.memory
rm  = currentProgram.referenceManager
fm  = currentProgram.functionManager

out = open(r"C:/Users/kzh/.lmstudio/scratchpads/h5/ghidra_work/il2cpp_found.txt", "w")

# name blob region: around RVA 0xC2E0D00-0xC2E2000; map to loaded addr via image base not needed (use RVA+0x100000000? no)
# Ghidra loads at image base; compute program image base offset: use the min address heuristic.
blob_start = None
mem.getBlocks()
# find a block to anchor: .rdata region
rstart = r'\x69\x6c\x32\x63\x70\x70\x5f\x61\x73\x73\x65\x6d\x62\x6c\x79'  # il2cpp_assembly
base = None
for b in mem.getBlocks():
    try:
        a = mem.findBytes(b.getStart(), b.getEnd(), rstart.encode('latin1'), None, True, monitor)
    except Exception:
        a = None
    if a is not None:
        base = a
        break
if base is None:
    out.write("could not anchor blob\n"); out.close(); print("no anchor"); exit()

# find references to a window of addresses starting at base (the blob), print referencing funcs
blob_lo = base.getOffset()
blob_hi = base.getOffset() + 0x2000
out.write("blob anchor=0x%X  (region 0x%X-0x%X)\n" % (blob_lo, blob_lo, blob_hi))
seen = set()
addr_iter = base
refs_all = []
# scan the window for pointers TO this window (data refs are created by analysis)
# enumerate xrefs: ask reference manager for references to each addr is heavy; instead use getReferenceIteratorTo
it = rm.getReferenceIteratorTo(None)
count = 0
while it.hasNext() and count < 500000:
    ref = it.next()
    to = ref.getToAddress()
    off = to.getOffset()
    if blob_lo <= off <= blob_hi:
        fr = ref.getFromAddress()
        f = fm.getFunctionContaining(fr) if fr else None
        fn = f.getName() if f else "?"
        out.write("  ref to 0x%X from 0x%X (len=%d) in func %s\n" % (off, fr.getOffset(), ref.getLen(), fn))
        count += 1
out.write("total refs listed: %d\n" % count)
out.close()
print("done")
