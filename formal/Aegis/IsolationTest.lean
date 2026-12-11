/-
IsolationTest.lean — concrete property tests: build a small EPT by hand and
confirm the isolation theorems hold on real addresses.

  rootIn : a single leaf mapping GPA[0/0/0/0] -> host frame 5, inside the
           guest window [0, 0x200000) (2 MiB).
           -> translation of GPA 0 lands on frame 5, which is bounded.
           -> frame 1000 (outside the window) is unreachable.

These are not new claims; they exercise the proved theorems on concrete data.
-/
import Aegis.EptModel
import Aegis.Isolation

-- The per-branch simp lists intentionally include every table definition.
set_option linter.unusedSimpArgs false

namespace Aegis

open Access

/-- Guest window used by the demo hypervisor (0 .. 2 MiB). -/
def WIN_BASE : Nat := 0
def WIN_LIMIT : Nat := 0x200000

/-- One in-scope leaf: present, R/W/X, host frame 5. -/
def eptIn : EptEntry := { present := true, read := true, write := true, exec := true, physFrame := 5 }

def ptIn  : PT   := fun i => if i = 0 then some eptIn else none
def pdIn  : PD   := fun i => if i = 0 then some ptIn else none
def pdpIn : PDPT := fun i => if i = 0 then some pdIn else none
def rootIn : PML4 := fun i => if i = 0 then some pdpIn else none

/-- `rootIn` is bounded: its only reachable leaf (frame 5) is inside the window. -/
theorem rootIn_bounded : BoundedLeaf rootIn WIN_BASE WIN_LIMIT := by
  intro i4 i3 i2 i1
  by_cases h4 : i4 = 0
  · subst i4
    by_cases h3 : i3 = 0
    · subst i3
      by_cases h2 : i2 = 0
      · subst i2
        by_cases h1 : i1 = 0
        · subst i1
          simp [leafAt, rootIn, pdpIn, pdIn, ptIn]
          decide
        · simp [leafAt, rootIn, pdpIn, pdIn, ptIn, h1]
      · simp [leafAt, rootIn, pdpIn, pdIn, ptIn, h2]
    · simp [leafAt, rootIn, pdpIn, pdIn, ptIn, h3]
  · simp [leafAt, rootIn, pdpIn, pdIn, ptIn, h4]

/-- GPA 0 (indices 0/0/0/0) translates to host frame 5. -/
theorem good_translate : eptTranslate rootIn 0 Access.read = some 5 := by
  rfl

/-- Isolation on a concrete address: GPA 0 lands inside [0, 2 MiB). -/
theorem example_in_window : 0 ≤ frameBytes 5 ∧ frameBytes (5 + 1) ≤ WIN_LIMIT := by
  exact ept_spatial_isolation rootIn 0 WIN_LIMIT rootIn_bounded good_translate

/-- A host frame outside the window (frame 1000) is unreachable by any gpa. -/
theorem bad_frame_unreachable :
    ¬ (∃ gpa : Nat, ∃ acc : Access, eptTranslate rootIn gpa acc = some 1000) := by
  apply ept_host_disjointness rootIn 0 WIN_LIMIT rootIn_bounded
  decide

end Aegis
