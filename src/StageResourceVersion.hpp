#pragma once
#include <cstdint>
#include <string>

namespace GakuStage {

// Only the runtime thread touches Octo. Never keep a managed database pointer
// between ticks: the game can replace it when applying a resource update.
struct StageResourceVersion {
    uint64_t nextRead = 0;
    int32_t database = 0;
    int32_t revision = 0;

    template<class Bridge>
    void Tick(Bridge& il, uint64_t now) {
        if (now < nextRead) return;
        nextRead = now + 2000;
        database = revision = 0;
        auto* manager = il.FindClass("Octo", "OctoManager");
        if (!manager || !il.ReadBool(il.classGetMethod(manager, "get_IsSetupped", 0), nullptr)) return;
        auto* db = il.Invoke(il.classGetMethod(manager, "get_Database", 0), nullptr);
        if (!db || !il.objectGetClass) return;
        auto* type = il.objectGetClass(db);
        if (!type) return;
        database = il.template ReadValue<int32_t>(il.classGetMethod(type, "get_Version", 0), db);
        revision = il.template ReadValue<int32_t>(il.classGetMethod(manager, "get_DbRevision", 0), nullptr);
        if (database > 0 && revision > 0) nextRead = now + 5000;
    }

    std::string Json() const {
        if (database <= 0 || revision <= 0) return "null";
        return R"({"database":)" + std::to_string(database) +
            R"(,"revision":)" + std::to_string(revision) + "}";
    }
};
} // namespace GakuStage
