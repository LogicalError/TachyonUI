#include <gui_core/input/gui_drag_drop.h>

#include <gui_core/elements/gui_element_storage.h>
#include <gui_core/input/gui_gesture.h>
#include <gui_core/state/gui_state_manager.h>

namespace tachyon
{
    EventHandler MakeDragSourceHandler(GUIStateManager& guiStateManager,
                                       uint32_t payloadType,
                                       std::function<uintptr_t()> getPayloadValue,
                                       std::function<std::any()> getPayload,
                                       DragVisualizer sourceVisualizer)
    {
        return [&guiStateManager, payloadType, getPayloadValue, getPayload, sourceVisualizer = std::move(sourceVisualizer)](ElementEvent&& event)->bool
        {
            switch (event.type)
            {
                case EventType::MouseDown:
                    if (event.state.LeftPressed())
                    {
                        const uintptr_t payloadValue = getPayloadValue ? getPayloadValue() : 0;
                        std::any payload = getPayload ? getPayload() : std::any(payloadValue);
                        TakeFocus(guiStateManager, event.id);
                        guiStateManager.Drag().Begin(event.id, payloadType, payloadValue, event.state.screenPos, std::move(payload), sourceVisualizer);
                        return true;
                    }
                    break;

                case EventType::MouseMove:
                    if ((event.state.buttons & tachyon::MouseButtons::Left) != tachyon::MouseButtons::None)
                    {
                        guiStateManager.Drag().UpdateFromInput(event.state);
                        return guiStateManager.Drag().GetDraggedID() == event.id;
                    }
                    break;

                default:
                    break;
            }

            return false;
        };
    }

    EventHandler MakeDropTargetHandler(uint32_t acceptedPayloadType,
                                       std::function<void(uintptr_t payloadValue, ID sourceID)> onDrop,
                                       std::function<bool(uintptr_t payloadValue)> canDrop)
    {
        return [acceptedPayloadType, onDrop, canDrop](ElementEvent&& event)->bool
        {
            auto accepts = [&] {
                return event.state.dragPayloadType == acceptedPayloadType
                    && (!canDrop || canDrop(event.state.dragPayloadValue));
            };
            switch (event.type)
            {
                case EventType::Drop:
                    if (accepts())
                    {
                        if (onDrop) onDrop(event.state.dragPayloadValue, event.state.dragSourceID);
                        return true;
                    }
                    break;

                case EventType::DragEnter:
                case EventType::DragOver:
                case EventType::DragOut:
                    return accepts();

                default:
                    break;
            }

            return false;
        };
    }

    ID DispatchToElementChain(ElementStorage& storage, ID targetID, EventType type, const InputState& state)
    {
        if (targetID == ID::Invalid() || type == EventType::None)
            return ID::Invalid();
        // Up the parents like the hover chain, so a drop target (a tree row, say) gets the
        // events over the elements inside it.
        for (ElementRef ref = storage.FindElementRefByID(targetID); ref.IsValid(); ref = storage.GetParentRef(ref))
        {
            const Element& elem = storage.GetElementUnsafe(ref);
            if (elem.eventHandler && elem.eventHandler(ElementEvent{ .id = elem.id, .type = type, .state = state,
                                                                     .rect = &storage.GetElementRectUnsafe(ref), .elementRef = ref }))
                return elem.id;
        }
        return ID::Invalid();
    }
}
