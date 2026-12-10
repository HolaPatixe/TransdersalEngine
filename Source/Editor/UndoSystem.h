#pragma once

#include "../Assets/Material.h"
#include "../Gameplay/Scene.h"
#include <string>
#include <vector>

namespace Transdersal::EditorUI {
enum class UndoKind : std::uint8_t { Scene, Material };

struct SceneUndoEntry {
    UndoKind kind = UndoKind::Scene;
    std::string description;
    Gameplay::Scene beforeScene;
    Gameplay::Scene afterScene;
    EntityId beforeSelected = 0;
    EntityId afterSelected = 0;
    MaterialData beforeMaterial;
    MaterialData afterMaterial;
    std::string materialDocumentKey;
};

class CommandHistory {
public:
    static constexpr std::size_t kMaxUndoSteps = 64;

    void Clear();
    void ClearSceneHistory();
    void BeginTransaction(std::string description, const Gameplay::Scene& scene, EntityId selected);
    bool HasActiveTransaction() const noexcept { return inTransaction_; }
    void CancelTransaction();
    bool CommitTransaction(const Gameplay::Scene& scene, EntityId selected);

    void RecordChange(std::string description, const Gameplay::Scene& before, EntityId beforeSelected,
        const Gameplay::Scene& after, EntityId afterSelected);
    void RecordMaterialChange(std::string description, const MaterialData& before, const MaterialData& after);
    void SetMaterialDocumentKey(std::string key) { currentMaterialDocumentKey_ = std::move(key); }
    void ForgetMaterialDocument(const std::string& materialDocumentKey);

    bool CanUndo(const std::string& materialDocumentKey = {}) const noexcept;
    bool CanRedo(const std::string& materialDocumentKey = {}) const noexcept;
    std::string UndoDescription(const std::string& materialDocumentKey = {}) const;
    std::string RedoDescription(const std::string& materialDocumentKey = {}) const;

    bool Undo(Gameplay::Scene& scene, EntityId& selected);
    bool Redo(Gameplay::Scene& scene, EntityId& selected);
    bool UndoAny(Gameplay::Scene& scene, EntityId& selected, MaterialData& material, UndoKind& outKind,
        const std::string& materialDocumentKey = {});
    bool RedoAny(Gameplay::Scene& scene, EntityId& selected, MaterialData& material, UndoKind& outKind,
        const std::string& materialDocumentKey = {});

private:
    std::vector<SceneUndoEntry> undoStack_;
    std::vector<SceneUndoEntry> redoStack_;
    bool inTransaction_ = false;
    std::string pendingDescription_;
    Gameplay::Scene pendingBefore_;
    EntityId pendingBeforeSelected_ = 0;
    std::string currentMaterialDocumentKey_;
};
}
