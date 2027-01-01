# Finding the original Persephone files

The [implementation baseline](persephone-implementation-baseline.md),
[planning notes](../../validation/migration/pre-split-notes/) and
[reference snapshots](../../validation/migration/source-snapshot/tools/reference/)
retain their original relative links. The 28 links affected by the repository
split point to 22 distinct files and directories. Use the original paths below
to find the preserved copies.

The [source manifest](../../validation/migration/pre-split-manifest.json)
identifies Persephone3 `8450d6e`. The [commit map](../../validation/migration/original-to-filtered-commits.txt)
maps it to Kalos `64b578c`. The two planning notes are separate archived
copies outside that manifest.

## Browse the original links offline

From the Kalos repository root, run the following command with Python 3
and Git. Choose a new directory for the reading copy.

```sh
python3 tools/render-history.py ../linked-history
```

Open `README.md` in the new directory in a Markdown viewer. The
[script](../../tools/render-history.py) restores the original file layout,
checks the copied files against the split manifest except for the two
planning notes, and verifies all local links. It reads six contracts from
the local Git history at `64b578c`. A shallow clone missing that commit
cannot rebuild the copy. No network access is needed.

The original archives stay unchanged, so a link checker pointed directly
at them will still report the 28 moved references. The reading copy includes
the linked evidence. Running the historical scripts requires the original
project and its dependencies.

## Project files

| Original path | Preserved copy |
|---|---|
| `EXTERNAL_LIBRARY_EVALUATION.md` | [Library evaluation](../../validation/migration/pre-split-notes/EXTERNAL_LIBRARY_EVALUATION.md) |
| `KALOS_REPOSITORY_SPLIT_PLAN.md` | [Split plan](../../validation/migration/pre-split-notes/KALOS_REPOSITORY_SPLIT_PLAN.md) |
| `IMPLEMENTATION_STATUS.md` | [Implementation baseline](persephone-implementation-baseline.md) |
| `src/state_space.cpp` | [State space implementation](../../validation/migration/source-snapshot/src/state_space.cpp) |
| `inst/tinytest/fixtures/native/arma-fit-cases.R` | [ARMA cases](../../validation/fixtures/native/arma-fit-cases.R) |

## Contracts under `tools/native-tests/`

The reference notes also refer to this directory as `../native-tests/`.
These links open the contracts at the mapped commit. The [current contracts](../contracts/)
describe subsequent work.

- [arma-identification-contract.md](https://github.com/statistikat/kalos/blob/64b578c2cbc4f6657e5b4166243db57092825425/docs/contracts/arma-identification-contract.md)
- [arma-information-contract.md](https://github.com/statistikat/kalos/blob/64b578c2cbc4f6657e5b4166243db57092825425/docs/contracts/arma-information-contract.md)
- [diffuse-state-space-contract.md](https://github.com/statistikat/kalos/blob/64b578c2cbc4f6657e5b4166243db57092825425/docs/contracts/diffuse-state-space-contract.md)
- [regression-information-contract.md](https://github.com/statistikat/kalos/blob/64b578c2cbc4f6657e5b4166243db57092825425/docs/contracts/regression-information-contract.md)
- [state-space-contract.md](https://github.com/statistikat/kalos/blob/64b578c2cbc4f6657e5b4166243db57092825425/docs/contracts/state-space-contract.md)
- [tramo-information-contract.md](https://github.com/statistikat/kalos/blob/64b578c2cbc4f6657e5b4166243db57092825425/docs/contracts/tramo-information-contract.md)

## Reference files under `tools/reference/`

| Original location | Preserved files or directories |
|---|---|
| Top level | [NATIVE_PROVENANCE.md](../../validation/migration/source-snapshot/tools/reference/NATIVE_PROVENANCE.md), [verify-arma-fits.R](../../validation/migration/source-snapshot/tools/reference/verify-arma-fits.R), [fit-timing.R](../../validation/migration/source-snapshot/tools/reference/fit-timing.R) |
| `timings/2026-11-13-arma-fit/` | [raw.csv](../../validation/reference/timings/2026-11-13-arma-fit/raw.csv), [summary.csv](../../validation/reference/timings/2026-11-13-arma-fit/summary.csv), [by-model.csv](../../validation/reference/timings/2026-11-13-arma-fit/by-model.csv), [metadata.R](../../validation/reference/timings/2026-11-13-arma-fit/metadata.R) |
| `information/2026-11-14-regression-joint/` | [metadata.R](../../validation/reference/information/2026-11-14-regression-joint/metadata.R), [timings.csv](../../validation/reference/information/2026-11-14-regression-joint/timings.csv) |
| `information/` | [2026-11-13-tramo](../../validation/reference/information/2026-11-13-tramo/), [2026-11-14-tramo](../../validation/reference/information/2026-11-14-tramo/) |
