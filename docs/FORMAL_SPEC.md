# Formal Specification

This documents how the C EPT structures map onto the Lean 4 model and what the
proved theorems actually claim.

## Mapping (C → Lean)

| C (`include/mm.h`)                     | Lean (`formal/Aegis/EptModel.lean`)          |
|----------------------------------------|----------------------------------------------|
| `struct ept_pte { present, read, write, exec, phys_frame ; }` | `structure EptEntry { present read write exec physFrame : ... }` |
| PML4 / PDPT / PD / PT pointer arrays    | `abbrev PML4 := Nat → Option PDPT` … (sparse, total) |
| 9-bit indexes from GPA                  | `idx gpa shift = (gpa / 2^shift) % 512`      |
| 4-level walk, permission + present gate | `eptTranslate root gpa acc : Option Nat`     |
| guest window `[base, limit)`            | `BoundedLeaf root base limit`                |

`physFrame` is held in **frame units**; `frameBytes n = n * 4096` converts to a
byte base.

## Theorems (all proved, zero `sorry`, zero axioms, no Mathlib)

1. **`ept_non_present_denies_access`** (+ `ept_absent_denies`,
   `ept_perm_denies_access`, `ept_level_absent_denies`)
   Any address whose walk hits an absent level, a `present = false` leaf, or a
   leaf lacking the requested R/W/X bit is translated to `none` → refused.

2. **`ept_spatial_isolation`**
   If every present leaf reachable from the root maps inside `[base, limit)`
   (i.e. `BoundedLeaf`), then every successful translation `hf` satisfies
   `base ≤ frameBytes hf ∧ frameBytes (hf+1) ≤ limit`.
   In other words: the guest can only ever land inside its window.

3. **`ept_host_disjointness`**
   Corollary: any host frame outside `[base, limit)` is unreachable — there is
   no `gpa`/`access` for which `eptTranslate` returns it.

## Soundness assumption

The model is faithful for the demo: permission bits are enforced at the leaf in
`eptTranslate` (`e.present && accessOK acc e`), matching how a minimal EPT page
table is walked. The `BoundedLeaf` premise is the hypervisor's construction
invariant — `mm.c/ept_build` never installs a leaf pointing outside the guest
window.

## Verification

```bash
cd formal && lake build     # type-checks + proves every theorem, no sorry
```
