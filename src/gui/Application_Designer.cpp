#include "Application.h"
#include "gui/FileDialog.h"
#include "gui/ui/Theme.h"
#include "gui/ui/Widgets.h"

#include <algorithm>
#include <cstring>
#include <fstream>
#include <unordered_set>

// ---------------------------------------------------------------------------
// Machine Designer panel — known devices table (file-scope so helpers can use it)
// ---------------------------------------------------------------------------

namespace {
    struct DesignerKnownDev { const char* id; const char* name; const char* defStart; const char* defEnd; };
    static constexpr DesignerKnownDev kDesignerKnown[] = {
        { "vic",          "VIC-IIe (MOS 6566)",         "D000", "D3FF" },
        { "sid",          "SID (MOS 6581)",              "D400", "D7FF" },
        { "cia1",         "CIA1 (MOS 6526)",             "F100", "F1FF" },
        { "cia2",         "CIA2 (MOS 6526)",             "F200", "F2FF" },
        { "ula",          "ULA (ZX Spectrum)",           "0000", "3FFF" },
        { "c64_io_space", "C64 I/O Space (VIC+SID+CIA)", "D000", "DFFF" },
        { "ram",          "RAM (64 KB flat)",            "0000", "FFFF" },
        { "char_out",     "CHAR_OUT debug port",         "F000", "F000" },
    };
    static constexpr int kDesignerKnownCount = (int)(sizeof(kDesignerKnown) / sizeof(kDesignerKnown[0]));
} // namespace

// ---------------------------------------------------------------------------
// Machine Designer panel
// ---------------------------------------------------------------------------

// Map tab: CPU, the to-scale address bar beside the entry table, and the
// inspector for the selected entry.
void Application::drawDesignerMapTab() {
    drawDesignerCpuSection();

    const auto& devs = machine_.bus().devices();
    if (designerSelected_ >= (int)devs.size()) designerSelected_ = -1;

    ui::SectionHeader("Address Space");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 150.0f);
    if (ImGui::SmallButton("Sort")) machine_.bus().sortByAddress();
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Reorder entries by start address");
    ImGui::SameLine();
    if (ImGui::SmallButton("Reset")) {
        confirm("Reset the address map to the default machine?", [this] {
            machine_.resetAddressMap();
            designerSelected_ = -1;
            memColorsDirty_   = true;
        });
    }

    // Bar + table share a row; the table takes the rest of the width and the
    // pair is limited to ~45% of the pane so the inspector stays visible.
    const float rowH = std::max(160.0f, ImGui::GetContentRegionAvail().y * 0.45f);
    drawDesignerMapBar(rowH);
    ImGui::SameLine(0.0f, 10.0f);
    ImGui::BeginChild("##maptable", { 0.0f, rowH }, ImGuiChildFlags_None,
                      ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
    int removeIdx = -1, moveFrom = -1, moveTo = -1;
    drawDesignerDeviceTable(removeIdx, moveFrom, moveTo);
    ImGui::EndChild();
    if (moveFrom >= 0 && moveTo >= 0) {
        machine_.bus().moveEntry(static_cast<size_t>(moveFrom), static_cast<size_t>(moveTo));
        if (designerSelected_ == moveFrom) designerSelected_ = moveTo;
        memColorsDirty_ = true;
    }

    ImGui::Spacing();
    drawDesignerInspector();
    ImGui::Spacing();
    if (ImGui::CollapsingHeader("Contained devices"))
        drawDesignerContainedDevices();
}

// Vertical 64 KB bar. Every bus entry is a block at its range, drawn lowest
// priority first so the entry the bus would actually hit is on top.
void Application::drawDesignerMapBar(float height) {
    const ui::Palette& t = ui::theme();
    const auto& devs = machine_.bus().devices();
    const float barW = 22.0f, labelW = 34.0f;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 bar0 { p0.x + labelW, p0.y };
    const ImVec2 bar1 { bar0.x + barW, p0.y + height };
    ImDrawList* dl = ImGui::GetWindowDrawList();

    auto yOf = [&](uint32_t addr) { return bar0.y + height * (float(addr) / 65536.0f); };

    dl->AddRectFilled(bar0, bar1, ui::u32(t.bg), 3.0f);

    for (int i = (int)devs.size() - 1; i >= 0; --i) {
        const auto& e = devs[i];
        if (e.start > e.end) continue;
        ImVec4 c = t.tintIo;
        if (e.device) {
            const char* n = e.device->deviceName();
            if (std::strcmp(n, "ROM") == 0) c = t.tintRom;
            else if (std::strcmp(n, "RAM") == 0 || std::strcmp(n, "Memory") == 0) c = t.controlHover;
        }
        c.w = 1.0f;
        const float y0 = yOf(e.start), y1 = std::max(yOf(uint32_t(e.end) + 1u), y0 + 1.0f);
        dl->AddRectFilled({ bar0.x, y0 }, { bar1.x, y1 }, ui::u32(c));
        dl->AddLine({ bar0.x, y0 }, { bar1.x, y0 }, ui::u32(t.bg));
    }
    if (designerSelected_ >= 0 && designerSelected_ < (int)devs.size()) {
        const auto& e = devs[designerSelected_];
        if (e.start <= e.end) {
            const float y0 = yOf(e.start), y1 = std::max(yOf(uint32_t(e.end) + 1u), y0 + 2.0f);
            dl->AddRect({ bar0.x - 1.0f, y0 - 1.0f }, { bar1.x + 1.0f, y1 + 1.0f }, ui::u32(t.accent), 2.0f, 0, 2.0f);
        }
    }
    dl->AddRect(bar0, bar1, ui::u32(t.borderStrong), 3.0f);

    // Tick labels every 16 KB.
    ImGui::PushFont(ui::fontMono());
    for (uint32_t a = 0; a <= 0x10000; a += 0x4000) {
        char buf[8]; std::snprintf(buf, sizeof buf, "%04X", a == 0x10000 ? 0xFFFF : a);
        const float y = std::min(yOf(a), bar1.y - ImGui::GetTextLineHeight());
        dl->AddText({ p0.x, y }, ui::u32(t.textMuted), buf);
        dl->AddLine({ bar0.x - 3.0f, yOf(a) }, { bar0.x, yOf(a) }, ui::u32(t.borderStrong));
    }
    ImGui::PopFont();

    // Hit test: pick the highest-priority entry containing the address.
    ImGui::SetCursorScreenPos(bar0);
    ImGui::InvisibleButton("##mapbar", { barW, height });
    if (ImGui::IsItemHovered() || ImGui::IsItemActive()) {
        const float my = ImGui::GetIO().MousePos.y;
        const uint32_t addr = uint32_t(std::clamp((my - bar0.y) / height, 0.0f, 0.99999f) * 65536.0f);
        int hit = -1;
        for (int i = 0; i < (int)devs.size(); ++i) {
            const auto& e = devs[i];
            if (e.start <= e.end && addr >= e.start && addr <= e.end) { hit = i; break; }
        }
        if (hit >= 0) {
            const auto& e = devs[hit];
            ImGui::SetTooltip("%s\n$%04X-$%04X", e.label.c_str(), (unsigned)e.start, (unsigned)e.end);
            if (ImGui::IsItemClicked()) designerSelected_ = hit;
        } else {
            ImGui::SetTooltip("$%04X  open bus", (unsigned)addr);
        }
    }
    ImGui::SetCursorScreenPos({ p0.x, p0.y });
    ImGui::Dummy({ labelW + barW, height });
}

// Inspector for the selected bus entry.
void Application::drawDesignerInspector() {
    const ui::Palette& t = ui::theme();
    const auto& devs = machine_.bus().devices();
    if (designerSelected_ < 0 || designerSelected_ >= (int)devs.size()) {
        ui::TextMuted("Select an entry in the table or the bar to inspect it.");
        return;
    }
    const int i = designerSelected_;
    const auto& e = devs[i];

    ImGui::PushFont(ui::fontUIBold());
    ImGui::TextUnformatted(e.label.c_str());
    ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextDisabled("%s", e.device ? e.device->deviceName() : "debug port");

    ui::PushMono();
    ImGui::Text("$%04X-$%04X", (unsigned)e.start, (unsigned)e.end);
    ImGui::SameLine();
    {
        const uint32_t len = (e.end >= e.start) ? (uint32_t(e.end) - e.start + 1u) : 0u;
        if (len >= 1024 && len % 1024 == 0) ImGui::TextDisabled("%u KB", len / 1024);
        else                                ImGui::TextDisabled("%u bytes", len);
    }
    ImGui::PopFont();
    ImGui::TextDisabled("Priority %d of %d", i + 1, (int)devs.size());
    if (e.device) {
        const std::string st = e.device->statusLine();
        if (!st.empty()) { ImGui::PushTextWrapPos(0.0f); ui::TextMuted(st.c_str()); ImGui::PopTextWrapPos(); }
    }

    // Live bank selector for a SwitchableRegion.
    if (auto* sr = dynamic_cast<SwitchableRegion*>(e.device); sr && sr->optionCount() > 0) {
        ImGui::TextDisabled("Active bank");
        ImGui::SameLine();
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::BeginCombo("##srsel", sr->activeOption().label.c_str())) {
            for (size_t k = 0; k < sr->optionCount(); ++k) {
                const bool sel = (k == sr->selectedIndex());
                if (ImGui::Selectable(sr->options()[k].label.c_str(), sel))
                    sr->select(static_cast<uint8_t>(k));
                if (sel) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
    }

    ImGui::Spacing();
    if (ImGui::SmallButton("Move up") && i > 0) {
        machine_.bus().moveEntry(size_t(i), size_t(i - 1)); designerSelected_ = i - 1; memColorsDirty_ = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Raise bus priority");
    ImGui::SameLine();
    if (ImGui::SmallButton("Move down") && i + 1 < (int)devs.size()) {
        machine_.bus().moveEntry(size_t(i), size_t(i + 1)); designerSelected_ = i + 1; memColorsDirty_ = true;
    }
    if (ImGui::IsItemHovered()) ImGui::SetTooltip("Lower bus priority");
    ImGui::SameLine(ImGui::GetContentRegionAvail().x - 60.0f);
    ImGui::PushStyleColor(ImGuiCol_Text, t.err);
    if (ImGui::SmallButton("Remove")) {
        machine_.unmountAt(size_t(i));
        designerSelected_ = -1;
        memColorsDirty_   = true;
    }
    ImGui::PopStyleColor();
}

// Parts tab: one list of everything mountable; the selected part's form
// appears beneath it.
void Application::drawDesignerPartsTab() {
    if (designerAddStart_[0] == '\0') {
        std::strncpy(designerAddStart_, kDesignerKnown[0].defStart, 5);
        std::strncpy(designerAddEnd_,   kDesignerKnown[0].defEnd,   5);
    }
    const ui::Palette& t = ui::theme();

    struct Part { const char* name; const char* kind; };
    std::vector<Part> parts;
    for (int i = 0; i < kDesignerKnownCount; ++i) parts.push_back({ kDesignerKnown[i].name, "Chip" });
    const int nKnown = (int)parts.size();
    parts.push_back({ "ROM file",          "Memory" });
    parts.push_back({ "Banked RAM",        "Memory" });
    parts.push_back({ "Switchable Region", "Banking" });
    parts.push_back({ "Bank Controller",   "Banking" });

    if (designerPart_ < 0 || designerPart_ >= (int)parts.size()) designerPart_ = 0;

    const float listH = std::max(140.0f, ImGui::GetContentRegionAvail().y * 0.45f);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, t.bg);
    ImGui::BeginChild("##parts", { 0.0f, listH }, ImGuiChildFlags_Borders);
    ImGui::PopStyleColor();
    for (int i = 0; i < (int)parts.size(); ++i) {
        ImGui::PushID(i);
        const bool sel = (designerPart_ == i);
        if (ImGui::Selectable("##row", sel, 0, { 0.0f, ImGui::GetTextLineHeight() + 6.0f })) {
            designerPart_ = i;
            if (i < nKnown && designerAddDevIdx_ != i) {
                designerAddDevIdx_ = i;
                std::strncpy(designerAddStart_, kDesignerKnown[i].defStart, 5);
                std::strncpy(designerAddEnd_,   kDesignerKnown[i].defEnd,   5);
                designerAddError_.clear();
            }
        }
        ImGui::SameLine(8.0f);
        ImGui::AlignTextToFramePadding();
        ImGui::TextUnformatted(parts[i].name);
        ImGui::SameLine(ImGui::GetContentRegionAvail().x - 40.0f);
        ImGui::TextDisabled("%s", parts[i].kind);
        ImGui::PopID();
    }
    ImGui::EndChild();

    ImGui::Spacing();
    ui::SectionHeader(parts[designerPart_].name);
    ImGui::Spacing();
    if (designerPart_ < nKnown) {
        drawDesignerAddDevice();
    } else switch (designerPart_ - nKnown) {
        case 0: drawDesignerLoadRom();            break;
        case 1: drawDesignerAddBankedRam();       break;
        case 2: drawDesignerAddSwitchableRegion(); break;
        default: drawDesignerAddBankController(); break;
    }
}

// ---------------------------------------------------------------------------

void Application::drawDesignerCpuSection() {
    ui::SectionHeader("CPU");
    ImGui::SameLine(70.0f);
    const char* cpuNames[] = { "MOS 8502", "MOS 6510", "WDC 65C02", "Zilog Z80" };
    const char* currentCPU = machine_.cpu().cpuName();
    ImGui::SetNextItemWidth(140.0f);
    if (ImGui::BeginCombo("##cpu", currentCPU)) {
        for (const char* name : cpuNames) {
            const bool selected = (std::strcmp(name, currentCPU) == 0);
            if (ImGui::Selectable(name, selected))
                machine_.selectCPU(name);
            if (selected) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }
    ImGui::Separator();
}

// ---------------------------------------------------------------------------

void Application::drawDesignerDeviceTable(int& removeIdx, int& moveFrom, int& moveTo) {
    (void)removeIdx;   // removal lives in the inspector now
    constexpr ImGuiTableFlags tf =
        ImGuiTableFlags_RowBg | ImGuiTableFlags_BordersInnerV |
        ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_ScrollY;

    struct RowWarn { uint32_t color = 0; const char* msg = nullptr; };
    const auto& allDevs = machine_.bus().devices();
    std::vector<RowWarn> rowWarns(allDevs.size());
    bool hasCatchAll = false;

    for (int i = 0; i < (int)allDevs.size(); ++i) {
        const auto& e = allDevs[i];
        if (e.start == 0x0000 && e.end == 0xFFFF)
            hasCatchAll = true;
        if (e.start > e.end) {
            rowWarns[i] = { ui::u32(ui::theme().tintErr),
                            "Invalid range: Start > End" };
            continue;
        }
        for (int j = 0; j < i; ++j) {
            const auto& p = allDevs[j];
            if (p.start <= p.end && p.start <= e.start && p.end >= e.end) {
                rowWarns[i] = { ui::u32(ui::theme().tintWarn),
                                "Unreachable: fully shadowed by a higher-priority entry" };
                break;
            }
        }
    }

    if (ImGui::BeginTable("##devices", 4, tf)) {
        ImGui::TableSetupScrollFreeze(0, 1);
        ImGui::TableSetupColumn("",       ImGuiTableColumnFlags_WidthFixed,  16.0f);
        ImGui::TableSetupColumn("Start",  ImGuiTableColumnFlags_WidthFixed,  56.0f);
        ImGui::TableSetupColumn("End",    ImGuiTableColumnFlags_WidthFixed,  56.0f);
        ImGui::TableSetupColumn("Device", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        if (designerEditRow_ >= 0 && ImGui::IsKeyPressed(ImGuiKey_Escape))
            designerEditRow_ = designerEditCol_ = -1;

        for (int i = 0; i < (int)allDevs.size(); ++i) {
            const auto& e = allDevs[i];
            ImGui::PushID(i);
            ImGui::TableNextRow();

            if (rowWarns[i].color)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, rowWarns[i].color);
            else if (designerSelected_ == i)
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0, ui::u32(ui::theme().tintSelect));

            // col 0: drag handle + warning tooltip
            ImGui::TableSetColumnIndex(0);
            ImGui::PushStyleColor(ImGuiCol_Header,        ImVec4(0,0,0,0));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ui::theme().controlHover);
            ImGui::Selectable("=", false, 0, ImVec2(12.0f, 0.0f));
            ImGui::PopStyleColor(2);
            if (rowWarns[i].msg && ImGui::IsItemHovered())
                ImGui::SetTooltip("%s", rowWarns[i].msg);

            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_SourceNoHoldToOpenOthers)) {
                ImGui::SetDragDropPayload("BUS_ROW", &i, sizeof(int));
                ImGui::TextUnformatted(e.label.c_str());
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                ImGui::TableSetBgColor(ImGuiTableBgTarget_RowBg0,
                    ImGui::GetColorU32(ImGuiCol_DragDropTarget, 0.25f));
                if (const ImGuiPayload* pl = ImGui::AcceptDragDropPayload("BUS_ROW")) {
                    moveFrom = *(const int*)pl->Data;
                    moveTo   = i;
                }
                ImGui::EndDragDropTarget();
            }

            // cols 1 & 2: editable address cells (semanticCol: 0=start, 1=end)
            auto addrCell = [&](int tableCol, int semanticCol, uint16_t val) {
                ImGui::TableSetColumnIndex(tableCol);
                if (designerEditRow_ == i && designerEditCol_ == semanticCol) {
                    if (designerEditFocus_) {
                        ImGui::SetKeyboardFocusHere();
                        designerEditFocus_ = false;
                    }
                    char* ep;
                    unsigned long v     = std::strtoul(designerEditBuf_, &ep, 16);
                    const bool validHex = (ep != designerEditBuf_ && v <= 0xFFFF);
                    const uint16_t ns   = (semanticCol == 0 && validHex) ? (uint16_t)v : e.start;
                    const uint16_t ne   = (semanticCol == 1 && validHex) ? (uint16_t)v : e.end;
                    const bool invalid  = !validHex || ns > ne;

                    if (invalid)
                        ImGui::PushStyleColor(ImGuiCol_FrameBg, ui::theme().tintErr);

                    ImGui::SetNextItemWidth(52.0f);
                    constexpr ImGuiInputTextFlags kEditFlags =
                        ImGuiInputTextFlags_CharsHexadecimal |
                        ImGuiInputTextFlags_CharsUppercase   |
                        ImGuiInputTextFlags_EnterReturnsTrue;
                    const bool tabPressed = ImGui::IsKeyPressed(ImGuiKey_Tab, false);
                    bool entered = ImGui::InputText("##ec", designerEditBuf_, 5, kEditFlags);
                    bool lost    = !entered && ImGui::IsItemDeactivated();
                    const bool commit = entered || (lost && tabPressed);

                    if (invalid) ImGui::PopStyleColor();

                    if (commit) {
                        if (invalid) {
                            designerEditFocus_ = true;
                        } else {
                            if (designerInvalidRow_ == i && designerInvalidCol_ == semanticCol)
                                designerInvalidRow_ = designerInvalidCol_ = -1;
                            machine_.bus().modifyAt((size_t)i, ns, ne);
                            designerEditRow_ = designerEditCol_ = -1;
                        }
                    } else if (lost) {
                        if (invalid) {
                            designerInvalidRow_ = i;
                            designerInvalidCol_ = semanticCol;
                            std::strncpy(designerInvalidBuf_, designerEditBuf_, 5);
                        } else {
                            if (designerInvalidRow_ == i && designerInvalidCol_ == semanticCol)
                                designerInvalidRow_ = designerInvalidCol_ = -1;
                        }
                        designerEditRow_ = designerEditCol_ = -1;
                    }
                } else {
                    const bool hasInvalid = (designerInvalidRow_ == i &&
                                             designerInvalidCol_ == semanticCol);
                    char buf[8];
                    if (hasInvalid)
                        std::snprintf(buf, sizeof(buf), "%s", designerInvalidBuf_);
                    else
                        std::snprintf(buf, sizeof(buf), "$%04X", (unsigned)val);

                    if (hasInvalid)
                        ImGui::PushStyleColor(ImGuiCol_Text, ui::theme().err);
                    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ui::theme().tintSelect);
                    if (ImGui::Selectable(buf, false,
                            ImGuiSelectableFlags_None, ImVec2(52.0f, 0.0f))) {
                        designerEditRow_   = i;
                        designerEditCol_   = semanticCol;
                        designerEditFocus_ = true;
                        if (hasInvalid)
                            std::strncpy(designerEditBuf_, designerInvalidBuf_, 5);
                        else
                            std::snprintf(designerEditBuf_, 5, "%04X", (unsigned)val);
                    }
                    ImGui::PopStyleColor();
                    if (hasInvalid) ImGui::PopStyleColor();
                }
            };

            addrCell(1, 0, e.start);
            addrCell(2, 1, e.end);

            // col 3: device label — click to select for the inspector
            ImGui::TableSetColumnIndex(3);
            ImGui::PushStyleColor(ImGuiCol_Header,        ImVec4(0,0,0,0));
            ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ui::theme().tintSelect);
            ImGui::PushStyleColor(ImGuiCol_HeaderActive,  ui::theme().tintSelect);
            // The range is already in the two columns to the left.
            const std::string name = e.label.substr(0, e.label.find(" $"));
            if (ImGui::Selectable(name.c_str(), designerSelected_ == i))
                designerSelected_ = i;
            ImGui::PopStyleColor(3);

            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    if (!hasCatchAll)
        ui::TextWarn("No catch-all entry ($0000-$FFFF) -- unmapped reads return $FF");
}

// ---------------------------------------------------------------------------

void Application::drawDesignerContainedDevices() {
    std::unordered_set<const IBusDevice*> directBus;
    for (const auto& e : machine_.bus().devices())
        if (e.device) directBus.insert(e.device);

    std::vector<Machine::PanelEntry> indirect;
    for (const auto& pe : machine_.panelDevices())
        if (!directBus.count(pe.device))
            indirect.push_back(pe);

    if (indirect.empty()) return;

    ImGui::Spacing();
    ImGui::Separator();
    ui::SectionHeader("Contained Devices");
    ImGui::SameLine();
    ImGui::TextDisabled("(via container — read only)");
    ImGui::Spacing();

    if (ImGui::BeginTable("##indirect", 3,
            ImGuiTableFlags_BordersInnerV | ImGuiTableFlags_RowBg |
            ImGuiTableFlags_SizingFixedFit)) {
        ImGui::TableSetupColumn("Address", ImGuiTableColumnFlags_WidthFixed, 130.0f);
        ImGui::TableSetupColumn("Device",  ImGuiTableColumnFlags_WidthFixed, 160.0f);
        ImGui::TableSetupColumn("Status",  ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        for (const auto& pe : indirect) {
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            ImGui::TextDisabled("%s", pe.label.c_str());
            ImGui::TableSetColumnIndex(1);
            ImGui::TextUnformatted(pe.device->deviceName());
            ImGui::TableSetColumnIndex(2);
            ImGui::TextDisabled("%s", pe.device->statusLine().c_str());
        }
        ImGui::EndTable();
    }
}

// ---------------------------------------------------------------------------

void Application::drawDesignerAddDevice() {

    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##as", designerAddStart_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);
    ImGui::SameLine();
    ImGui::TextDisabled("–");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##ae", designerAddEnd_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);
    ImGui::SameLine();

    if (ImGui::Button("Add")) {
        char* ep = nullptr;
        unsigned long s  = std::strtoul(designerAddStart_, &ep, 16);
        unsigned long e2 = std::strtoul(designerAddEnd_,   &ep, 16);
        if (s <= e2 && e2 <= 0xFFFF) {
            const DesignerKnownDev& kd = kDesignerKnown[designerAddDevIdx_];
            IBusDevice* dev = machine_.deviceForId(kd.id);
            char label[64];
            std::snprintf(label, sizeof(label), "%s $%04lX–$%04lX", kd.name, s, e2);
            machine_.bus().addDevice(
                static_cast<uint16_t>(s), static_cast<uint16_t>(e2), dev, label);
            designerAddError_.clear();
        } else {
            designerAddError_ = "Invalid range";
        }
    }

    if (!designerAddError_.empty()) {
        ImGui::SameLine();
        ui::TextErr(designerAddError_.c_str());
    }
}

// ---------------------------------------------------------------------------

void Application::drawDesignerLoadRom() {

    if (designerRomStart_[0] == '\0')
        std::strncpy(designerRomStart_, "E000", 5);

    ImGui::TextUnformatted("Start:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##rs", designerRomStart_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);
    ImGui::SameLine();

    if (ImGui::Button("Browse...")) {
        const std::string path = FileDialog::openFile(
            "Select ROM file", { "bin", "prg", "rom" });
        if (!path.empty()) {
            char* ep = nullptr;
            unsigned long s = std::strtoul(designerRomStart_, &ep, 16);
            if (ep == designerRomStart_ || s > 0xFFFF) {
                designerRomMsg_.setErr("Invalid start address");
            } else {
                std::ifstream probe(path, std::ios::binary | std::ios::ate);
                if (!probe) {
                    designerRomMsg_.setErr("Cannot open file");
                } else {
                    size_t fileSize = static_cast<size_t>(probe.tellg());
                    auto ext = path.size() >= 4 ? path.substr(path.size() - 4) : "";
                    for (auto& c : ext)
                        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                    if (ext == ".prg" && fileSize >= 2) fileSize -= 2;

                    if (fileSize == 0) {
                        designerRomMsg_.setErr("File has no data");
                    } else {
                        unsigned long e2 = s + fileSize - 1;
                        if (e2 > 0xFFFF) e2 = 0xFFFF;

                        auto slash = path.find_last_of("/\\");
                        std::string fname = (slash != std::string::npos)
                            ? path.substr(slash + 1) : path;
                        char label[80];
                        std::snprintf(label, sizeof(label), "%s $%04lX–$%04lX",
                                      fname.c_str(), s, e2);

                        ROM* rom = machine_.mountROM(
                            static_cast<uint16_t>(s), static_cast<uint16_t>(e2),
                            label, path);

                        if (rom) {
                            char msg[120];
                            std::snprintf(msg, sizeof(msg),
                                "Loaded %zu bytes at $%04lX–$%04lX",
                                rom->dataSize(), s, e2);
                            designerRomMsg_.setOk(msg);
                        } else {
                            designerRomMsg_.setErr("Failed to load file");
                        }
                    }
                }
            }
        }
    }

    if (!designerRomMsg_.empty()) {
        ImGui::SameLine();
        ui::StatusText(designerRomMsg_.text, designerRomMsg_.isErr);
    }
}

// ---------------------------------------------------------------------------

void Application::drawDesignerAddBankedRam() {

    if (designerBankStart_[0]   == '\0') std::strncpy(designerBankStart_,   "8000", 5);
    if (designerBankEnd_[0]     == '\0') std::strncpy(designerBankEnd_,     "BFFF", 5);
    if (designerBankSelAddr_[0] == '\0') std::strncpy(designerBankSelAddr_, "DFFF", 5);
    if (designerBankCount_[0]   == '\0') std::strncpy(designerBankCount_,   "4",    4);

    ImGui::TextUnformatted("Start:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##bks", designerBankStart_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);
    ImGui::SameLine();
    ImGui::TextUnformatted("End:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##bke", designerBankEnd_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);
    ImGui::SameLine();
    ImGui::TextUnformatted("BankSel:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##bkp", designerBankSelAddr_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);
    ImGui::SameLine();
    ImGui::TextUnformatted("Banks:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(36.0f);
    ImGui::InputText("##bkn", designerBankCount_, 4, ImGuiInputTextFlags_CharsDecimal);

    ImGui::Spacing();
    if (ImGui::Button("Add Banked RAM")) {
        char* ep = nullptr;
        unsigned long s  = std::strtoul(designerBankStart_,   &ep, 16);
        unsigned long e2 = std::strtoul(designerBankEnd_,     &ep, 16);
        unsigned long p  = std::strtoul(designerBankSelAddr_, &ep, 16);
        int           n  = std::atoi(designerBankCount_);

        if (s > 0xFFFF || e2 > 0xFFFF || e2 < s || p > 0xFFFF || n < 1 || n > 256) {
            designerBankMsg_.setErr("Invalid parameters");
        } else {
            BankedMemory* bm = machine_.mountBankedMemory(
                static_cast<uint16_t>(s), static_cast<uint16_t>(e2),
                static_cast<uint16_t>(p), static_cast<uint8_t>(n));
            if (bm) {
                char msg[80];
                std::snprintf(msg, sizeof(msg), "Mounted %d banks × %lu KB at $%04lX–$%04lX",
                              n, (e2 - s + 1) / 1024, s, e2);
                designerBankMsg_.setOk(msg);
            } else {
                designerBankMsg_.setErr("Failed to create banked RAM");
            }
        }
    }

    if (!designerBankMsg_.empty()) {
        ImGui::SameLine();
        ui::StatusText(designerBankMsg_.text, designerBankMsg_.isErr);
    }
}

// ---------------------------------------------------------------------------

void Application::drawDesignerAddSwitchableRegion() {
    ImGui::PushTextWrapPos(0.0f);
    ui::TextMuted("A proxy that forwards reads and writes to one of N child devices. "
                  "Wire its options via JSON config or a preset; the inspector shows a live bank selector.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    if (designerSRStart_[0] == '\0') std::strncpy(designerSRStart_, "A000", 5);
    if (designerSREnd_[0]   == '\0') std::strncpy(designerSREnd_,   "BFFF", 5);

    ImGui::TextUnformatted("Start:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##srs", designerSRStart_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);
    ImGui::SameLine();
    ImGui::TextUnformatted("End:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##sre", designerSREnd_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);

    ImGui::Spacing();
    if (ImGui::Button("Add Switchable Region")) {
        char* ep = nullptr;
        unsigned long s  = std::strtoul(designerSRStart_, &ep, 16);
        unsigned long e2 = std::strtoul(designerSREnd_,   &ep, 16);
        if (s > 0xFFFF || e2 > 0xFFFF || e2 < s) {
            designerSRMsg_.setErr("Invalid range");
        } else {
            char label[32];
            std::snprintf(label, sizeof(label), "SwitchableRegion $%04lX-$%04lX", s, e2);
            machine_.mountSwitchableRegion(
                static_cast<uint16_t>(s), static_cast<uint16_t>(e2), label);
            char msg[48];
            std::snprintf(msg, sizeof(msg), "Added at $%04lX-$%04lX", s, e2);
            designerSRMsg_.setOk(msg);
        }
    }

    if (!designerSRMsg_.empty()) {
        ImGui::SameLine();
        ui::StatusText(designerSRMsg_.text, designerSRMsg_.isErr);
    }
}

// ---------------------------------------------------------------------------

void Application::drawDesignerAddBankController() {
    ImGui::PushTextWrapPos(0.0f);
    ui::TextMuted("A one-byte I/O register. Writing a value switches banks on connected "
                  "Switchable Regions per its mapping table. Wire mappings via JSON config or a preset.");
    ImGui::PopTextWrapPos();
    ImGui::Spacing();

    if (designerBCAddr_[0] == '\0') std::strncpy(designerBCAddr_, "0001", 5);

    ImGui::TextUnformatted("Address:");
    ImGui::SameLine();
    ImGui::SetNextItemWidth(54.0f);
    ImGui::InputText("##bca", designerBCAddr_, 5,
        ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase);

    ImGui::Spacing();
    if (ImGui::Button("Add Bank Controller")) {
        char* ep = nullptr;
        unsigned long a = std::strtoul(designerBCAddr_, &ep, 16);
        if (ep == designerBCAddr_ || a > 0xFFFF) {
            designerBCMsg_.setErr("Invalid address");
        } else {
            char label[32];
            std::snprintf(label, sizeof(label), "BankController $%04lX", a);
            machine_.mountBankController(static_cast<uint16_t>(a), label);
            char msg[40];
            std::snprintf(msg, sizeof(msg), "Added at $%04lX", a);
            designerBCMsg_.setOk(msg);
        }
    }

    if (!designerBCMsg_.empty()) {
        ImGui::SameLine();
        ui::StatusText(designerBCMsg_.text, designerBCMsg_.isErr);
    }
}

// ---------------------------------------------------------------------------
// Keyboard matrix — injected as a collapsible section into the owning device panel
// ---------------------------------------------------------------------------
// Renders one key-matrix cell button with the held/last-pressed styling and
// reports whether it was pressed or released this frame.  Callers own the
// label/tooltip text and the device-specific key mapping.
Application::KeyCellEvent Application::drawKeyCell(
    const char* label, const std::string& idSuffix,
    bool held, bool isLast, const ImVec2& size)
{
    const ui::Palette& t = ui::theme();
    const ImVec4 heldBg = { t.ok.x, t.ok.y, t.ok.z, 0.55f };
    ImVec4 bg = held   ? heldBg
              : isLast ? t.tintSelect
                       : t.control;
    ImVec4 fg = (held || isLast) ? t.text : t.textMuted;
    ImGui::PushStyleColor(ImGuiCol_Button,        bg);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, bg);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive,  heldBg);
    ImGui::PushStyleColor(ImGuiCol_Text,          fg);
    ImGui::Button((std::string(label) + idSuffix).c_str(), size);
    ImGui::PopStyleColor(4);
    if (ImGui::IsItemActivated())   return KeyCellEvent::Pressed;
    if (ImGui::IsItemDeactivated()) return KeyCellEvent::Released;
    return KeyCellEvent::None;
}

void Application::drawC64KeyMatrixContent() {
    {
        static const char* kLabel[8][8] = {
          //  row0                row1    row2    row3    row4    row5    row6              row7
            {"DEL",              "3",    "5",    "7",    "9",    "+",    "\xC2\xA3",      "1"   },
            {"RETURN",           "W",    "R",    "Y",    "I",    "P",    "*",             "\xE2\x86\x90"},
            {"CUR\xE2\x86\x93", "A",    "D",    "G",    "J",    "L",    ";",             "CTRL"},
            {"F7",               "4",    "6",    "8",    "0",    "-",    "HOME",          "2"   },
            {"F1",               "Z",    "C",    "B",    "M",    ".",    "RSHF",          "SPACE"},
            {"F3",               "S",    "F",    "H",    "K",    ":",    "=",             "CBM" },
            {"F5",               "E",    "T",    "U",    "O",    "@",    "\xE2\x86\x91", "Q"},
            {"CUR\xE2\x86\x92", "LSHF", "X",    "V",    "N",    ",",    "/",             "STOP"},
        };

        {
            bool standard = !keyMatrixTranspose_;
            if (ImGui::RadioButton("Standard C64 KERNAL", standard)) keyMatrixTranspose_ = false;
            ImGui::SameLine();
            if (ImGui::RadioButton("MEGA65 OpenROMs", !standard))    keyMatrixTranspose_ = true;
            ImGui::SameLine();
            ImGui::TextDisabled("(?)");
            if (ImGui::IsItemHovered())
                ImGui::SetTooltip("MEGA65 OpenROMs wire PA=rows/PB=cols (transposed vs stock C64).");
        }

        if (lastKeyCol_ >= 0)
            ImGui::Text("Last: %-18s  col %d, row %d  (%s)",
                lastKeyName_.c_str(), lastKeyCol_, lastKeyRow_,
                kLabel[lastKeyCol_][lastKeyRow_]);
        else
            ImGui::TextDisabled("Press a key (with keyboard capture) or click a cell.");

        ImGui::Spacing();
        ImGui::TextDisabled("     ");
        for (int c = 0; c < 8; ++c) { ImGui::SameLine(); ImGui::TextDisabled("  Col%-2d  ", c); }

        const ImVec2 cellSz{ 62.0f, 20.0f };
        for (int row = 0; row < 8; ++row) {
            ImGui::TextDisabled("Row%d ", row);
            for (int col = 0; col < 8; ++col) {
                ImGui::SameLine();
                int kCol = row, kRow = col;
                if (keyMatrixTranspose_) std::swap(kCol, kRow);
                const bool held   = machine_.cia1().keyState(kCol, kRow);
                const bool isLast = (lastKeyCol_ == col && lastKeyRow_ == row);
                char id[16]; std::snprintf(id, sizeof(id), "##k%d%d", col, row);
                KeyCellEvent ev = drawKeyCell(kLabel[col][row], id, held, isLast, cellSz);
                if (ev == KeyCellEvent::Pressed) {
                    int ciaCol = col, ciaRow = row;
                    if (keyMatrixTranspose_) std::swap(ciaCol, ciaRow);
                    machine_.cia1().setKey(ciaCol, ciaRow, true);
                    lastKeyCol_ = col; lastKeyRow_ = row; lastKeyName_ = kLabel[col][row];
                } else if (ev == KeyCellEvent::Released) {
                    int ciaCol = col, ciaRow = row;
                    if (keyMatrixTranspose_) std::swap(ciaCol, ciaRow);
                    machine_.cia1().setKey(ciaCol, ciaRow, false);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("col %d, row %d = %s\nClick to inject keypress",
                                      col, row, kLabel[col][row]);
            }
        }
    }
}

void Application::drawSpectrumKeyMatrixContent() {
    {
        static const char* kLabel[8][5] = {
            {"CS",  "Z", "X", "C", "V" },  // row 0 (0xFEFE)
            {"A",   "S", "D", "F", "G" },  // row 1 (0xFDFE)
            {"Q",   "W", "E", "R", "T" },  // row 2 (0xFBFE)
            {"1",   "2", "3", "4", "5" },  // row 3 (0xF7FE)
            {"0",   "9", "8", "7", "6" },  // row 4 (0xEFFE)
            {"P",   "O", "I", "U", "Y" },  // row 5 (0xDFFE)
            {"EN",  "L", "K", "J", "H" },  // row 6 (0xBFFE)
            {"SP",  "SS","M", "N", "B" },  // row 7 (0x7FFE)
        };

        if (lastKeyCol_ >= 0)
            ImGui::Text("Last: %-8s  row %d, bit %d  (%s)",
                lastKeyName_.c_str(), lastKeyCol_, lastKeyRow_,
                kLabel[lastKeyCol_][lastKeyRow_]);
        else
            ImGui::TextDisabled("Press a key (with keyboard capture) or click a cell.");

        ImGui::Spacing();
        ImGui::TextDisabled("     ");
        for (int b = 0; b < 5; ++b) { ImGui::SameLine(); ImGui::TextDisabled("  Bit%-2d  ", b); }

        const ImVec2 cellSz{ 52.0f, 20.0f };
        for (int row = 0; row < 8; ++row) {
            ImGui::TextDisabled("Row%d ", row);
            for (int bit = 0; bit < 5; ++bit) {
                ImGui::SameLine();
                const bool held   = machine_.ula().keyState(row, bit);
                const bool isLast = (lastKeyCol_ == row && lastKeyRow_ == bit);
                char id[16]; std::snprintf(id, sizeof(id), "##s%d%d", row, bit);
                KeyCellEvent ev = drawKeyCell(kLabel[row][bit], id, held, isLast, cellSz);
                if (ev == KeyCellEvent::Pressed) {
                    machine_.ula().setKey(row, bit, true);
                    lastKeyCol_ = row; lastKeyRow_ = bit; lastKeyName_ = kLabel[row][bit];
                } else if (ev == KeyCellEvent::Released) {
                    machine_.ula().setKey(row, bit, false);
                }
                if (ImGui::IsItemHovered())
                    ImGui::SetTooltip("row %d, bit %d = %s\nClick to inject keypress",
                                      row, bit, kLabel[row][bit]);
            }
        }
    }
}
