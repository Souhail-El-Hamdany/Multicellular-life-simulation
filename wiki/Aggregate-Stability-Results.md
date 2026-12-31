# Aggregate Stability Results (Phase 4.3)

Execution of the [Phase 4 Step 3 study contract](Phase4-Step3-Aggregate-Stability.md).
Question: do multicellular aggregates *persist*, and which mechanism —
mechanical stress or energy starvation — breaks them apart?

## Protocol

- 15 conditions × 5 seeds (1–5) × 36,000 fixed ticks (600 sim-s) headless.
- Control = all defaults. E1–E5 vary one parameter each via new CLI
  overrides (`--gene-range`, `--adhesion-cost`, `--bond-break-threshold`).
- New instrumentation: `max_bond_stretch`, `stress_detachments`,
  `starvation_detachments` CSV columns; `detachments` split by cause.
- Runner: `experiments/aggregate_stability/run_sweeps.py`;
  analyzer: `experiments/aggregate_stability/analyze.py`;
  raw CSVs: `exp/aggregate_stability/` (git-ignored).
- Metrics are run-level aggregates over the CSV time series; "multi_late"
  is the mean `multicellular` count over the second half of the run.

## Headline results

| cond | variable | final org | final multi | multi_late | cells | peak bonds | mean bonds | final bonds | divisions | det | stress | starve |
|------|----------|----------:|------------:|-----------:|------:|-----------:|-----------:|------------:|----------:|----:|-------:|-------:|
| ctrl | — | 100.0 | 89.8 | 89.5 | 702 | 280.8 | 23.8 | 0.2 | 415 | 15.4 | 0.0 | 15.4 |
| e1_adh0 | adhesion ×0 | 99.8 | 94.6 | 92.6 | 738 | 73.4 | 5.6 | 0.0 | 428 | 0.8 | 0.0 | 0.8 |
| e1_adh05 | adhesion ×0.5 | 100.0 | 93.2 | 92.7 | 667 | 280.6 | 23.7 | 1.6 | 410 | 7.4 | 0.0 | 7.4 |
| e1_adh20 | adhesion ×2 | 100.0 | 93.6 | 90.6 | 733 | 323.8 | 26.3 | 0.0 | 413 | 33.0 | 0.0 | 33.0 |
| e2_rnglo | adh. range low | 100.0 | 85.6 | 87.8 | 674 | 167.2 | 15.7 | 0.2 | 426 | 5.2 | 0.0 | 5.2 |
| e2_rnghi | adh. range high | 100.0 | 85.0 | 84.1 | 676 | 416.6 | 34.4 | 0.0 | 415 | 23.2 | 0.0 | 23.2 |
| e3_div0 | div. prob 0 | 100.0 | 20.0 | 14.3 | 204 | 30.0 | 5.0 | 7.2 | 124 | 0.4 | 0.0 | 0.4 |
| e3_divlo | div. prob 0–0.1 | 100.0 | 81.0 | 82.6 | 626 | 271.0 | 23.6 | 0.0 | 401 | 6.0 | 0.0 | 6.0 |
| e3_divhi | div. prob 0–0.6 | 100.0 | 91.0 | 92.1 | 721 | 295.0 | 26.7 | 0.0 | 421 | 21.6 | 0.0 | 21.6 |
| e4_cost0 | upkeep 0 | 99.8 | 91.0 | 90.3 | 702 | 274.4 | 24.6 | 0.0 | 409 | 0.0 | 0.0 | 0.0 |
| e4_cost05 | upkeep 0.05 | 100.0 | 93.4 | 92.9 | 675 | 238.6 | 23.1 | 0.6 | 397 | 6.6 | 0.0 | 6.6 |
| e4_cost30 | upkeep 0.3 | 100.0 | 86.2 | 83.1 | 670 | 233.2 | 21.5 | 0.0 | 413 | 42.4 | 0.0 | 42.4 |
| e5_brk10 | break @1.0 | 100.0 | 89.8 | 89.5 | 702 | 280.8 | 23.8 | 0.2 | 415 | 15.4 | 0.0 | 15.4 |
| e5_brk50 | break @5.0 | 100.0 | 89.8 | 89.5 | 702 | 280.8 | 23.8 | 0.2 | 415 | 15.4 | 0.0 | 15.4 |
| e5_brkinf | break @10⁶ | 100.0 | 89.8 | 89.5 | 702 | 280.8 | 23.8 | 0.2 | 415 | 15.4 | 0.0 | 15.4 |

All values are means over 5 seeds. `det` = `detachments` (broken bonds);
`stress`/`starve` are the cause-split counters.

## Findings (observations)

1. **Bonded aggregates are transient; unbonded multicellular organisms are
   not.** In every adhesion-enabled condition, `total_bonds` peaks at
   ~70–420 around t≈40–225 s, then collapses to ≈0 for the rest of the run.
   Meanwhile `multicellular` stays at ~85–95% of the population through
   t=600 s. Cells remain in the organism via fixed polar anchors — bonds
   are not what holds the "organism" together.

2. **Stress breaking never fires.** `max_bond_stretch` = 0.000 in all 75
   runs; `avg_cell_offset` ≈ 0 because the anchor spring dominates the weak
   bond forces. E5 is a clean demonstration: break thresholds of 1.0, 2.5,
   and 10⁶ produce **bit-identical** runs (same seeds → same RNG stream →
   same stats). `BOND_BREAK_THRESHOLD` is dead code under current dynamics.
   See study-contract §9.1 for the semantics decision.

3. **All counted detachments are starvation breaks**, and they scale with
   adhesion upkeep cost: 0 → 0.0, 0.05 → 6.6, 0.1 → 15.4, 0.3 → 42.4 per
   run. Upkeep pushes marginally-fed bonded cells to exactly 0 energy, and
   `breakStressBonds` cuts their bonds while they are still alive.

4. **Most bond loss is silent.** `detachments` totals 0–42 per run while
   hundreds of bonds disappear: `cullDeadCells` strips bonds of dead cells
   without counting a detachment. Cell turnover — not bond breaking — is
   the dominant bond-removal mechanism. Late-run detachment rate is ≈0
   (det/div ≈ 0.000–0.02), because divisions also stop early (energy floor
   + `MAX_CELL_COUNT` saturation).

5. **E1 — adhesion strength predicts bond formation, not persistence.**
   Peak bonds scale with the adhesion gene range (×0: 73 — re-evolved via
   mutation; ×0.5: 281; ×2: 324), and higher strength means more upkeep
   drain → more starvation breaks (0.8 → 7.4 → 33.0). But final bonds are
   ≈0 at every level, and the ×0 condition has the *highest* late
   multicellular fraction (92.6) — no upkeep cost means more energy for
   division. Adhesion strength currently buys bond formation and an energy
   tax, nothing else.

6. **E2 — adhesion range controls cluster density, as hypothesized.**
   Founder range 0.5–1.0 → peak 167 bonds; 1.5–3.0 → peak 417. Wider
   reach bonds more neighbors per division. Persistence unchanged.

7. **E3 — division rate bounds multicellularity, with saturation.**
   div-prob 0 (founders) → multi_late 14.3, cells 204, divisions 124
   (mutation re-enables the gene). Range 0–0.1 → 82.6; 0–0.2 (ctrl) → 89.5;
   0–0.6 → 92.1. Above ~0.1 the per-tick probability stops mattering —
   division is gated by cell energy ≥50, the 2 s organism cooldown, and the
   8-cell cap, not by the probability roll.

8. **E4 — maintenance cost selects against adhesion, weakly.** Cost 0.3
   cuts late multicellular fraction from ~90 to ~83 and triples
   detachments, but does not prevent multicellularity — because the census
   counts unbonded multi-cell organisms, which pay no upkeep.

## Interpretation (separated from observations)

- The simulation currently has **two different "multicellular" phenomena
  sharing one metric**: bonded aggregates (transient, ~2–4 min) and
  multi-cell organisms held by genome/body-plan anchors (persistent). The
  `multicellular` CSV column cannot distinguish them; `total_bonds` can.
- For Phase 5 (energy storage/cooperation), the relevant prerequisite —
  *persistent physical association* — is **not met**: bonds do not survive
  cell turnover, and nothing fragments an organism when bonds break
  (budding is Step 4). Energy sharing built on bonds would act on a
  mostly-empty bond graph.
- Candidate directions (not decided here): make bond loss count cell-death
  stripping explicitly; let high cell turnover select for adhesion;
  strengthen internal forces so stretch becomes nonzero; or redefine
  organism = bond-connected component so fragmentation is observable.

## Reproduce

```powershell
python experiments/aggregate_stability/run_sweeps.py --jobs 8   # ~75 min on 8 cores
python experiments/aggregate_stability/analyze.py
```
