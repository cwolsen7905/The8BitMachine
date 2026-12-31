#pragma once

// ---------------------------------------------------------------------------
// IHasPanel — optional interface for devices that expose an ImGui debug panel.
//
// Implement this alongside IBusDevice to give a device a tab in the Command
// Center's Chips pane. Devices that do not implement IHasPanel require no
// ImGui knowledge at all.
//
// drawPanelContent() draws the body only — no ImGui::Begin/End. The host
// decides where it lives (a tab, a window) and supplies the title.
// ---------------------------------------------------------------------------
class IHasPanel {
public:
    virtual ~IHasPanel() = default;
    virtual void drawPanelContent() = 0;
};
