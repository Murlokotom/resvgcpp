// Port of harfrust-0.16.1/src/plan.rs, the key matching.

#include "plan.hpp"

namespace harfrust {

namespace {

/// Port of `features_equivalent`.
bool features_equivalent(const std::vector<Feature>& a, const std::vector<Feature>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i].tag != b[i].tag || a[i].value != b[i].value) return false;
        // Rust compares only whether each end is global, not the exact range.
        const bool a_global = a[i].is_global();
        const bool b_global = b[i].is_global();
        if (a_global != b_global) return false;
    }
    return true;
}

} // namespace

bool ShapePlanKey::matches(const ShapePlan& plan) const {
    return script == plan.script && direction == plan.direction
           && language == plan.language
           && features_equivalent(features, plan.user_features);
}

} // namespace harfrust
