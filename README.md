# cfp-opt

Counterfactual Partitioning (CFP), operator-agnostic. `CFPCore` is a header-only
C++17 interface library (`include/cfp/Core/`), exported as the CMake target
`cfp::core`.

## Formulation: functional dependencies only

A **functional dependency** maps iteration points to locations (`root`, `index`),
one per access of a site, each with a role: `StateTarget`, `StateSource`, `Read`,
`Write`. Nothing classifies dimensions as parallel or reduction, and no algebra
of the update (associativity, identity, monoid) is assumed.

For the state-target dependency `t` and an assignment `u` of points to units:

| Condition | Statement | Check |
|---|---|---|
| Co-location | `t(p) = t(q) => u(p) = u(q)` | `checkCoLocation` |
| Disjoint target classes | `u != v => T(u) ∩ T(v) = ∅` | `checkDisjointTargets` |
| Footprint isolation | a location one unit writes is not accessed by another | `checkFootprintIsolation` |

Co-location means no location's updates are split across units, so no partial
results are ever merged. On points that have a target, co-location and
disjointness are equivalent (derivation in `FunctionalDependency.h`); both are
checked, independently. Shared reads are allowed; `footprints()` / `overlap()`
report them (a stencil's halo).

Scope of the checks: they enumerate a finite domain, so they decide the
conditions on that instance only. A domain that cannot be enumerated gets
`Unknown`. That these conditions are sufficient for a 2-safety
non-interference theorem for a given lowering is a **hypothesis** and is not
proven here.

## Headers

| Header | Contents |
|---|---|
| `IterationDomain.h` | `IterationDomain` (rank, contains, enumerable, forEach); `BoxDomain` |
| `FunctionalDependency.h` | `Location`, `AccessRole`, `FunctionalDependency`, `AffineDependency`, `FunctionDependency`; target classes and the three checks; footprints and overlap |
| `SiteContract.h` | `cfp::SiteContract`, the pure virtual base contract of one site |

## Mapping from gemm-opt-mlir

From `gemm-opt-mlir/include/GeneralizedGemm/ComputationModel.h` (commit `ff52767`),
whose replay is `C[h(e)] := C[h(e)] (+) (A[f(e)] (*) B[g(e)])`:

| gemm-opt-mlir | cfp |
|---|---|
| `SiteContract` (site, location, effect, reduction op and flags, operand order) | `cfp::SiteContract::dependencies()`: `h` → `StateTarget`, `h'` → `StateSource`, `f`, `g` → `Read`. The operation itself is not part of the CFP contract. |
| `SeparationUse` | `cfp::SeparationUse`: the root-separation facts that make `(root, index)` equality sound |
| `ResidualEffect` | `cfp::ResidualEffect`: effects outside the site's dependencies; a partition says nothing of them |
| `MemoryDependentStop` | `cfp::MemoryDependentStop`: runs that stop are outside the claim |
| `gemm.dynamic_bounds.in_bounds` (`GemmOpt/DynamicBounds.h`) | `verifyInBoundsObligation()` |

## Build, test, consume

```
cmake -G Ninja -S . -B build && ninja -C build && ctest --test-dir build
```

```cmake
find_package(CFPCore REQUIRED)   # -DCFPCore_DIR=<cfp-opt>/build, or an install prefix
target_link_libraries(<target> PUBLIC cfp::core)
```
