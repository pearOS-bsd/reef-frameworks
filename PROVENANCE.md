# Provenance

| item | value |
|---|---|
| what | `upstream/reef/cutefish-reef-original-f3c1807.deb`: the published package `cutefish-reef`, version `0.1~git20261123144101.f3c1807+ci20261123163705`, amd64 |
| origin | release `original-f3c1807` of `pearOS-bsd/reef-src` (the asset `reef.deb`), a copy of the package published by Reion Wong for the Cutefish desktop |
| size | 15,056,236 bytes |
| sha256 | `17890f00b785a0a2c1566e80390915d75e1dce52b2f6f8f0db35ad936dcb7d8c` (`upstream/reef/SHA256SUM`; `tools/extract.sh` refuses a different file) |
| contents | 199 Mach-O files (x86_64: frameworks, Swift libraries, `usr/lib`), 2 Linux host libraries (ELF), 2,234 Lucide SVG icons, the licence texts |
| licence | Reef's own files: BSD-3-Clause, Copyright 2026 Reion Wong.  Third-party parts: Apache-2.0 (+ Runtime Library Exception), APSL-2.0 (one file, with source), Unicode-3.0, LLVM exception, Tcl, ISC, MIT, curl, public domain.  See `NOTICE` and `upstream/reef/doc/` |
| modified | no.  `tools/reef_patch.py` rewrites load commands of a COPY at build time; nothing in `upstream/` is changed |
| Apple files | none: no file of Apple's is in this repository.  An evaluation (docs/development/REEF-FRAMEWORKS.md, section 3) found 0 byte-identical functions of 9,736 in AppKit, different `LC_UUID`s, no Apple copyright strings |
| decision | the owner accepted the provenance question on 2026-12-15 and asked to keep the licences, the notices and the author's name |
| `upstream/reef/doc/` | the package's `/usr/share/doc/cutefish-reef` unchanged (copyright, changelog, licence texts, APSL source) |

Our code (`shim/`, `tools/`, `test/`) is BSD-2-Clause and written for this repository.

## Other third-party code
| what | where | origin | licence |
|---|---|---|---|
| `stb_truetype.h` v1.28 | `upstream/stb/` | github.com/nothings/stb, file as of commit 9f755b604db3492df2cbeb39bf84b81e3e3932e3 (2026-11-12), unchanged | MIT or public domain (the file offers both) |

Fonts used by the lab root (not committed): Inter (SIL OFL 1.1) and DejaVu Sans Mono (Bitstream Vera licence, free).  No font of Apple's.
