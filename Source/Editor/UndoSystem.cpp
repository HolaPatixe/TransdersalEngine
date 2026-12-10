#include "UndoSystem.h"

#include <algorithm>
#include <cstddef>
#include <iterator>

namespace Transdersal::EditorUI {
void CommandHistory::Clear() {
    undoStack_.clear();
    redoStack_.clear();
    inTransaction_ = false;
    currentMaterialDocumentKey_.clear();
}

void CommandHistory::ClearSceneHistory() {
    const auto isSceneEntry = [](const SceneUndoEntry& item) { return item.kind == UndoKind::Scene; };
    undoStack_.erase(std::remove_if(undoStack_.begin(), undoStack_.end(), isSceneEntry), undoStack_.end());
    redoStack_.erase(std::remove_if(redoStack_.begin(), redoStack_.end(), isSceneEntry), redoStack_.end());
    inTransaction_ = false;
    pendingDescription_.clear();
}

void CommandHistory::BeginTransaction(std::string description, const Gameplay::Scene& scene, EntityId selected) {
    pendingDescription_ = std::move(description);
    pendingBefore_ = scene;
    pendingBeforeSelected_ = selected;
    inTransaction_ = true;
}

void CommandHistory::CancelTransaction() {
    inTransaction_ = false;
    pendingDescription_.clear();
}

bool CommandHistory::CommitTransaction(const Gameplay::Scene& scene, EntityId selected) {
    if (!inTransaction_) return false;
    inTransaction_ = false;
    RecordChange(std::move(pendingDescription_), pendingBefore_, pendingBeforeSelected_, scene, selected);
    pendingDescription_.clear();
    return true;
}

void CommandHistory::RecordChange(std::string description, const Gameplay::Scene& before, EntityId beforeSelected,
    const Gameplay::Scene& after, EntityId afterSelected) {
    if (undoStack_.size() >= kMaxUndoSteps) {
        undoStack_.erase(undoStack_.begin());
    }
    SceneUndoEntry entry;
    entry.kind = UndoKind::Scene;
    entry.description = std::move(description);
    entry.beforeScene = before;
    entry.afterScene = after;
    entry.beforeSelected = beforeSelected;
    entry.afterSelected = afterSelected;
    undoStack_.push_back(std::move(entry));
    redoStack_.clear();
}

void CommandHistory::RecordMaterialChange(std::string description, const MaterialData& before, const MaterialData& after) {
    if (undoStack_.size() >= kMaxUndoSteps) {
        undoStack_.erase(undoStack_.begin());
    }
    SceneUndoEntry entry;
    entry.kind = UndoKind::Material;
    entry.description = std::move(description);
    entry.beforeMaterial = before;
    entry.afterMaterial = after;
    entry.materialDocumentKey = currentMaterialDocumentKey_;
    undoStack_.push_back(std::move(entry));
    redoStack_.clear();
}

void CommandHistory::ForgetMaterialDocument(const std::string& materialDocumentKey) {
    const auto belongsToDocument = [&](const SceneUndoEntry& item) {
        return item.kind == UndoKind::Material && item.materialDocumentKey == materialDocumentKey;
    };
    undoStack_.erase(std::remove_if(undoStack_.begin(), undoStack_.end(), belongsToDocument), undoStack_.end());
    redoStack_.erase(std::remove_if(redoStack_.begin(), redoStack_.end(), belongsToDocument), redoStack_.end());
    if (currentMaterialDocumentKey_ == materialDocumentKey) currentMaterialDocumentKey_.clear();
}

bool CommandHistory::CanUndo(const std::string& materialDocumentKey) const noexcept {
    return std::any_of(undoStack_.begin(), undoStack_.end(), [&](const SceneUndoEntry& item) {
        return item.kind == UndoKind::Scene || item.materialDocumentKey == materialDocumentKey;
    });
}

bool CommandHistory::CanRedo(const std::string& materialDocumentKey) const noexcept {
    return std::any_of(redoStack_.begin(), redoStack_.end(), [&](const SceneUndoEntry& item) {
        return item.kind == UndoKind::Scene || item.materialDocumentKey == materialDocumentKey;
    });
}

std::string CommandHistory::UndoDescription(const std::string& materialDocumentKey) const {
    const auto found = std::find_if(undoStack_.rbegin(), undoStack_.rend(), [&](const SceneUndoEntry& item) {
        return item.kind == UndoKind::Scene || item.materialDocumentKey == materialDocumentKey;
    });
    return found == undoStack_.rend() ? std::string{} : found->description;
}

std::string CommandHistory::RedoDescription(const std::string& materialDocumentKey) const {
    const auto found = std::find_if(redoStack_.rbegin(), redoStack_.rend(), [&](const SceneUndoEntry& item) {
        return item.kind == UndoKind::Scene || item.materialDocumentKey == materialDocumentKey;
    });
    return found == redoStack_.rend() ? std::string{} : found->description;
}

bool CommandHistory::Undo(Gameplay::Scene& scene, EntityId& selected) {
    MaterialData unusedMat;
    UndoKind kind = UndoKind::Scene;
    return UndoAny(scene, selected, unusedMat, kind);
}

bool CommandHistory::Redo(Gameplay::Scene& scene, EntityId& selected) {
    MaterialData unusedMat;
    UndoKind kind = UndoKind::Scene;
    return RedoAny(scene, selected, unusedMat, kind);
}

bool CommandHistory::UndoAny(Gameplay::Scene& scene, EntityId& selected, MaterialData& material, UndoKind& outKind,
    const std::string& materialDocumentKey) {
    auto eligible = [&](const SceneUndoEntry& item) {
        return item.kind == UndoKind::Scene || item.materialDocumentKey == materialDocumentKey;
    };
    auto found = std::find_if(undoStack_.rbegin(), undoStack_.rend(), eligible);
    if (found == undoStack_.rend()) return false;
    const auto index = static_cast<std::size_t>(std::distance(found, undoStack_.rend()) - 1);
    SceneUndoEntry entry = std::move(undoStack_[index]);
    undoStack_.erase(undoStack_.begin() + static_cast<std::ptrdiff_t>(index));
    outKind = entry.kind;
    if (entry.kind == UndoKind::Scene) {
        scene = entry.beforeScene;
        selected = entry.beforeSelected;
    } else {
        material = entry.beforeMaterial;
    }
    redoStack_.push_back(std::move(entry));
    return true;
}

bool CommandHistory::RedoAny(Gameplay::Scene& scene, EntityId& selected, MaterialData& material, UndoKind& outKind,
    const std::string& materialDocumentKey) {
    auto eligible = [&](const SceneUndoEntry& item) {
        return item.kind == UndoKind::Scene || item.materialDocumentKey == materialDocumentKey;
    };
    auto found = std::find_if(redoStack_.rbegin(), redoStack_.rend(), eligible);
    if (found == redoStack_.rend()) return false;
    const auto index = static_cast<std::size_t>(std::distance(found, redoStack_.rend()) - 1);
    SceneUndoEntry entry = std::move(redoStack_[index]);
    redoStack_.erase(redoStack_.begin() + static_cast<std::ptrdiff_t>(index));
    outKind = entry.kind;
    if (entry.kind == UndoKind::Scene) {
        scene = entry.afterScene;
        selected = entry.afterSelected;
    } else {
        material = entry.afterMaterial;
    }
    undoStack_.push_back(std::move(entry));
    return true;
}
}
