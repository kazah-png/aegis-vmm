# Contributing

Thanks for contributing to AEGIS-VMM. Keep pull requests focused and documented.

## Scope

This is a Type-1 hypervisor + formal-verification research project. Patches must
be **authorized-lab only** in nature and should not add functionality aimed at
circumventing controls on hardware/platforms you do not own.

## What we look for

- **SDM accuracy** — any VMCS encoding, MSR index, or CR bit change must cite the
  Intel SDM Vol. 3C field (keep the comment).
- **Formal rigor** — Lean proofs stay `sorry`-free and Mathlib-free.
- **Clean build** — no warnings under `-Wall -Wextra -Werror`.
- **Reproducible** — `make` and `cd formal && lake build` green on CI.

## Process

1. Branch off `main`, prefix your branch `aegis/`.
2. Keep changes small; one concern per PR.
3. Include a description of what/why and the verification you ran.
4. Run `make` and `lake build` before opening the PR.

See [SECURITY](SECURITY.md) for reporting, and [CHANGELOG](CHANGELOG.md) for
version history.
