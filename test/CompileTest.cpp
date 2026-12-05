// Compile-time checks of the CFPCore interface: each header stands alone, the
// bases are abstract and polymorphic, and a minimal implementation is concrete.
#include "cfp/Core/IterationDomain.h"
#include "cfp/Core/FunctionalDependency.h"
#include "cfp/Core/SiteContract.h"

#include <type_traits>

namespace {

class MinimalContract final : public cfp::SiteContract {
public:
  unsigned siteId() const override { return 0; }
  std::vector<cfp::DependencyEdge> dependencies() const override { return {}; }
  std::vector<cfp::SeparationUse> separationUses() const override { return {}; }
  std::vector<cfp::ResidualEffect> residualEffects() const override { return {}; }
  std::vector<cfp::MemoryDependentStop> memoryDependentStops() const override { return {}; }
  cfp::ObligationResult verifyInBoundsObligation() const override {
    return cfp::ObligationResult::unknown("nothing is claimed");
  }
};

} // namespace

// The interfaces.
static_assert(std::is_abstract_v<cfp::SiteContract>);
static_assert(std::is_abstract_v<cfp::FunctionalDependency>);
static_assert(std::is_abstract_v<cfp::IterationDomain>);
static_assert(std::has_virtual_destructor_v<cfp::SiteContract>);
static_assert(std::has_virtual_destructor_v<cfp::FunctionalDependency>);
static_assert(std::has_virtual_destructor_v<cfp::IterationDomain>);
// No slicing through a base: its copy and move are protected.
static_assert(!std::is_copy_constructible_v<cfp::SiteContract>);
static_assert(!std::is_copy_assignable_v<cfp::SiteContract>);

// The implementations.
static_assert(std::is_base_of_v<cfp::SiteContract, MinimalContract>);
static_assert(!std::is_abstract_v<MinimalContract>);
static_assert(std::is_copy_constructible_v<MinimalContract>);
static_assert(!std::is_abstract_v<cfp::BoxDomain>);
static_assert(!std::is_abstract_v<cfp::AffineDependency>);
static_assert(!std::is_abstract_v<cfp::FunctionDependency>);

// The data.
static_assert(std::is_aggregate_v<cfp::Location>);
static_assert(std::is_aggregate_v<cfp::SeparationUse>);
static_assert(std::is_aggregate_v<cfp::ResidualEffect>);
static_assert(std::is_aggregate_v<cfp::MemoryDependentStop>);
static_assert(std::is_aggregate_v<cfp::DependencyEdge>);

int main() {
  MinimalContract contract;
  const cfp::SiteContract &base = contract;
  return base.verifyInBoundsObligation().status == cfp::ObligationStatus::Unknown &&
                 base.stateTargets().empty() && base.evaluableDependencies().empty()
             ? 0
             : 1;
}
