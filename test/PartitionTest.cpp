// The partition checks on small enumerated instances, with known answers.
#include "cfp/Core/FunctionalDependency.h"
#include "cfp/Core/IterationDomain.h"

#include <cstdio>

using namespace cfp;

static int failures = 0;
#define EXPECT(cond)                                                                    \
  do {                                                                                  \
    if (!(cond)) {                                                                      \
      std::fprintf(stderr, "%s:%d: EXPECT(%s) failed\n", __FILE__, __LINE__, #cond);    \
      ++failures;                                                                       \
    }                                                                                   \
  } while (0)

namespace {

enum : RootId { C = 0, A = 1, B = 2, In = 3, Out = 4 };

class UnboundedDomain final : public IterationDomain {
public:
  std::size_t rank() const override { return 1; }
  bool contains(const Point &p) const override { return p.size() == 1; }
  bool enumerable() const override { return false; }
  void forEach(const std::function<void(const Point &)> &) const override {}
};

void boxDomain() {
  BoxDomain box({0, 1}, {2, 4});
  std::size_t n = 0;
  box.forEach([&](const Point &) { ++n; });
  EXPECT(n == 2 * 3);
  EXPECT(box.contains({1, 3}));
  EXPECT(!box.contains({2, 3}));
  EXPECT(!box.contains({1}));

  std::size_t empty = 0;
  BoxDomain({0, 0}, {3, 0}).forEach([&](const Point &) { ++empty; });
  EXPECT(empty == 0);

  std::size_t scalar = 0;
  BoxDomain({}, {}).forEach([&](const Point &) { ++scalar; });
  EXPECT(scalar == 1);
}

// GEMM over (i, j, k): C[i][j] := C[i][j] + A[i][k] * B[k][j].
void gemm() {
  BoxDomain domain({0, 0, 0}, {4, 3, 5});
  AffineDependency c(AccessRole::StateTarget, C, {{1, 0, 0}, {0, 1, 0}}, {0, 0});
  AffineDependency cOld(AccessRole::StateSource, C, {{1, 0, 0}, {0, 1, 0}}, {0, 0});
  AffineDependency a(AccessRole::Read, A, {{1, 0, 0}, {0, 0, 1}}, {0, 0});
  AffineDependency b(AccessRole::Read, B, {{0, 0, 1}, {0, 1, 0}}, {0, 0});
  std::vector<const FunctionalDependency *> all{&c, &cOld, &a, &b};

  EXPECT(targetClasses(domain, c).size() == 4 * 3);

  // By output cell (any function of i, j): every class whole.
  Assignment byRow = [](const Point &p) { return static_cast<UnitId>(p[0] % 2); };
  EXPECT(checkCoLocation(domain, c, byRow).status == CheckStatus::Holds);
  EXPECT(checkDisjointTargets(domain, c, byRow).status == CheckStatus::Holds);
  EXPECT(checkFootprintIsolation(domain, all, byRow).status == CheckStatus::Holds);
  // Rows split: both units read all of B.
  auto fp = footprints(domain, all, byRow);
  EXPECT(fp.size() == 2);
  EXPECT(overlap(fp[0], fp[1]).size() == 5 * 3);

  // By k: one cell's updates on several units. All three checks see it.
  Assignment byK = [](const Point &p) { return static_cast<UnitId>(p[2]); };
  CheckResult split = checkCoLocation(domain, c, byK);
  EXPECT(split.status == CheckStatus::Violated);
  EXPECT(split.location && split.location->root == C);
  EXPECT(split.firstUnit != split.secondUnit);
  EXPECT(checkDisjointTargets(domain, c, byK).status == CheckStatus::Violated);
  EXPECT(checkFootprintIsolation(domain, all, byK).status == CheckStatus::Violated);

  // A read dependency is not a state target.
  EXPECT(checkCoLocation(domain, a, byRow).status == CheckStatus::Unknown);
}

// 1-D three-point stencil Out[i] := op(In[i-1], In[i], In[i+1]) over 1 <= i < 9.
// No algebra of op is used.
void stencil() {
  BoxDomain domain({1}, {9});
  AffineDependency out(AccessRole::StateTarget, Out, {{1}}, {0});
  AffineDependency left(AccessRole::Read, In, {{1}}, {-1});
  AffineDependency mid(AccessRole::Read, In, {{1}}, {0});
  AffineDependency right(AccessRole::Read, In, {{1}}, {1});
  std::vector<const FunctionalDependency *> all{&out, &left, &mid, &right};

  Assignment blocks = [](const Point &p) { return static_cast<UnitId>(p[0] < 5 ? 0 : 1); };
  EXPECT(checkCoLocation(domain, out, blocks).status == CheckStatus::Holds);
  EXPECT(checkFootprintIsolation(domain, all, blocks).status == CheckStatus::Holds);
  // Unit 0 reads In[0..5], unit 1 In[4..9]: the halo is In[4], In[5].
  auto fp = footprints(domain, all, blocks);
  std::set<Location> halo = overlap(fp[0], fp[1]);
  EXPECT(halo.size() == 2);
  EXPECT(halo.count(Location{In, {4}}) && halo.count(Location{In, {5}}));

  // In place (Out = In): unit 1 reads In[4], which unit 0 writes.
  AffineDependency inPlace(AccessRole::StateTarget, In, {{1}}, {0});
  std::vector<const FunctionalDependency *> aliased{&inPlace, &left, &mid, &right};
  EXPECT(checkFootprintIsolation(domain, aliased, blocks).status == CheckStatus::Violated);
}

// A data-dependent target (a histogram): bins[key[p]] with a fixed key table.
void indirect() {
  BoxDomain domain({0}, {6});
  const int key[6] = {2, 0, 2, 1, 0, 2};
  FunctionDependency bin(AccessRole::StateTarget, Out,
                         [&](const Point &p) -> std::optional<std::vector<Coordinate>> {
                           return std::vector<Coordinate>{key[p[0]]};
                         });
  EXPECT(targetClasses(domain, bin).size() == 3);
  Assignment byBin = [&](const Point &p) { return static_cast<UnitId>(key[p[0]]); };
  Assignment byPoint = [](const Point &p) { return static_cast<UnitId>(p[0] % 2); };
  EXPECT(checkCoLocation(domain, bin, byBin).status == CheckStatus::Holds);
  EXPECT(checkCoLocation(domain, bin, byPoint).status == CheckStatus::Violated);

  // Points without a target are in no class.
  FunctionDependency guarded(AccessRole::StateTarget, Out,
                             [](const Point &p) -> std::optional<std::vector<Coordinate>> {
                               if (p[0] % 2)
                                 return std::nullopt;
                               return std::vector<Coordinate>{0};
                             });
  EXPECT(targetClasses(domain, guarded).size() == 1);
  EXPECT(targetClasses(domain, guarded).begin()->second.size() == 3);
}

void unknownWhenNotEnumerable() {
  UnboundedDomain domain;
  AffineDependency c(AccessRole::StateTarget, C, {{1}}, {0});
  Assignment any = [](const Point &) { return UnitId(0); };
  EXPECT(checkCoLocation(domain, c, any).status == CheckStatus::Unknown);
  EXPECT(checkDisjointTargets(domain, c, any).status == CheckStatus::Unknown);
  EXPECT(checkFootprintIsolation(domain, {&c}, any).status == CheckStatus::Unknown);
}

} // namespace

int main() {
  boxDomain();
  gemm();
  stencil();
  indirect();
  unknownWhenNotEnumerable();
  if (failures)
    std::fprintf(stderr, "%d failure(s)\n", failures);
  else
    std::printf("all partition checks passed\n");
  return failures ? 1 : 0;
}
