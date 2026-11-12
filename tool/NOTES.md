Tracks: short (illumina).

Algorithm: reads are scanned into an exact canonical 31-mer table. K-mers
seen fewer than three times are treated as sequencing errors and excluded
from a bidirected de Bruijn graph; when the singleton/doubleton spectrum is
dominant, the cutoff is raised to four. Maximal unitigs are walked through
nodes with exactly one solid predecessor and successor; branch junctions are
left as conservative contig breaks. No repeat is forced through and no GPU
is used. The two mate files are read in turn and combined, so pairing is not
required by the graph. A compact solid-k-mer table is rebuilt before graph
walking to reduce memory and lookup cost.

Build and development commands:

    ./assemble/build.sh
    ./assemble/run.sh /tmp/nbb-25728219/20260909T013645092349_assembly_codex_agent/dev/mini/manifest.tsv /tmp/mini.fa 8
    bash -n assemble/build.sh assemble/run.sh

The submitted tree contains source and build instructions only; the
benchmark invokes build.sh in its fresh copy before timing run.sh.
