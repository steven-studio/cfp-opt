//===- cfp/Core/SiteContract.h - What one site promises, in dependencies ---===//
//
// A site is one update in a program (for GEMM, C[h] := C[h'] + A[f] * B[g]). Its
// contract says, without any algebra of the update:
//
//   dependencies()             its functional dependencies, one per access, each
//                              with its role and root (cfp/Core/FunctionalDependency.h).
//                              The state-target dependency defines the classes a
//                              partition must keep whole.
//   separationUses()           every use of the fact that two roots do not overlap.
//                              Location equality is (root, index): it is only sound
//                              between roots that are separate, so each such use is
//                              listed, and whether it is an assumption or proven.
//   residualEffects()          memory effects of the program outside the site's
//                              dependencies. A partition of the site's points says
//                              nothing about them; nonempty means the site is not
//                              the whole program.
//   memoryDependentStops()     conditions, depending on memory, under which a run
//                              stops. Runs that stop are outside the claim.
//   verifyInBoundsObligation() whether every location the dependencies name is a
//                              cell of its root, so that a location is storage and
//                              not undefined behaviour.
//
// The base class owns no data and has no behaviour beyond these queries. It
// uses no RTTI and no exceptions, so it can be implemented in code built with
// -fno-rtti -fno-exceptions.
//
//===----------------------------------------------------------------------===//
#ifndef CFP_CORE_SITECONTRACT_H
#define CFP_CORE_SITECONTRACT_H

#include "cfp/Core/FunctionalDependency.h"
#include "cfp/Core/IterationDomain.h"

#include <string>
#include <tuple>
#include <utility>
#include <vector>

namespace cfp {

/// The evidence behind one obligation. Unknown is always a correct answer.
enum class ObligationStatus { Verified, Refuted, Unknown };

struct ObligationResult {
  ObligationStatus status = ObligationStatus::Unknown;
  std::string detail;

  static ObligationResult verified(std::string why) {
    return {ObligationStatus::Verified, std::move(why)};
  }
  static ObligationResult refuted(std::string why) {
    return {ObligationStatus::Refuted, std::move(why)};
  }
  static ObligationResult unknown(std::string why) {
    return {ObligationStatus::Unknown, std::move(why)};
  }
};

/// One access of a site: its role, its root, and, when the implementation can
/// evaluate it at a point, the dependency itself. `function` is null when the
/// dependency is only known symbolically; it is then not checked by enumeration.
/// It is not owned, and lives as long as the contract that returned it.
struct DependencyEdge {
  AccessRole role = AccessRole::Read;
  RootId root = 0;
  const FunctionalDependency *function = nullptr;
};

/// One use of the separation of two roots. `assumption` is true unless the
/// separation is proven (for instance, by fresh allocation); `basis` says what it
/// rests on, `name` the authorization it was given under, if any.
struct SeparationUse {
  RootId first = 0, second = 0;
  bool assumption = true;
  std::string basis, name;
};

enum class EffectKind { Read, Write };

/// A memory effect outside the site's dependencies. `programPoint` and
/// `opIndex` locate it in the implementation's program.
struct ResidualEffect {
  unsigned programPoint = 0, opIndex = 0;
  RootId root = 0;
  EffectKind kind = EffectKind::Read;
  bool valueReadsMemory = false; // A write whose value comes from memory.
  bool observesOutput = false;   // A read of a root the site writes.
};

enum class StopKind {
  UndefinedBehavior, // The program has no defined meaning there.
  Underspecified,    // More than one behaviour is allowed.
  ModelLimit,        // Defined, but outside what the model represents.
};

/// A memory-dependent condition under which a run stops.
struct MemoryDependentStop {
  StopKind kind = StopKind::UndefinedBehavior;
  std::string reason;

  friend bool operator<(const MemoryDependentStop &a, const MemoryDependentStop &b) {
    if (a.kind != b.kind)
      return static_cast<int>(a.kind) < static_cast<int>(b.kind);
    return a.reason < b.reason;
  }
  friend bool operator==(const MemoryDependentStop &a, const MemoryDependentStop &b) {
    return a.kind == b.kind && a.reason == b.reason;
  }
};

class SiteContract {
public:
  virtual ~SiteContract() = default;

  /// The implementation's id of the site.
  virtual unsigned siteId() const = 0;
  virtual std::vector<DependencyEdge> dependencies() const = 0;
  virtual std::vector<SeparationUse> separationUses() const = 0;
  virtual std::vector<ResidualEffect> residualEffects() const = 0;
  virtual std::vector<MemoryDependentStop> memoryDependentStops() const = 0;
  virtual ObligationResult verifyInBoundsObligation() const = 0;

  /// The state-target edges of dependencies(). A site with none updates no
  /// location (for instance, a scalar accumulator held in a register).
  std::vector<DependencyEdge> stateTargets() const {
    std::vector<DependencyEdge> out;
    for (const DependencyEdge &e : dependencies())
      if (e.role == AccessRole::StateTarget)
        out.push_back(e);
    return out;
  }

  /// The evaluable dependencies of dependencies(), for the footprint checks.
  std::vector<const FunctionalDependency *> evaluableDependencies() const {
    std::vector<const FunctionalDependency *> out;
    for (const DependencyEdge &e : dependencies())
      if (e.function)
        out.push_back(e.function);
    return out;
  }

protected:
  SiteContract() = default;
  SiteContract(const SiteContract &) = default;
  SiteContract(SiteContract &&) = default;
  SiteContract &operator=(const SiteContract &) = default;
  SiteContract &operator=(SiteContract &&) = default;
};

} // namespace cfp

#endif // CFP_CORE_SITECONTRACT_H
