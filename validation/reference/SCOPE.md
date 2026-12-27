# Native backend scope and reference provenance

Item 16 recorded the original interface and the artifacts used for reference
calculations. See the [current contracts](../../docs/contracts/) for the
capabilities of the native engine.

## Verify the inventory

```sh
# Verify historical bytes, then check fixture integrity and comparison rules.
python3 tools/verify-migration.py
Rscript validation/reference/verify.R
```

The offline R verifier requires `digest`. Use `--live` for a replay with the
pinned rjd3 packages, rJava and RProtoBuf. The generator writes to the
fixture tree, so keep regeneration experiments in a separate checkout.
An existing inventory rejects changes to package versions, JAR hashes, R or
JVM unless explicitly invoked with `--refresh-reference` for a reviewed update.
Once a corpus exists, direct `inventory.R` invocation stops before loading the
oracle or changing any artifacts, including with `--refresh-reference`. Use
`generate.R` (or `generate.R --refresh-reference` for a reviewed oracle change)
so inventory, fresh calculations and checksums are regenerated together.

The outputs in `validation/fixtures/backend/` are:

| Artifact | Meaning |
| --- | --- |
| `oracle-manifest.R` | Exact package metadata, JAR paths/SHA256/Maven metadata, runtime JVM/classpath, R version and generator fingerprints |
| `specification-options.csv` | 113 parameters from the 15 installed setters, including defaults as R expressions |
| `requested-outputs.csv` | 57 default output requests found by parsing the package's actual `userdefined_default` assignment |
| `expanded-templates.rds` | Concrete backend specifications for all 13 supported templates |
| `inventory-checksums.csv` | SHA256 of the four inventory artifacts above |

The oracle uses rjd3toolkit, rjd3x13 and rjd3tramoseats **3.9.0**, rjd3jars
**0.0.6**, and JD+ **3.9.0** JARs. The captured JVM runtime is
**27.0.1.0.2+1**; the JD+ manifests declare build Java **21**. The inventory
captures all 20 JARs installed in the inventoried packages, including rJava
JRI artifacts; the separate classpath records which seasonal-adjustment
artifacts were actually loaded. Recorded installation paths are evidence, not
paths to hardcode in the runtime package.

The researched upstream commit
[`15f1821fa71a949f842a5891e7cd68c83187f76d`](https://github.com/jdemetra/jdplus-main/commit/15f1821fa71a949f842a5891e7cd68c83187f76d)
declares 3.9.1-SNAPSHOT. The [provenance record](NATIVE_PROVENANCE.md)
identifies release commit `cd50b84773c2bdbf7a067a497954bb6d46cdb81b` and
matches all 16 JD+ 3.9.0 JARs to Maven Central checksums. The runtime
manifest pins the artifacts. Exact source revisions for the installed
rjd3 wrappers remain unresolved.

## Original scope and responsibilities

All published constructor templates and specification blocks were candidates
for replacement. The CSV's `not_implemented` entries describe this initial
inventory. Each method and combination of options requires qualification.

| Area | Required work | Responsible role |
| --- | --- | --- |
| Public specs, contexts and results | Versioned contract, field registry, legacy conversion, selected backend and capability errors | Package/R integrator, item 17 with 6/8/10/12 |
| Numerical foundations and fixed models | Dates/domains, regressors, likelihood/optimization, SARIMA, covariance and forecasts | Numerical C++ engineer, items 19/20 |
| Automatic policies | Transform/regression/outlier/model selection with distinct X-13/TRAMO behavior | Numerical engineer and domain reviewer, items 21/23 |
| Decomposition | X-11 filters/passes/endpoints; SEATS admissibility/canonical decomposition/extraction/uncertainty | Numerical engineer and domain reviewer, items 22/24 |
| Diagnostics and benchmarking | All required typed statistics, categories and method-specific report outputs | Numerical/R engineers, item 25 |
| Product integration | R-side hierarchy/weights, serialization, plots and dashboards | R integrator, items 9/13/26 |
| Numerical qualification | Pinned direct-backend fixtures, independent invariants, per-field tolerances and discrepancy review | Validation owner plus independent domain reviewer, items 18/14/26 |
| Distribution | Portable Rcpp build, no-Java install/load/default execution, dependency removal | Build owner/package maintainer, items 19/27/15 |

The requested output list is only one part of the contract. Direct consumers
also require `preprocessing$description$variables`, fitted coefficient order
and covariance, likelihood degrees of freedom, transformation flags, X-11
intermediate tables including d8/d10, selected filters, SEATS components, and
report diagnostic p-values. Item 18's raw field schema captures observed shapes;
item 17 must map every actual consumer into the normalized contract.

The first fitting work covered explicit transformations, fixed orders and
X-11. Both X-13 and TRAMO/SEATS now support automatic RSA3. Unsupported
requests must still produce an explicit refusal.

## Authorship and unresolved gates

The new inventory/reference scripts are authored for this repository. No Java
implementation or JAR is copied into it. Initial fixtures use a local synthetic
formula, so no external input dataset is needed. Existing package licensing
continues to apply to newly authored repository code.

Upstream JDemetra+/rjd3 declare EUPL terms, whereas Persephone declares MIT.
This inventory is not a relicensing decision. Before source-derived numerical
code is copied or translated, record the exact upstream source, applicable
licence/notices and distribution approach; review the chosen Rcpp/numerical
library's licensing too. A future independent implementation must also record
algorithm references and authorship. A source SHA must not be invented from a
matching version number.

See the [provenance record](NATIVE_PROVENANCE.md) for the release evidence
and remaining distribution review. The inventory alone cannot establish
support for individual combinations of options.
