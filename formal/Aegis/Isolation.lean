/-
Isolation.lean — AEGIS-VMM spatial-isolation theorems.

Theorems proved here (zero `sorry`, zero custom axioms):
  1. A guest access to an absent/non-present or permission-less leaf is
     translated to `none` (refused by the EPT).
  2. `ept_spatial_isolation`: if every present leaf maps into `[base, limit)`,
     then every successfully-translated frame lies inside that window.
  3. `ept_host_disjointness`: a corollary — any host frame outside the window
     is unreachable by any guest memory access.
-/
import Aegis.EptModel

namespace Aegis

open Access

/--
1a. If the guest address's leaf is absent entirely (some level `none`), the
walk yields `none` — access is refused.
-/
theorem ept_absent_denies (root : PML4) (gpa : Nat) (acc : Access)
    (hlack : leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) = none) :
    eptTranslate root gpa acc = none := by
  unfold eptTranslate
  rw [hlack]

/--
1. `ept_non_present_denies_access`: if the leaf resolves but its `present` bit
is clear, the translation is refused → `none`.
-/
theorem ept_non_present_denies_access (root : PML4) (gpa : Nat) (acc : Access)
    {e : EptEntry}
    (hleaf : leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) = some e)
    (hnp : e.present = false) :
    eptTranslate root gpa acc = none := by
  unfold eptTranslate
  rw [hleaf]
  simp [hnp]

/--
1b. If the leaf is present but lacks the requested R/W/X permission bit, the
translation is refused → `none`.
-/
theorem ept_perm_denies_access (root : PML4) (gpa : Nat) (acc : Access)
    {e : EptEntry}
    (hleaf : leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) = some e)
    (hp : e.present = true) (hperm : accessOK acc e = false) :
    eptTranslate root gpa acc = none := by
  unfold eptTranslate
  rw [hleaf]
  simp [hp, hperm]

/--
1c. If any high level along the walk resolves to `none` (e.g. the EPT PML4 slot
for this address does not exist), access is refused.
-/
theorem ept_level_absent_denies (root : PML4) (gpa : Nat) (acc : Access)
    (hroot : root (idx gpa 39) = none) :
    eptTranslate root gpa acc = none := by
  unfold eptTranslate
  simp [leafAt, hroot]

/--
2. `ept_spatial_isolation`: given a window `[base, limit)` such that every
present leaf reachable from `root` maps inside it, ANY successful translation
lands strictly inside the window.
-/
theorem ept_spatial_isolation (root : PML4) (base limit : Nat)
    (hbound : BoundedLeaf root base limit)
    {gpa : Nat} {acc : Access} {hf : Nat}
    (ht : eptTranslate root gpa acc = some hf) :
    base ≤ frameBytes hf ∧ frameBytes (hf + 1) ≤ limit := by
  obtain ⟨e, hleaf, _hp, _hpacc, hframe⟩ := eptTranslate_sound root gpa acc hf ht
  have hb : base ≤ frameBytes e.physFrame ∧ frameBytes (e.physFrame + 1) ≤ limit :=
    by
      have hb0 := hbound (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12)
      rw [hleaf] at hb0
      exact hb0
  rw [hframe] at hb
  exact hb

/--
3. `ept_host_disjointness`: a corollary — any host physical frame outside the
guest window can never be reached by any `gpa`/`access`, because every
translated frame is bounded.
-/
theorem ept_host_disjointness (root : PML4) (base limit : Nat)
    (hbound : BoundedLeaf root base limit) {hf : Nat}
    (hout : ¬ (base ≤ frameBytes hf ∧ frameBytes (hf + 1) ≤ limit)) :
    ¬ (∃ gpa : Nat, ∃ acc : Access, eptTranslate root gpa acc = some hf) := by
  rintro ⟨gpa, acc, ht⟩
  exact hout (ept_spatial_isolation root base limit hbound ht)

end Aegis
