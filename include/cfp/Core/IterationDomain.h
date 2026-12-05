//===- cfp/Core/IterationDomain.h - The points a computation runs over ----===//
//
// An iteration domain is a set of integer points. Nothing here classifies the
// dimensions of a point (no "parallel" or "reduction" axes), and nothing says in
// which order the points run: what a point reads and writes, and so which points
// must stay together, is stated only by functional dependencies
// (cfp/Core/FunctionalDependency.h).
//
// The partitioning checks of this library work by enumeration, so they apply to a
// domain whose points can be listed. A domain that cannot (a symbolic one, whose
// extents are parameters) still answers contains(); a check over it is not made
// here, and its result is UNKNOWN rather than "holds".
//
//===----------------------------------------------------------------------===//
#ifndef CFP_CORE_ITERATIONDOMAIN_H
#define CFP_CORE_ITERATIONDOMAIN_H

#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

namespace cfp {

using Coordinate = std::int64_t;

/// One iteration point: a coordinate per dimension of its domain.
using Point = std::vector<Coordinate>;

class IterationDomain {
public:
  virtual ~IterationDomain() = default;

  /// Number of coordinates of every point of the domain.
  virtual std::size_t rank() const = 0;

  /// Whether `point` is in the domain. A point of another rank is not.
  virtual bool contains(const Point &point) const = 0;

  /// Whether forEach() lists every point of the domain, each once.
  virtual bool enumerable() const = 0;

  /// Calls `visit` once per point. Only meaningful when enumerable(); a domain
  /// that is not calls nothing. The order is the domain's own and implies no
  /// execution order.
  virtual void forEach(const std::function<void(const Point &)> &visit) const = 0;

protected:
  IterationDomain() = default;
  IterationDomain(const IterationDomain &) = default;
  IterationDomain &operator=(const IterationDomain &) = default;
};

/// The half-open box lower[d] <= p[d] < upper[d]. Empty in any dimension where
/// upper[d] <= lower[d]; of rank 0, the single empty point.
class BoxDomain final : public IterationDomain {
public:
  BoxDomain(std::vector<Coordinate> lower, std::vector<Coordinate> upper)
      : lo(std::move(lower)), hi(std::move(upper)) {}

  std::size_t rank() const override { return lo.size(); }
  bool enumerable() const override { return lo.size() == hi.size(); }

  bool contains(const Point &point) const override {
    if (!enumerable() || point.size() != lo.size())
      return false;
    for (std::size_t d = 0; d < lo.size(); ++d)
      if (point[d] < lo[d] || point[d] >= hi[d])
        return false;
    return true;
  }

  void forEach(const std::function<void(const Point &)> &visit) const override {
    if (!enumerable())
      return;
    for (std::size_t d = 0; d < lo.size(); ++d)
      if (hi[d] <= lo[d])
        return;
    Point p = lo;
    while (true) {
      visit(p);
      std::size_t d = p.size();
      while (d > 0) {
        --d;
        if (++p[d] < hi[d])
          break;
        p[d] = lo[d];
        if (d == 0)
          return;
      }
      if (p.empty())
        return;
    }
  }

  const std::vector<Coordinate> &lower() const { return lo; }
  const std::vector<Coordinate> &upper() const { return hi; }

private:
  std::vector<Coordinate> lo, hi;
};

} // namespace cfp

#endif // CFP_CORE_ITERATIONDOMAIN_H
