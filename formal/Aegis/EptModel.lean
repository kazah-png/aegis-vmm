/-
EptModel.lean — AEGIS-VMM ×86_64 4-level EPT formal model.

A faithful mathematical model of the Intel 64 4-level Extended Page Table walk
(SDM Vol. 3C, §28.3):
  EPT PML4 → EPT PDPT → EPT PD → EPT PT → physical frame.

The whole point of AEGIS-VMM is spatial isolation: the guest must never be able
to reach any host physical frame outside its declared `[base, limit)` window.
This file defines the pure data model (addresses, access kinds, entries, the
four walked tables) and the `eptTranslate` semantics. Theorems live in
Isolation.lean.

Design note on provability: this model is deliberately dependency-free (no
Mathlib). Addresses are modelled as `Nat`. The 9-bit indices are produced by
`idx` (which always lands in [0,512) by construction) but the proof obligations
never need to bound them, because every table is a total function over `Nat`
returning `Option`. The isolation reasoning is therefore entirely structural,
which keeps the proofs small and checkable with the core library only.
-/

namespace Aegis

/-- Size of one 4 KiB page, in bytes. -/
def pageSize : Nat := 4096

/-- Convert a physical frame number to its base physical byte address. -/
def frameBytes (n : Nat) : Nat := n * pageSize

/-- Hardware memory access kinds the hypervisor distinguishes for enforcement. -/
inductive Access where
  | read
  | write
  | exec
deriving DecidableEq, Repr

/--
An EPT leaf / permission-bearing entry. `present` marks the mapping live and
`read`/`write`/`exec` grant the corresponding rights; `physFrame` is the host
physical frame number the guest page resolves to.
-/
structure EptEntry where
  present : Bool
  read : Bool
  write : Bool
  exec : Bool
  physFrame : Nat
deriving DecidableEq, Repr

/-- Grant check for one access kind against an entry's permission bits. -/
def accessOK (acc : Access) (e : EptEntry) : Bool :=
  match acc with
  | Access.read => e.read
  | Access.write => e.write
  | Access.exec => e.exec

/-- The four walked tables; each maps a 9-bit index to an optional child. -/
abbrev PT := Nat → Option EptEntry   -- Page Table: index → leaf frame
abbrev PD := Nat → Option PT         -- Page Directory: index → PT
abbrev PDPT := Nat → Option PD       -- Page-Directory-Pointer Table → PDPT
abbrev PML4 := Nat → Option PDPT     -- Page-Map Level-4 (root) → PDPT

/--
The 9-bit page-table index at `shift` bits above the 12-bit offset. Because we
reduce modulo 512, the result always lies in [0, 512), matching hardware.
-/
def idx (gpa : Nat) (shift : Nat) : Nat := (gpa / (2 ^ shift)) % 512

/--
The 4-level walk: resolve the leaf entry for a guest physical address's four
indexes. Returns `none` when any level is absent (no child present).
-/
def leafAt (root : PML4) (i4 i3 i2 i1 : Nat) : Option EptEntry :=
  match root i4 with
  | none => none
  | some pdpt =>
    match pdpt i3 with
    | none => none
    | some pd =>
      match pd i2 with
      | none => none
      | some pt => pt i1

/--
Translation semantics: returns the raw leaf frame (in frame units) if the walk
resolves AND the leaf is present AND grants `acc`; otherwise `none`.
-/
def eptTranslate (root : PML4) (gpa : Nat) (acc : Access) : Option Nat :=
  match leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) with
  | none => none
  | some e =>
    if e.present && accessOK acc e then
      some e.physFrame
    else none

/--
Spatial bound predicate: every present leaf reachable from `root` maps into the
guest window `[base, limit)` in byte space. `none` leaves impose no constraint.
-/
def BoundedLeaf (root : PML4) (base limit : Nat) : Prop :=
  ∀ i4 i3 i2 i1 : Nat,
    match leafAt root i4 i3 i2 i1 with
    | some e => base ≤ frameBytes e.physFrame ∧ frameBytes (e.physFrame + 1) ≤ limit
    | none => True

/--
Soundness: a successful translation originates from (and only from) a leaf that
is present, grants `acc`, and sits exactly at the guest address's four indexes;
furthermore the returned raw frame IS that leaf's physFrame.
-/
theorem eptTranslate_sound (root : PML4) (gpa : Nat) (acc : Access) (hf : Nat)
    (h : eptTranslate root gpa acc = some hf) :
    ∃ e : EptEntry,
      leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) = some e ∧
      e.present = true ∧
      accessOK acc e = true ∧
      e.physFrame = hf := by
  unfold eptTranslate at h
  -- Split the walk result into `some e0` or `none` WITHOUT letting `cases`
  -- substitute into the surrounding goal (which would break the conjunct).
  have hw : (∃ e0 : EptEntry, leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) = some e0)
            ∨ (leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) = none) := by
    cases w : leafAt root (idx gpa 39) (idx gpa 30) (idx gpa 21) (idx gpa 12) with
    | some e0 => exact Or.inl ⟨e0, rfl⟩
    | none => exact Or.inr rfl
  cases hw with
  | inr hnone =>
      simp [hnone] at h
  | inl he =>
      rcases he with ⟨e0, hl2⟩
      rw [hl2] at h
      -- `simp` reduces `(if b then some x else none) = some hf` to
      -- `(b ∧ x = hf)` since a `some` result forces the condition true.
      simp at h
      rcases h with ⟨⟨hp, hpacc⟩, hfeq⟩
      exact ⟨e0, ⟨hl2, ⟨hp, ⟨hpacc, hfeq⟩⟩⟩⟩

end Aegis
