#pragma once

// Drag and drop for elements: handlers that make an element a drag source or a drop target,
// and the dispatch that carries drag and file-drop events up the element tree. The drag
// itself (what's dragged, from where, over what) is DragDropState, in GUIStateManager.

#include <gui_core/gui_id.h>
#include <gui_core/input/gui_input_handler_func.h>
#include <gui_core/input/gui_input_state.h>
#include <gui_core/state/gui_drag_drop_state.h>

#include <any>
#include <functional>
#include <stdint.h>
#include <utility>

namespace tachyon
{
    class ElementStorage;
    class GUIStateManager;

    /// Drag source handler: a left press starts a drag of `payloadType`, with the value from
    /// `getPayloadValue` (else 0) and the payload from `getPayload` (else that value).
    EventHandler MakeDragSourceHandler(GUIStateManager& guiStateManager,
                                       uint32_t payloadType,
                                       std::function<uintptr_t()> getPayloadValue = nullptr,
                                       std::function<std::any()> getPayload = nullptr,
                                       DragVisualizer sourceVisualizer = {});

    /// Drop target handler for `acceptedPayloadType`; `onDrop` gets the payload value and the
    /// source ID. `canDrop` (optional) returning false makes the element a non-target for that
    /// payload.
    EventHandler MakeDropTargetHandler(uint32_t acceptedPayloadType,
                                       std::function<void(uintptr_t payloadValue, ID sourceID)> onDrop,
                                       std::function<bool(uintptr_t payloadValue)> canDrop = nullptr);

    /// Drag source handler for a typed payload: a left press starts a drag of `payloadType`
    /// carrying what `getPayload` gives, read by targets with InputState::DraggedAs<T>.
    /// `ghost` draws it by the pointer (GUIApplication::ImageDragGhost for a picture).
    template<class T>
    EventHandler MakeDragSourceHandler(GUIStateManager& guiStateManager, uint32_t payloadType,
                                       std::function<T()> getPayload, DragVisualizer ghost = {})
    {
        return MakeDragSourceHandler(guiStateManager, payloadType, nullptr,
                                     [get = std::move(getPayload)] { return std::any(get()); }, std::move(ghost));
    }

    /// Drop target handler for a typed payload: takes a drag of `acceptedPayloadType` whose
    /// payload is a T, when `canDrop` (optional) says so. `onDrop` gets the payload and the
    /// source's ID.
    template<class T>
    EventHandler MakeDropTargetHandler(uint32_t acceptedPayloadType,
                                       std::function<void(const T& payload, ID sourceID)> onDrop,
                                       std::function<bool(const T& payload)> canDrop = nullptr)
    {
        return [acceptedPayloadType, onDrop = std::move(onDrop), canDrop = std::move(canDrop)](ElementEvent&& event) -> bool
        {
            if (event.state.dragPayloadType != acceptedPayloadType)
                return false;
            const T* payload = event.state.DraggedAs<T>();
            if (!payload || (canDrop && !canDrop(*payload)))
                return false;
            switch (event.type)
            {
                case EventType::Drop:
                    if (onDrop) onDrop(*payload, event.state.dragSourceID);
                    return true;
                case EventType::DragEnter:
                case EventType::DragOver:
                case EventType::DragOut:
                    return true;
                default:
                    return false;
            }
        };
    }

    /// Offers an event to `targetID`'s handler, then to each of its parents in turn, until one
    /// returns true; that element's ID, or Invalid when none takes it or `targetID` isn't in
    /// `storage`. How drag events (DragEnter to Drop) and drops from other applications
    /// (FileDragOver, FileDrop) reach a drop target from the elements inside it.
    ID DispatchToElementChain(ElementStorage& storage, ID targetID, EventType type, const InputState& state);
}
