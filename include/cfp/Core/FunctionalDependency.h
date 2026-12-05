//===- cfp/Core/FunctionalDependency.h - Points to locations, and partitions -===//
//
// Counterfactual Partitioning is stated here in one notion only: a functional
// dependency, a function from the iteration points of a domain to locations of
// memory or state,
//
//   d : Point -> Location (partial: a point may have no location under d)
//
// A site has one dependency per access: the location it updates (its state
// target), the location whose old value that update consumes (its state source),
// and the locations it reads or writes otherwise. No algebra of the update is
// assumed: no associativity, commutativity, identity or monoid. The partition
// conditions below need none, because they never split the points that update
// one location across processing units, so no partial results of one location
// are ever merged.
//
// For a state dependency t and an assignment u : Point -> Unit,
//
//   Target class.  p ~ q  iff  t(p) = t(q)        (an equivalence on the points
//                                                   that have a target)
//   Co-location.   t(p) = t(q)  =>  u(p) = u(q)   (every class on one unit)
//   Disjointness.  u != v  =>  T(u) and T(v) are disjoint, with
//                  T(u) = { t(p) : u(p) = u }      (no target owned twice)
//
// On the points that have a target the two are equivalent (DERIVED: if every
// class lies in one unit, a location in T(u) and T(v) would be the target of a
// class in two units; conversely, t(p) = t(q) with u(p) != u(q) puts that
// location in both T(u(p)) and T(u(q))). Both are checked, independently, as a
// cross-check of each other.
//
//   Footprint isolation. A location that a unit writes (a state target or a
//                  write) is not read or written by another unit.
//
// Reads that two units share are allowed: that is the halo of a stencil, and
// footprintOf() / overlap() report it. The checks are made by enumerating a
// domain, so they are about that instance only; a domain that cannot be
// enumerated gets CheckStatus::Unknown, never Holds.
//
// Status of the claims in this header. The checks decide exactly the conditions
// written above, on the enumerated instance. That these conditions are what a
// 2-safety non-interference argument for a given lowering needs is the intent of
// the design, and is NOT proven here (HYPOTHESIS until a proof is written).
//
//===----------------------------------------------------------------------===//
#ifndef CFP_CORE_FUNCTIONALDEPENDENCY_H
#define CFP_CORE_FUNCTIONALDEPENDENCY_H

#include "cfp/Core/IterationDomain.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <tuple>
#include <utility>
#include <vector>

namespace cfp {

/// A memory root (an array, a buffer) or a state object, by id. That two
/// different ids never name overlapping storage is a separation fact; see
/// SeparationUse in cfp/Core/SiteContract.h.
using RootId = unsigned;

/// One cell: a root and a subscript in it.
struct Location {
  RootId root = 0;
  std::vector<Coordinate> index;

  friend bool operator==(const Location &a, const Location &b) {
    return a.root == b.root && a.index == b.index;
  }
  friend bool operator!=(const Location &a, const Location &b) { return !(a == b); }
  friend bool operator<(const Location &a, const Location &b) {
    return std::tie(a.root, a.index) < std::tie(b.root, b.index);
  }
};

/// What a site does with the location a dependency names.
enum class AccessRole {
  StateTarget, // The location the site's update writes: what defines the classes.
  StateSource, // The location whose old value the update consumes (C[h'] in C[h] := C[h'] ...).
  Read,        // Any other read.
  Write,       // Any other write.
};

inline bool writes(AccessRole role) {
  return role == AccessRole::StateTarget || role == AccessRole::Write;
}

class FunctionalDependency {
public:
  virtual ~FunctionalDependency() = default;

  virtual AccessRole role() const = 0;
  virtual RootId root() const = 0;
  /// The location `point` depends on under this dependency, or nothing when the
  /// point has none (for instance, a guarded access whose guard is false there).
  /// The result's root is root().
  virtual std::optional<Location> apply(const Point &point) const = 0;

protected:
  FunctionalDependency() = default;
  FunctionalDependency(const FunctionalDependency &) = default;
  FunctionalDependency &operator=(const FunctionalDependency &) = default;
};

/// index = matrix * point + offset, one row per subscript. A stencil's halo is a
/// set of these with equal matrices and different offsets.
class AffineDependency final : public FunctionalDependency {
public:
  AffineDependency(AccessRole role, RootId root, std::vector<std::vector<Coordinate>> matrix,
                   std::vector<Coordinate> offset)
      : accessRole(role), rootId(root), rows(std::move(matrix)), constant(std::move(offset)) {}

  AccessRole role() const override { return accessRole; }
  RootId root() const override { return rootId; }

  /// Nothing when a row's width or the offset's length does not fit the point.
  std::optional<Location> apply(const Point &point) const override {
    if (constant.size() != rows.size())
      return std::nullopt;
    Location out{rootId, constant};
    for (std::size_t r = 0; r < rows.size(); ++r) {
      if (rows[r].size() != point.size())
        return std::nullopt;
      for (std::size_t c = 0; c < point.size(); ++c)
        out.index[r] += rows[r][c] * point[c];
    }
    return out;
  }

private:
  AccessRole accessRole;
  RootId rootId;
  std::vector<std::vector<Coordinate>> rows;
  std::vector<Coordinate> constant;
};

/// A dependency given by a function of the point, for anything not affine
/// (indirect, data-dependent with a known table, clamped boundaries, ...).
class FunctionDependency final : public FunctionalDependency {
public:
  using Index = std::function<std::optional<std::vector<Coordinate>>(const Point &)>;
  FunctionDependency(AccessRole role, RootId root, Index index)
      : accessRole(role), rootId(root), fn(std::move(index)) {}

  AccessRole role() const override { return accessRole; }
  RootId root() const override { return rootId; }
  std::optional<Location> apply(const Point &point) const override {
    if (!fn)
      return std::nullopt;
    std::optional<std::vector<Coordinate>> index = fn(point);
    if (!index)
      return std::nullopt;
    return Location{rootId, std::move(*index)};
  }

private:
  AccessRole accessRole;
  RootId rootId;
  Index fn;
};

//===----------------------------------------------------------------------===//
// Target classes and partitions
//===----------------------------------------------------------------------===//

using UnitId = unsigned;
using Assignment = std::function<UnitId(const Point &)>;

/// The classes of `state` over `domain`: each target location with the points
/// that update it. Points without a target are in no class. Empty when the
/// domain is not enumerable.
inline std::map<Location, std::vector<Point>>
targetClasses(const IterationDomain &domain, const FunctionalDependency &state) {
  std::map<Location, std::vector<Point>> classes;
  domain.forEach([&](const Point &p) {
    if (std::optional<Location> target = state.apply(p))
      classes[*target].push_back(p);
  });
  return classes;
}

enum class CheckStatus { Holds, Violated, Unknown };

/// The result of one check. For Violated, a witness: two points on two units
/// and the location they conflict on. For Unknown, `reason` says why.
struct CheckResult {
  CheckStatus status = CheckStatus::Unknown;
  const char *reason = "";
  std::optional<Location> location;
  std::optional<Point> first, second;
  UnitId firstUnit = 0, secondUnit = 0;

  static CheckResult holds() { return {CheckStatus::Holds, "", {}, {}, {}, 0, 0}; }
  static CheckResult unknown(const char *why) { return {CheckStatus::Unknown, why, {}, {}, {}, 0, 0}; }
  static CheckResult violated(const char *why, Location at, Point p, UnitId up, Point q,
                              UnitId uq) {
    return {CheckStatus::Violated, why, std::move(at), std::move(p), std::move(q), up, uq};
  }
};

/// Co-location: every two points with one target are on one unit.
inline CheckResult checkCoLocation(const IterationDomain &domain,
                                   const FunctionalDependency &state, const Assignment &unit) {
  if (!domain.enumerable())
    return CheckResult::unknown("the domain cannot be enumerated");
  if (state.role() != AccessRole::StateTarget)
    return CheckResult::unknown("the dependency is not a state target");
  std::map<Location, std::pair<Point, UnitId>> owner;
  std::optional<CheckResult> bad;
  domain.forEach([&](const Point &p) {
    if (bad)
      return;
    std::optional<Location> target = state.apply(p);
    if (!target)
      return;
    UnitId u = unit(p);
    auto [it, fresh] = owner.emplace(*target, std::make_pair(p, u));
    if (!fresh && it->second.second != u)
      bad = CheckResult::violated("two points with one target are on two units", *target,
                                  it->second.first, it->second.second, p, u);
  });
  return bad ? *bad : CheckResult::holds();
}

/// Disjointness: no target location is in the target sets of two units.
inline CheckResult checkDisjointTargets(const IterationDomain &domain,
                                        const FunctionalDependency &state,
                                        const Assignment &unit) {
  if (!domain.enumerable())
    return CheckResult::unknown("the domain cannot be enumerated");
  if (state.role() != AccessRole::StateTarget)
    return CheckResult::unknown("the dependency is not a state target");
  // Per unit, its target set, each target with the first point that reached it.
  std::map<UnitId, std::map<Location, Point>> owned;
  domain.forEach([&](const Point &p) {
    if (std::optional<Location> target = state.apply(p))
      owned[unit(p)].emplace(*target, p);
  });
  for (auto a = owned.begin(); a != owned.end(); ++a)
    for (auto b = std::next(a); b != owned.end(); ++b)
      for (const auto &[location, point] : a->second) {
        auto shared = b->second.find(location);
        if (shared != b->second.end())
          return CheckResult::violated("two units own one target", location, point, a->first,
                                       shared->second, b->first);
      }
  return CheckResult::holds();
}

/// The locations one unit reads and writes, over all the given dependencies.
struct Footprint {
  std::set<Location> reads, writes;
};

inline std::map<UnitId, Footprint>
footprints(const IterationDomain &domain,
           const std::vector<const FunctionalDependency *> &dependencies, const Assignment &unit) {
  std::map<UnitId, Footprint> out;
  domain.forEach([&](const Point &p) {
    Footprint &f = out[unit(p)];
    for (const FunctionalDependency *d : dependencies) {
      if (!d)
        continue;
      if (std::optional<Location> at = d->apply(p))
        (writes(d->role()) ? f.writes : f.reads).insert(*at);
    }
  });
  return out;
}

/// Locations both footprints read: the halo shared between two units.
inline std::set<Location> overlap(const Footprint &a, const Footprint &b) {
  std::set<Location> out;
  for (const Location &l : a.reads)
    if (b.reads.count(l))
      out.insert(l);
  return out;
}

/// Footprint isolation: a location one unit writes is neither read nor written
/// by another. Shared reads (halos) are allowed.
inline CheckResult
checkFootprintIsolation(const IterationDomain &domain,
                        const std::vector<const FunctionalDependency *> &dependencies,
                        const Assignment &unit) {
  if (!domain.enumerable())
    return CheckResult::unknown("the domain cannot be enumerated");
  // Every location with the first (point, unit) that writes it and that accesses it.
  struct Seen {
    std::optional<std::pair<Point, UnitId>> writer;
    std::map<UnitId, Point> accessors;
  };
  std::map<Location, Seen> seen;
  domain.forEach([&](const Point &p) {
    UnitId u = unit(p);
    for (const FunctionalDependency *d : dependencies) {
      if (!d)
        continue;
      std::optional<Location> at = d->apply(p);
      if (!at)
        continue;
      Seen &s = seen[*at];
      s.accessors.emplace(u, p);
      if (writes(d->role()) && !s.writer)
        s.writer = std::make_pair(p, u);
    }
  });
  for (const auto &[location, s] : seen) {
    if (!s.writer)
      continue;
    for (const auto &[u, p] : s.accessors)
      if (u != s.writer->second)
        return CheckResult::violated("a location one unit writes is accessed by another",
                                     location, s.writer->first, s.writer->second, p, u);
  }
  return CheckResult::holds();
}

} // namespace cfp

#endif // CFP_CORE_FUNCTIONALDEPENDENCY_H
