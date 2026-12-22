# karliukou-double

[![CI](https://github.com/pkarliukou/karliukou-double/actions/workflows/ci.yml/badge.svg)](https://github.com/pkarliukou/karliukou-double/actions/workflows/ci.yml)

> 🇷🇺 Русская версия: [README.ru.md](README.ru.md)

**Replication of the supercompilation of double interpretation, brought to engineering — plus verified code-generation tooling (2026)**

A replication of *«Supercompilation of Double Interpretation. (How One Hour of
the Machine's Time Can Be Turned to One Second)»* (Karliukou & Nemytykh, 2002),
carried through to engineering practice: a residual→C code generator, a
byte-oracle verification harness with an energy column, an LLM-candidate
acceptance loop (tier3), and an MCP server so coding agents can use it all.
© Pavel Karliukou, 2026. Code: **Apache-2.0** · research docs: **CC BY 4.0** —
see `LICENSE` / `NOTICE` / `LICENSE-POLICY.md`.

## The story in two minutes

The 2002 paper showed that supercompilation of double interpretation turns
**"one hour of machine time into one second"** (×3777 on abstract-machine
steps). This stand replicates that result to the digit and carries it into
engineering: SCP4 residuals are compiled to C, byte-compared against
reference oracles, measured in **kWh per million transformations**, and
"direct code" candidates (including LLM-generated ones) pass a strict
acceptance loop: generate → check → repair.

## Results (measured on this stand)

| Metric | Value |
|---|---|
| Steps: residual vs double interpretation | **×3777** (Table 8 — matches the 2002 publication) |
| Wall-clock: residual vs double interpretation | **×1063** (n=64) |
| Generator `refal2c` (`.ref → C`) | deterministic (SHA), byte-check **6/6** (n=16…2048) |
| Tier-3: LLM candidate for direct code | **ACCEPTED ×4861** over the baseline (2 iterations; acceptance threshold ×10) |
| Energy per layer | 95 → 0.09 kWh per million transformations ("hour→second" measured in kWh) |

> **Note on ×4861:** speedup over the *baseline generator* (Refal-5, 83 ms per
> transformation), **not** over hand-written C; hand-written C gives ×100–500 —
> see `BAKEOFF.md` (§1) and `REALISTIC_FIGURES.md`.

## Structure

- `bench/` — reference Turing machine (`tm_interp.py`), C prototypes
  (`resid_c/`), the `refal2c/` generator (`.ref → C`, see its README),
  `tier3/` (acceptance loop for LLM candidates), `agent_tool.py` +
  `mcp_server.py` (LLM-agent tooling)
- `examples/` — inputs `TMg<n>.xml` (the "P → QQ" task)
- `out/sc_time/` — golden output oracles `s2_*.xml`, measurements in
  `bakeoff_2026.json`
- `result/TMDoublePQ/` — SCP4 residuals (`r_TMDoublePQ*.ref`)
- documents: `BAKEOFF.md` (market comparison + energy column),
  `REALISTIC_FIGURES.md` (honest numbers), `SPEEDUP_3600.md`
  ("hour→second"), `VERIFICATION.md` (independent-verification protocol:
  Tier A ≈ 5 min, Tier B — full toolchain rebuild ≈ 40 min),
  `AGENTS.md` (agent tooling, Copilot/MCP),
  `RELATED_WORKS_2000_2005.md`
  (business and outreach documents live in a private repository, available
  on request)
- broader evidence: [`golden-tests`](https://github.com/pkarliukou/golden-tests)
  — fixed-protocol acceptance records beyond `VERIFICATION.md` (XSLT 90/90,
  Lox 265-script suite ×3, DSL generators, stitching benchmarks)

## Quick start

```bash
python3 bench/refal2c/agent_tool.py status
python3 bench/refal2c/agent_tool.py generate \
    --ref result/TMDoublePQ/r_TMDoublePQ_2.ref --entry Gmst1 --style content --out /tmp/r2.c
python3 bench/refal2c/agent_tool.py build   --src /tmp/r2.c --out /tmp/r2
python3 bench/refal2c/agent_tool.py verify  --bin /tmp/r2          # JUDGE: byte-check 6/6
python3 bench/refal2c/agent_tool.py bench   --bin /tmp/r2 --sizes 16,32,64,256
python3 bench/refal2c/mcp_selftest.py                              # MCP session "as with Copilot": 26/26
python3 bench/refal2c/tier3.py submit --src bench/refal2c/tier3/candidates/cand_v2.c --note demo
```

For LLM agents (GitHub Copilot, Cursor, Claude Code): the server is already
described in `.mcp.json` — instructions in `AGENTS.md`.

## Attribution

Original work: **Karliukou, Nemytykh (2002)**, «Supercompilation of Double
Interpretation. (How One Hour of the Machine's Time Can Be Turned to One
Second)». Turing-machine examples and XSLT styles come from the authors'
archive. The SCP4 distribution, Refal-5 libraries and other source materials
live in the `karliukou-legacy-archive` repository and remain under the rights
of their holders. The stand, tools and documents of 2026 — © P. N. Karliukou.

## License

Two-layer licensing (full Apache text in `LICENSE`, area boundaries in
`LICENSE-POLICY.md`, attribution in `NOTICE`):

- **Stand code** (`bench/`, `.mcp.json`, scripts, the `.ref` generator) —
  **Apache License 2.0**: free to use, modify and redistribute, including
  commercially, with notices preserved; includes a patent grant.
- **Research documents** (`README.md`, `README.ru.md`, `BAKEOFF.md`,
  `REALISTIC_FIGURES.md`, `SPEEDUP_3600.md`, `AGENTS.md`,
  `RELATED_WORKS_2000_2005.md`) — **CC BY 4.0**
  (<https://creativecommons.org/licenses/by/4.0/>): free to use with
  attribution.
- **Legacy materials** (the SCP4 distribution, Refal-5 libraries, 2001 demo
  sources, `r_*.ref` residuals, tables of the 2002 paper) — remain under the
  rights of their holders and are **not** covered by the licenses above
  (see area C in `LICENSE-POLICY.md` and `NOTICE`).

Commercial support, pilots and exclusive agreements are arranged separately:
via GitHub Issues of this repository.

## Consulting & contact

Verified-specialization services — interpreter speedups with golden-oracle proof,
equivalence migrations for legacy rules/XML estates, and acceptance harnesses for
AI-generated code — are available on a fixed-fee basis (2-week audit first).
Open an issue here or reach out at <https://github.com/pkarliukou>:
the first step is a free 20-minute triage call, no pitch deck.
Independent verification sources live in the companion repository:
<https://github.com/pkarliukou/golden-tests>.
