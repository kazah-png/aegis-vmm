import Lake
open Lake DSL

package aegis where
  -- Purpose-built formal model of the AEGIS-VMM EPT subsystem.
  -- Intentionally no external dependencies: the proofs rely only on the core
  -- Lean libraries, so `lake build` needs no Mathlib download.

lean_lib Aegis where
  roots := #[`Aegis]

@[default_target]
lean_exe aegis_proof where
  root := `Main
