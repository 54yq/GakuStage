#pragma once
#include <cstddef>
#include <string_view>

namespace GakuStage {
// Animation rigs can contain several Move nodes. Accept exactly one matching
// pair, including inactive children, even during a costume transition.
template<class Named, class Parent>
void* UniqueActorMovementRoot(void* const* nodes, std::size_t count, Named named, Parent parent) {
    void* found = nullptr;
    for (std::size_t i = 0; i < count; ++i) {
        auto* node = nodes[i];
        if (!node || !named(node, L"Move")) continue;
        auto* owner = parent(node);
        if (!owner || !named(owner, L"Root_Body")) continue;
        if (found) return nullptr;
        found = node;
    }
    return found;
}
}
