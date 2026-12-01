#include "BotInternal.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <new>
#include <sstream>
#include <unordered_map>

using namespace M2BotInternal;

void GameAutomationEngine::RenderScannerTab(const MemoryManager& memory) {
    if (!memory.IsAttached()) {
        ImGui::TextColored(ImVec4(0.95f, 0.45f, 0.25f, 1.0f), "Ofset bulma aracını kullanmak için önce oyuna bağlanın.");
        return;
    }

    if (ImGui::BeginTabBar("ScannerSubTabs")) {
        if (ImGui::BeginTabItem("Kolay Sihirbaz")) {
            RenderScannerWizardSubTab(memory);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Gelişmiş Tarayıcı")) {
            RenderScannerAdvancedSubTab(memory);
            ImGui::EndTabItem();
        }
        if (ImGui::BeginTabItem("Yapı İnceleyici")) {
            RenderStructInspectorSubTab(memory);
            ImGui::EndTabItem();
        }
        ImGui::EndTabBar();
    }
}

void GameAutomationEngine::RenderScannerWizardSubTab(const MemoryManager& memory) {
    if (ImGui::BeginChild("WizardScroll", ImVec2(0.0f, 0.0f), ImGuiChildFlags_None)) {
        const bool isScanningAny =
            m_scanner.scanning || m_ptrScanner.scanning || m_coordScan.scanning || m_elFinder.scanning;

        auto drawLockedStepCard = [](const char* title, const char* reqText) {
            ImGui::BeginDisabled(true);
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.10f, 0.12f, 0.70f));
            if (ImGui::BeginChild(title, ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextDisabled("[KİLİTLİ] %s", title);
                ImGui::TextDisabled("  %s", reqText);
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
            ImGui::EndDisabled();
        };

        auto renderStepProgressChip = [&](int stepNum, const char* name, bool done) {
            const bool active = (!done && m_wizard.wizardStage == stepNum);
            const ImVec4 col = done
                ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f)
                : (active ? ImVec4(0.35f, 0.85f, 1.0f, 1.0f) : ImVec4(0.55f, 0.58f, 0.64f, 1.0f));
            const char* prefix = done ? "[TAMAM]" : (active ? "[AKTİF]" : "[KİLİTLİ]");
            ImGui::TextColored(col, "%s %d.%s", prefix, stepNum, name);
        };

        // UST ADIM GOSTERGESI + SIFIRLA
        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.13f, 0.18f, 0.94f));
        if (ImGui::BeginChild("WizStageHeader", ImVec2(0.0f, 0.0f),
                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
            ImGui::TextColored(ImVec4(0.38f, 0.92f, 0.58f, 1.0f),
                               "Adım Adım Ofset Sihirbazı (Her Adım Doğrulanmadan Sonraki Açılmaz)");
            renderStepProgressChip(1, "HP", m_wizard.step1HpConfirmed);
            ImGui::SameLine();
            ImGui::TextDisabled("->");
            ImGui::SameLine();
            renderStepProgressChip(2, "SP", m_wizard.step2SpConfirmed);
            ImGui::SameLine();
            ImGui::TextDisabled("->");
            ImGui::SameLine();
            renderStepProgressChip(3, "X/Y", m_wizard.step3XyConfirmed);
            ImGui::SameLine();
            ImGui::TextDisabled("->");
            ImGui::SameLine();
            renderStepProgressChip(4, "Liste", m_offsets.entityListBase != 0 && m_wizard.wizardStage >= 4);

            ImGui::SameLine();
            ImGui::SetCursorPosX(std::max(ImGui::GetCursorPosX(), ImGui::GetWindowContentRegionMax().x - 120.0f));
            if (ImGui::SmallButton("Baştan Sıfırla##WizResetAll")) {
                ResetWizardStepByStep();
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor();
        ImGui::Spacing();

        const char* typeItems[] = {
            "UInt32 (Tam)",
            "Float32",
            "Oto (Hepsi + 2B)",
            "UInt16 (2B)",
            "Float64",
            "Oto (Int32+Float32)",
            "ASCII Metin (\"3258\")"
        };

        // =========================================================================
        // ADIM 1: HP (Can) & LocalPlayer Bul & Canli Dogrula
        // =========================================================================
        if (m_wizard.step1HpConfirmed) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.17f, 0.12f, 0.88f));
            if (ImGui::BeginChild("WizStep1DoneCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                   "[TAMAM] Adım 1: HP Doğrulandı | Canlı HP: %u | LP: %s0x%llX | OffHP: +0x%llX",
                                   m_telemetry.currentHP,
                                   m_offsets.localPlayerModule.empty() ? "" : (m_offsets.localPlayerModule + "+").c_str(),
                                   static_cast<unsigned long long>(m_offsets.localPlayer),
                                   static_cast<unsigned long long>(m_offsets.offHP));
                ImGui::SameLine();
                if (ImGui::SmallButton("Adım 1'i Düzenle##EditStep1")) {
                    m_wizard.step1HpConfirmed = false;
                    m_wizard.step2SpConfirmed = false;
                    m_wizard.step3XyConfirmed = false;
                    m_wizard.wizardStage = 1;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep1ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 1 / 4: HP (Can) & LocalPlayer Bul");
                ImGui::TextWrapped(
                    "Sürekli yenileniyorsa sayı yazmaya gerek yok:  1) Full candayken '1. HP İlk Tara'ya basın.  2) Hasar alınca 'Hasar Aldım (<)' basın.  3) Can dolarken 'Doluyor (Arttı)' veya full olunca 'Tekrar Full Oldu' basın!");

                ImGui::PushItemWidth(100.0f);
                ImGui::InputText("Başlangıç HP##S1Val", m_scanner.valueInput, sizeof(m_scanner.valueInput));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::PushItemWidth(152.0f);
                ImGui::Combo("Tip##S1Type", &m_scanner.valueTypeIdx, typeItems, 7);
                ImGui::PopItemWidth();
                if (!m_scanner.hasScannedOnce) {
                    ImGui::SameLine();
                    ImGui::Checkbox("Hızasız (1B/2B)##S1Unaligned", &m_wizard.allowUnalignedScan);
                    if (m_scanner.valueTypeIdx == 1 || m_scanner.valueTypeIdx == 4) {
                        ImGui::PushItemWidth(130.0f);
                        ImGui::SliderFloat("Tolerans##S1Tol", &m_scanner.floatTolerance, 0.0f, 5.0f, "%.2f");
                        ImGui::PopItemWidth();
                    }
                }

                if (m_wizard.itemToggleGuideStep > 0) {
                    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.10f, 0.22f, 0.16f, 0.98f));
                    if (ImGui::BeginChild("S1ItemGuideCoach", ImVec2(0.0f, 0.0f),
                                          ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                        ImGui::TextColored(ImVec4(0.38f, 0.96f, 0.56f, 1.0f),
                                           "ADIM ADIM REHBER (İTEM TAK-ÇIKAR İLE ŞİFRELİ HP BULMA)");
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Rehberi Kapat##S1GuideOff")) {
                            m_wizard.itemToggleGuideStep = 0;
                        }
                        if (m_wizard.itemToggleGuideStep == 1) {
                            ImGui::TextWrapped("ŞİMDİ BEKLEYİN: Oyunda item çıkılı kalsın ve karakteri kıpırdatmayın. Tüm bellek alınıyor...");
                        } else if (m_wizard.itemToggleGuideStep == 2 && !m_scanner.scanning) {
                            ImGui::TextWrapped("ADIM 2/5 — ŞİMDİ BUNU YAPIN: Oyuna GEÇMEYİN, itemi takmayın. Aşağıdaki butona 1 kez basın:");
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.62f, 1.0f));
                            if (ImGui::Button("1. Sabitleri Koru (Aynı - 1/2)##S1Coach2")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        } else if (m_wizard.itemToggleGuideStep == 3 && !m_scanner.scanning) {
                            ImGui::TextWrapped("ADIM 3/5 — ŞİMDİ BUNU YAPIN: Hâlâ itemi takmayın. Tekrar aşağıdaki butona basın:");
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.62f, 1.0f));
                            if (ImGui::Button("2. Sabitleri Koru (Aynı - 2/2)##S1Coach3")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        } else if (m_wizard.itemToggleGuideStep == 4 && !m_scanner.scanning) {
                            if (m_scanner.hasUnknownSnapshot) {
                                ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.32f, 1.0f),
                                                   "ADIM 4/5 — ŞİMDİ OYUNA GEÇİN -> HP veren İTEMİ TAKIN -> Bota dönüp aşağıdaki butona basın!");
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.78f, 0.45f, 0.14f, 1.0f));
                                if (ImGui::Button("3. İtemi Taktım -> Değişenleri Bul##S1Coach4")) {
                                    m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Changed);
                                    StartNextScan();
                                }
                                ImGui::PopStyleColor();
                            } else if (!m_scanner.candidates.empty()) {
                                ImGui::TextWrapped("ADIM 4b — %zu aday kaldı. Oyunda 1 sn bekleyip aşağıdaki butona basın (100k altına indirir):", m_scanner.candidates.size());
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.62f, 1.0f));
                                if (ImGui::Button("Sabitleri Koru (Aynı)##S1Coach4b")) {
                                    m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                    StartNextScan();
                                }
                                ImGui::PopStyleColor();
                            }
                        } else if (m_wizard.itemToggleGuideStep == 5 && !m_scanner.scanning) {
                            ImGui::TextWrapped("ADIM 5/6 — HARİKA! %zu aday kaldı. Oyuna DOKUNMADAN 1 sn bekleyip aşağıdaki butona basın:", m_scanner.candidates.size());
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.64f, 0.32f, 1.0f));
                            if (ImGui::Button("4. 1 sn Bekledim -> Sabit Koru & Canlı İzle Başlat##S1Coach5")) {
                                m_wizard.autoStartStepWatchKind = 0;
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        } else if (m_wizard.itemToggleGuideStep == 6 && m_wizard.stepWatchActive) {
                            ImGui::TextColored(ImVec4(1.0f, 0.90f, 0.35f, 1.0f),
                                               "ADIM 6/6 — ŞİMDİ OYUNA GEÇİN -> İtemi 2-3 kez ÇIKAR / TAK yapın (her seferinde 1 sn bekleyin) -> Bota dönüp aşağıdaki butona basın!");
                            ImGui::BeginDisabled(m_wizard.stepWatchDroppedCount == 0);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.64f, 0.32f, 1.0f));
                            char coachWatchLbl[80]{};
                            std::snprintf(coachWatchLbl, sizeof(coachWatchLbl),
                                          "5. Tak-Çıkar Bitti -> Yakalananları Listele (%zu)##S1Coach6",
                                          m_wizard.stepWatchDroppedCount);
                            if (ImGui::Button(coachWatchLbl)) {
                                StopWizardStepWatch(true);
                            }
                            ImGui::PopStyleColor();
                            ImGui::EndDisabled();
                        } else if (m_wizard.itemToggleGuideStep == 7) {
                            ImGui::TextWrapped("TAMAMLANDI! Aşağıdaki listeden en üstteki adayları 'HP Seç' ile deneyip oyunda itemi tak-çıkar veya hasar alarak gerçek HP'yi onaylayın (%zu aday).", m_scanner.candidates.size());
                        }
                    }
                    ImGui::EndChild();
                    ImGui::PopStyleColor();
                    ImGui::Spacing();
                }

                if (m_scanner.scanning) {
                    float p = 0.0f;
                    if (m_scanner.totalBytesToScan > 0 &&
                        (m_scanner.phase == ScannerState::ScanPhase::ExactFirst ||
                         m_scanner.phase == ScannerState::ScanPhase::UnknownCapture ||
                         m_scanner.phase == ScannerState::ScanPhase::UnknownNext)) {
                        p = static_cast<float>(m_scanner.bytesScanned) / static_cast<float>(m_scanner.totalBytesToScan);
                    } else if (!m_scanner.candidates.empty()) {
                        p = static_cast<float>(m_scanner.candidateIdx) / static_cast<float>(m_scanner.candidates.size());
                    }
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S1ScanCancel", ImVec2(-1.0f, 0.0f))) {
                        m_scanner.scanning = false;
                        m_scanner.continuousDropMode = false;
                        m_scanner.phase = ScannerState::ScanPhase::Idle;
                    }
                    if (!m_scanner.statusMessage.empty()) {
                        ImGui::TextColored(ImVec4(0.45f, 0.88f, 0.98f, 1.0f), "%s", m_scanner.statusMessage.c_str());
                    }
                } else if (!m_scanner.hasScannedOnce) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.60f, 0.34f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.72f, 0.42f, 1.0f));
                    if (ImGui::Button("İtem Tak-Çıkar ile HP Bul (Adım Adım Rehber)##S1ItemCoachStart")) {
                        m_wizard.selectedHpAddress = 0;
                        m_scanner.valueTypeIdx = 2; // Oto (Hepsi + 2B)
                        ResetPointerScan();
                        m_wizard.itemToggleGuideStep = 1;
                        StartUnknownScan(memory);
                        if (!m_scanner.scanning) {
                            m_wizard.itemToggleGuideStep = 0;
                        }
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    static bool s_continuousIncludeEncrypted = false;
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.42f, 0.12f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.90f, 0.52f, 0.16f, 1.0f));
                    if (ImGui::Button("Sürekli Hasar Al -> Düşen HP Yakala##S1ContDrop")) {
                        m_wizard.selectedHpAddress = 0;
                        m_wizard.itemToggleGuideStep = 0;
                        ResetPointerScan();
                        StartContinuousDropScan(memory, s_continuousIncludeEncrypted);
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    ImGui::Checkbox("Şifreli/Değişen Dahil##S1ContEnc", &s_continuousIncludeEncrypted);

                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.28f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.36f, 1.0f));
                    if (ImGui::Button("1. HP İlk Tara##S1First")) {
                        m_wizard.selectedHpAddress = 0;
                        m_wizard.activePtrPreviewIdx = -1;
                        m_wizard.step1NewHpInput[0] = '\0';
                        m_wizard.broadScanTriedWritable = false;
                        m_wizard.autoStartStepWatchKind = -1;
                        m_offsets.localPlayer = 0;
                        m_offsets.playerChain.clear();
                        m_offsets.offHP = 0;
                        m_offsets.offMaxHP = 0;
                        m_playerBaseAddress = 0;
                        ResetPointerScan();
                        StartFirstScan(memory);
                        if (m_scanner.scanning) {
                            m_scanner.fastAlignedManual = !m_wizard.allowUnalignedScan;
                        }
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    if (ImGui::Button("Bilinmeyen İlk (Şifreli HP)##S1Unk")) {
                        m_wizard.selectedHpAddress = 0;
                        ResetPointerScan();
                        StartUnknownScan(memory);
                    }
                } else {
                    if (m_wizard.stepWatchActive && m_wizard.stepWatchKind == 0) {
                        const double watchSecs = static_cast<double>(GetTickCount64() - m_wizard.stepWatchStartMs) / 1000.0;
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.19f, 0.14f, 0.96f));
                        if (ImGui::BeginChild("S1LiveWatchPanel", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            ImGui::TextColored(
                                ImVec4(0.32f, 0.95f, 0.52f, 1.0f),
                                "CANLI HASAR İZLEME AKTİF (%.1fs) | İzlenen: %zu | Düşen: %zu | Düşüp Dolan: %zu | Elendi: %zu",
                                watchSecs,
                                m_wizard.stepWatchTracks.size(),
                                m_wizard.stepWatchDroppedCount,
                                m_wizard.stepWatchRecoveredCount,
                                m_wizard.stepWatchEliminatedCount);
                            ImGui::TextWrapped(
                                m_scanner.encryptedScanMode
                                    ? "Oyuna geçip itemi 2-3 kez Tak-Çıkar yapın (veya 1 hasar alın); sadece değişenler yakalanır, sonra 'Yakalananları Listele'ye basın."
                                    : "Oyuna geçip 1 kez hasar alın veya HP itemini tak-çıkar yapın. Düşen/Değişen >= 1 olunca 'Yakalananları Listele'ye basın.");
                            ImGui::BeginDisabled(m_wizard.stepWatchDroppedCount == 0);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.62f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.74f, 0.38f, 1.0f));
                            char listLbl[64]{};
                            std::snprintf(listLbl, sizeof(listLbl), "Yakalananları Listele (%zu)##S1WatchApply", m_wizard.stepWatchDroppedCount);
                            if (ImGui::Button(listLbl)) {
                                StopWizardStepWatch(true);
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::EndDisabled();
                            ImGui::SameLine();
                            if (ImGui::Button("Durdur##S1WatchStop")) {
                                StopWizardStepWatch(false);
                            }
                            if (watchSecs >= 4.0 && m_wizard.stepWatchDroppedCount == 0) {
                                ImGui::Spacing();
                                ImGui::TextColored(
                                    ImVec4(1.0f, 0.72f, 0.22f, 1.0f),
                                    "UYARI: %.0f sn geçti ama bu %zu adreste HİÇ düşüş yok! Gerçek HP 1B/2B hizasız, UInt16, küsuratlı Float veya şifreli olabilir.",
                                    watchSecs,
                                    m_wizard.stepWatchTracks.size());
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.74f, 0.45f, 0.12f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.56f, 0.18f, 1.0f));
                                const char* broadLbl = !m_wizard.broadScanTriedWritable
                                    ? "Geniş Tarama (1B/2B + UInt16 + Float) & İzle##S1BroadWatch"
                                    : "Tam Bellek (Salt Okunur Dahil) Geniş Tara & İzle##S1BroadWatch";
                                if (ImGui::Button(broadLbl)) {
                                    StopWizardStepWatch(false);
                                    m_wizard.allowUnalignedScan = true;
                                    m_scanner.valueTypeIdx = 2; // Oto (Hepsi + 2B)
                                    m_scanner.floatTolerance = std::max(m_scanner.floatTolerance, 0.6f);
                                    m_scanner.writableOnly = m_wizard.broadScanTriedWritable ? false : true;
                                    m_wizard.broadScanTriedWritable = true;
                                    m_wizard.autoStartStepWatchKind = 0;
                                    StartFirstScan(memory);
                                    if (m_scanner.scanning) {
                                        m_scanner.fastAlignedManual = false;
                                    }
                                }
                                ImGui::PopStyleColor(2);
                                ImGui::SameLine();
                                if (ImGui::Button("Şifreli HP -> Bilinmeyen İlk##S1WatchUnk")) {
                                    StopWizardStepWatch(false);
                                    m_wizard.selectedHpAddress = 0;
                                    ResetPointerScan();
                                    StartUnknownScan(memory);
                                }
                            }
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();
                    } else if (!m_scanner.hasUnknownSnapshot && !m_scanner.candidates.empty() &&
                               m_scanner.candidates.size() <= 100000u) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.58f, 0.28f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                        const char* liveWatchBtnLbl = m_scanner.encryptedScanMode
                            ? "Canlı Değişim İzle (Önerilen: İtem Tak-Çıkar / Hasar Al)##S1LiveWatch"
                            : "Canlı Hasar İzle (Önerilen: Oyuna Geç -> 1 Hasar Al)##S1LiveWatch";
                        if (ImGui::Button(liveWatchBtnLbl)) {
                            StartWizardStepWatch(0, GetTickCount64());
                        }
                        ImGui::PopStyleColor(2);
                        ImGui::SameLine();
                        if (ImGui::Button("Şifreli HP (Bilinmeyen İlk)##S1UnkInline")) {
                            m_wizard.selectedHpAddress = 0;
                            ResetPointerScan();
                            StartUnknownScan(memory);
                        }
                        ImGui::SameLine();
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.76f, 0.42f, 0.12f, 1.0f));
                        if (ImGui::Button("Sürekli Hasar Al -> Düşen HP (Oto)##S1ContInline")) {
                            m_wizard.selectedHpAddress = 0;
                            ResetPointerScan();
                            StartContinuousDropScan(memory, false);
                        }
                        ImGui::PopStyleColor();
                    } else if (m_scanner.hasUnknownSnapshot) {
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.12f, 0.16f, 0.24f, 0.96f));
                        if (ImGui::BeginChild("S1UnknownGuidePanel", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            ImGui::TextColored(ImVec4(0.40f, 0.88f, 1.0f, 1.0f),
                                               "ŞİFRELİ / GİZLİ HP TARAMASI AKTİF (%.1f MB | %zu blok%s)",
                                               static_cast<double>(m_scanner.unknownSnapshotBytes) / (1024.0 * 1024.0),
                                               m_scanner.unknownSnapshot.size(),
                                               m_scanner.unknownSkippedRegions > 0 ? " | büyük tamponlar atlandı" : "");
                            ImGui::TextWrapped(
                                "1) Hasar almadan 1-2 kez 'Aynı (Oynakları Ele)' basın.  2) Sonra 1 hasar alıp 'Azaldı' veya şifreliyse 'Değişti (Şifreli)' basın!");
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.54f, 0.58f, 1.0f));
                            if (ImGui::Button("1. Aynı (Oynakları Ele)##S1UnkPrune")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                            ImGui::SameLine();
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.46f, 0.78f, 1.0f));
                            if (ImGui::Button("2a. Hasar Aldım -> Azaldı##S1UnkDec")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Decreased);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                            ImGui::SameLine();
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.44f, 0.14f, 1.0f));
                            if (ImGui::Button("2b. Hasar Aldım -> Değişti (Şifreli)##S1UnkChg")) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Changed);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor();
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();
                    }

                    if (!m_wizard.stepWatchActive) {
                        if (m_scanner.initialTargetU32 > 0u) {
                            char belowLabel[64]{};
                            std::snprintf(belowLabel, sizeof(belowLabel), "2. Hasar Aldım (< %u)##S1Below", m_scanner.initialTargetU32);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.46f, 0.78f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.56f, 0.90f, 1.0f));
                            if (ImGui::Button(belowLabel)) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::BelowTarget);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::SameLine();
                        }
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.54f, 0.58f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.66f, 0.72f, 1.0f));
                        if (ImGui::Button("3a. Doluyor (Arttı)##S1Inc")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Increased);
                            StartNextScan();
                        }
                        ImGui::PopStyleColor(2);
                        if (m_scanner.initialTargetInput[0] != '\0') {
                            ImGui::SameLine();
                            char fullLabel[96]{};
                            std::snprintf(fullLabel, sizeof(fullLabel), "3b. Tekrar Full Oldu (== %s)##S1BackFull", m_scanner.initialTargetInput);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.38f, 1.0f));
                            if (ImGui::Button(fullLabel)) {
                                CopyStringToBuffer(m_scanner.initialTargetInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                        }

                        if (ImGui::Button("Azaldı##S1Dec")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Decreased);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("Değişti##S1Chg")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Changed);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        if (ImGui::Button("Aynı##S1Unchg")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Unchanged);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        ImGui::BeginDisabled(!m_scanner.HasUndoHistory());
                        if (ImGui::Button("Geri Al##S1Undo")) {
                            RestorePreviousScan();
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                        if (ImGui::Button("Sıfırla##S1Reset")) {
                            ResetScan();
                            m_wizard.selectedHpAddress = 0;
                            m_wizard.step1NewHpInput[0] = '\0';
                            ResetPointerScan();
                        }

                        ImGui::PushItemWidth(100.0f);
                        ImGui::InputTextWithHint("Yeni HP (Ops.)##S1NewVal", "Sabitse yaz...", m_wizard.step1NewHpInput, sizeof(m_wizard.step1NewHpInput));
                        ImGui::PopItemWidth();
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Yeni HP ile Daralt##S1NextExact")) {
                            if (Metin2::TrimCopy(m_wizard.step1NewHpInput).empty()) {
                                m_scanner.statusMessage = "Sürekli doluyorsa 'Canlı Hasar İzle' veya '2. Hasar Aldım (<)' butonlarını kullanın!";
                            } else {
                                CopyStringToBuffer(m_wizard.step1NewHpInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                        }
                    }
                }

                // Tek aday kaldiysa sadece SABIT ve mantikliysa otomatik sec; oynaksa UYAR
                bool singleIsVolatileWarning = false;
                uint64_t singleScalarWarning = 0;
                if (!m_scanner.scanning && !m_scanner.hasUnknownSnapshot && m_scanner.candidates.size() == 1) {
                    const auto& only = m_scanner.candidates[0];
                    const auto dt = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                        ? only.detectedType
                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                    const bool isVol = (!m_scanner.candVolatileFlags.empty() && m_scanner.candVolatileFlags[0] != 0);
                    const uint64_t liveScalar = M2BotLogic::ExtractCandidateScalar(only, dt);
                    const bool absurdVal = !m_scanner.encryptedScanMode && (
                        (liveScalar == 0ULL) ||
                        (liveScalar > 200000000ULL) ||
                        (m_scanner.initialTargetU32 > 0u &&
                         liveScalar > static_cast<uint64_t>(std::max<uint32_t>(m_scanner.initialTargetU32 * 3u, m_scanner.initialTargetU32 + 5000u))));
                    if (isVol || absurdVal) {
                        singleIsVolatileWarning = true;
                        singleScalarWarning = liveScalar;
                        if (m_wizard.selectedHpAddress == only.address && m_offsets.localPlayer == 0) {
                            m_wizard.selectedHpAddress = 0;
                        }
                    } else if (m_wizard.selectedHpAddress == 0) {
                        m_wizard.selectedHpAddress = only.address;
                        m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(dt);
                        SyncOffsetBuffersFromConfig();
                        CopyStringToBuffer(Metin2::FormatHex(only.address), m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
                    }
                }

                if (singleIsVolatileWarning) {
                    ImGui::TextColored(
                        ImVec4(0.98f, 0.35f, 0.28f, 1.0f),
                        "UYARI: Kalan son aday OYNAK / YANLIŞ (%llu)! 'Geri Al' basıp 'Hasar Aldım (<)' -> 'Doluyor (Arttı)' veya 'Tekrar Full Oldu' kullanın.",
                        static_cast<unsigned long long>(singleScalarWarning));
                }

                if (!m_scanner.statusMessage.empty()) {
                    ImGui::TextColored(
                        m_scanner.lastNarrowEmpty ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f) : ImVec4(0.45f, 0.85f, 0.95f, 1.0f),
                        "%s",
                        m_scanner.statusMessage.c_str());
                }

                if (!m_scanner.candidates.empty() && !m_scanner.scanning) {
                    ImGui::TextDisabled("Bulunan HP Adayı: %zu (1-10 kalana kadar daraltın, sonra Sabit/Doluyor olana 'HP Seç' deyin)",
                                        m_scanner.candidates.size());
                    if (m_scanner.candidates.size() <= 500 && !m_scanner.candVolatileFlags.empty()) {
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Oynakları Temizle##S1PruneVol")) {
                            m_scanner.PushUndoSnapshot();
                            const size_t limP = std::min(m_scanner.candidates.size(), m_scanner.candVolatileFlags.size());
                            std::vector<M2BotLogic::ScanCandidate> cleanList;
                            cleanList.reserve(m_scanner.candidates.size());
                            for (size_t k = 0; k < m_scanner.candidates.size(); ++k) {
                                const bool vol = (k < limP && m_scanner.candVolatileFlags[k] != 0);
                                if (!vol) {
                                    cleanList.push_back(m_scanner.candidates[k]);
                                }
                            }
                            if (!cleanList.empty()) {
                                m_scanner.candidates = std::move(cleanList);
                                m_scanner.ClearCandidateLiveStats();
                            }
                        }
                    }
                    if (m_scanner.candidates.size() > 1u && m_scanner.candidates.size() <= 100u) {
                        ImGui::TextColored(
                            ImVec4(0.95f, 0.85f, 0.40f, 1.0f),
                            "İpucu: Listede birden fazla aynı değer varsa oyuna geçip 1 hasar alın; 'HASAR!' yazan gerçek HP'dir.");
                    }
                    if (ImGui::BeginTable("WizStep1HpTable", 5,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 114.0f))) {
                        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 92.0f);
                        ImGui::TableSetupColumn("Canlı Değer", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Tip", ImGuiTableColumnFlags_WidthFixed, 58.0f);
                        ImGui::TableSetupColumn("Durum", ImGuiTableColumnFlags_WidthFixed, 102.0f);
                        ImGui::TableSetupColumn("Seç", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                        ImGui::TableHeadersRow();

                        const size_t lim = std::min<size_t>(m_scanner.candidates.size(), 80);
                        for (size_t i = 0; i < lim; ++i) {
                            const auto& c = m_scanner.candidates[i];
                            const auto dispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                                ? c.detectedType
                                : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                            const bool isVol = (i < m_scanner.candVolatileFlags.size() && m_scanner.candVolatileFlags[i] != 0);
                            const bool sawDrop = (i < m_scanner.candSawDrop.size() && m_scanner.candSawDrop[i] != 0);
                            const uint32_t minSeen = (i < m_scanner.candMinLiveU32.size()) ? m_scanner.candMinLiveU32[i] : 0u;
                            const double minSeenNum = (i < m_scanner.candMinLiveNum.size()) ? m_scanner.candMinLiveNum[i] : 0.0;
                            const int8_t dir = (i < m_scanner.candPrevDir.size()) ? m_scanner.candPrevDir[i] : 0;
                            ImGui::PushID(21000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("0x%llX", static_cast<unsigned long long>(c.address));
                            ImGui::TableSetColumnIndex(1);
                            if (m_scanner.encryptedScanMode) {
                                ImGui::Text("%u (0x%08X)", c.rawUInt32, c.rawUInt32);
                            } else if (dispType == M2BotLogic::ScanValueType::UInt32) {
                                ImGui::Text("%u", c.rawUInt32);
                            } else if (dispType == M2BotLogic::ScanValueType::AsciiText) {
                                ImGui::Text("\"%u\"", c.rawUInt32);
                            } else if (dispType == M2BotLogic::ScanValueType::UInt16) {
                                ImGui::Text("%u", c.rawUInt32 & 0xFFFFu);
                            } else if (dispType == M2BotLogic::ScanValueType::Float64) {
                                ImGui::Text(std::abs(c.rawDouble) < 10.0 ? "%.3f" : "%.1f", c.rawDouble);
                            } else {
                                ImGui::Text(std::abs(c.rawFloat) < 10.0f ? "%.3f" : "%.1f", c.rawFloat);
                            }
                            ImGui::TableSetColumnIndex(2);
                            ImGui::TextUnformatted(
                                dispType == M2BotLogic::ScanValueType::UInt32 ? "UInt32"
                                : (dispType == M2BotLogic::ScanValueType::AsciiText ? "ASCII"
                                : (dispType == M2BotLogic::ScanValueType::UInt16 ? "UInt16"
                                : (dispType == M2BotLogic::ScanValueType::Float64 ? "Float64" : "Float32"))));
                            ImGui::TableSetColumnIndex(3);
                            if (isVol) {
                                ImGui::TextColored(ImVec4(0.98f, 0.35f, 0.28f, 1.0f), "OYNAK!");
                            } else if (sawDrop) {
                                if (m_scanner.encryptedScanMode) {
                                    ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "DEĞİŞTİ!");
                                } else if ((dispType == M2BotLogic::ScanValueType::Float32 ||
                                            dispType == M2BotLogic::ScanValueType::Float64) &&
                                           minSeenNum > 0.0 && minSeenNum < 10.0) {
                                    ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "HASAR! (%.3f)", minSeenNum);
                                } else {
                                    ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "HASAR! (%u)", minSeen);
                                }
                            } else if (dir > 0) {
                                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Doluyor");
                            } else if (dir < 0) {
                                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.28f, 1.0f), "Düşüyor");
                            } else {
                                ImGui::TextColored(ImVec4(0.75f, 0.85f, 0.80f, 1.0f), "Sabit");
                            }
                            ImGui::TableSetColumnIndex(4);
                            const bool sel = (m_wizard.selectedHpAddress == c.address);
                            if (sel) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                            }
                            if (ImGui::SmallButton(sel ? "Seçili *" : "HP Seç")) {
                                m_wizard.selectedHpAddress = c.address;
                                m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(dispType);
                                m_offsets.localPlayer = 0;
                                m_offsets.playerChain.clear();
                                m_offsets.offHP = 0;
                                m_offsets.offMaxHP = 0;
                                m_playerBaseAddress = 0;
                                m_wizard.activePtrPreviewIdx = -1;
                                m_wizard.s1PtrTrackedKey = 0;
                                m_wizard.s1PtrSawDrop = false;
                                ResetPointerScan();
                                SyncOffsetBuffersFromConfig();
                                CopyStringToBuffer(Metin2::FormatHex(c.address), m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
                                AddLog("[SEÇİM] HP adresi seçildi: " + FormatCandidateBrief(c));
                            }
                            if (sel) {
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                if (m_wizard.selectedHpAddress != 0) {
                    ImGui::Separator();
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "1B) Seçilen HP Adresi: 0x%llX",
                                       static_cast<unsigned long long>(m_wizard.selectedHpAddress));
                    ImGui::SameLine();
                    if (!m_wizard.hpProbeReadable) {
                        ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.25f, 1.0f), "[Okunamıyor!]");
                    } else if (m_wizard.hpProbeVolatile) {
                        ImGui::TextColored(ImVec4(1.0f, 0.38f, 0.28f, 1.0f),
                                           "[Canlı Değer: %u - UYARI: OYNAK / YANLIŞ ADRES OLABİLİR!]",
                                           m_wizard.hpProbeLiveVal);
                    } else {
                        ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                           "[Canlı Değer: %u - Sabit]",
                                           m_wizard.hpProbeLiveVal);
                    }

                    const char* depthItems[] = { "1 Seviye", "2 Seviye", "3 Seviye", "4 Seviye", "5 Seviye" };
                    int depthIdx = std::clamp(m_ptrScanner.maxDepth - 1, 0, 4);
                    ImGui::PushItemWidth(105.0f);
                    if (ImGui::Combo("Pointer Derinliği##S1Depth", &depthIdx, depthItems, 5)) {
                        m_ptrScanner.maxDepth = depthIdx + 1;
                    }
                    ImGui::PopItemWidth();
                    ImGui::SameLine();
                    ImGui::Checkbox("DLL Kökleri##S1Dll", &m_ptrScanner.includeGameDlls);

                    if (m_ptrScanner.scanning) {
                        const float p = (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability)
                            ? static_cast<float>(m_ptrScanner.verifySampleCount) / 5.0f
                            : (m_ptrScanner.totalBytes > 0
                                ? static_cast<float>(m_ptrScanner.bytesScanned) / static_cast<float>(m_ptrScanner.totalBytes)
                                : 0.0f);
                        ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                        ImGui::SameLine();
                        if (ImGui::Button("İptal##S1PtrCancel", ImVec2(-1.0f, 0.0f))) {
                            ResetPointerScan();
                        }
                    } else {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.52f, 0.30f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.65f, 0.38f, 1.0f));
                        if (ImGui::Button("HP İçin Kalıcı Pointer Bul##S1PtrFind")) {
                            m_wizard.autoPipelineActive = false;
                            StartPointerScan(memory, m_wizard.selectedHpAddress, 0);
                        }
                        ImGui::PopStyleColor(2);
                    }

                    if (!m_ptrScanner.statusMessage.empty()) {
                        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_ptrScanner.statusMessage.c_str());
                    }

                    if (!m_ptrScanner.scanning && !m_ptrScanner.results.empty()) {
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.11f, 0.16f, 0.95f));
                        if (ImGui::BeginChild("S1LiveVerifyBox", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            if (m_telemetry.hpValid && m_offsets.localPlayer != 0) {
                                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                                   "CANLI OKUNAN HP (Pointer): %u",
                                                   m_telemetry.currentHP);
                                if (m_wizard.s1PtrSawDrop) {
                                    ImGui::TextColored(
                                        ImVec4(0.28f, 1.0f, 0.45f, 1.0f),
                                        "[DOĞRULANDI] Hasar algılandı (%u -> %u)! Bu gerçek canlı HP!",
                                        m_wizard.s1PtrInitialHp,
                                        m_wizard.s1PtrMinHp);
                                } else {
                                    ImGui::TextColored(
                                        ImVec4(1.0f, 0.72f, 0.22f, 1.0f),
                                        "[TEST EDİN] Oyunda hasar alın! Şu an %u sabit — hasar alınca azalmıyorsa SAHTE / MaxHP kopyasıdır!",
                                        m_telemetry.currentHP);
                                }
                            } else {
                                ImGui::TextColored(ImVec4(1.0f, 0.50f, 0.25f, 1.0f),
                                                   "CANLI OKUNAN HP: Okunamadı / 0 (Sonraki zinciri deneyin)");
                            }
                            if (m_wizard.activePtrPreviewIdx >= 0 &&
                                static_cast<size_t>(m_wizard.activePtrPreviewIdx) < m_ptrScanner.results.size()) {
                                const auto& cur = m_ptrScanner.results[static_cast<size_t>(m_wizard.activePtrPreviewIdx)];
                                ImGui::TextDisabled("(%s | LP: %s0x%llX + 0x%llX)",
                                                    (cur.verified && cur.baseStable && cur.valueStable) ? "SABİT" : "TEST",
                                                    cur.moduleName.empty() ? "" : (cur.moduleName + "+").c_str(),
                                                    static_cast<unsigned long long>(cur.moduleRva),
                                                    static_cast<unsigned long long>(cur.structOffset));
                            }
                            ImGui::TextWrapped(
                                "Hasar alınca yukarıdaki CANLI OKUNAN HP düşüyorsa aşağıdaki yeşil 'Onayla' butonuna basın; düşmüyorsa sonraki adayı deneyin.");
                            if (ImGui::Button("Yanlış -> Sonraki Zinciri Dene##S1NextPtr")) {
                                TryNextWizardPointerChain(memory, 0, false);
                            }
                            if (m_scanner.candidates.size() > 1u) {
                                ImGui::SameLine();
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.68f, 0.42f, 0.12f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.80f, 0.50f, 0.16f, 1.0f));
                                if (ImGui::Button("Bu Değer Azalmıyor -> Sonraki HP Adayını Dene##S1NextCand")) {
                                    size_t curIdx = 0;
                                    for (size_t k = 0; k < m_scanner.candidates.size(); ++k) {
                                        if (m_scanner.candidates[k].address == m_wizard.selectedHpAddress) {
                                            curIdx = k;
                                            break;
                                        }
                                    }
                                    const size_t nextIdx = (curIdx + 1u) % m_scanner.candidates.size();
                                    const auto& nxt = m_scanner.candidates[nextIdx];
                                    const auto nDt = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                                        ? nxt.detectedType
                                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                                    m_wizard.selectedHpAddress = nxt.address;
                                    m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(nDt);
                                    m_offsets.localPlayer = 0;
                                    m_offsets.playerChain.clear();
                                    m_offsets.offHP = 0;
                                    m_offsets.offMaxHP = 0;
                                    m_playerBaseAddress = 0;
                                    m_wizard.activePtrPreviewIdx = -1;
                                    m_wizard.s1PtrTrackedKey = 0;
                                    m_wizard.s1PtrSawDrop = false;
                                    SyncOffsetBuffersFromConfig();
                                    CopyStringToBuffer(Metin2::FormatHex(nxt.address), m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
                                    m_wizard.autoPipelineActive = false;
                                    StartPointerScan(memory, nxt.address, 0);
                                }
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PushItemWidth(90.0f);
                            ImGui::InputText("MaxHP (Ops.)##S1MaxHpIn", m_wizard.step1MaxHpInput, sizeof(m_wizard.step1MaxHpInput));
                            ImGui::PopItemWidth();
                            ImGui::SameLine();
                            if (ImGui::Button("MaxHP Bağla##S1BindMaxHp")) {
                                CheckAndBindStep1MaxHp(memory);
                            }
                            if (m_offsets.offMaxHP != 0) {
                                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                                   "MaxHP Bağlı: %u (+0x%llX)",
                                                   m_telemetry.maxHP,
                                                   static_cast<unsigned long long>(m_offsets.offMaxHP));
                            }
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();

                        if (ImGui::BeginTable("WizStep1PtrTable", 4,
                                ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                                ImVec2(0.0f, 92.0f))) {
                            ImGui::TableSetupColumn("Kök + RVA", ImGuiTableColumnFlags_WidthFixed, 118.0f);
                            ImGui::TableSetupColumn("Zincir", ImGuiTableColumnFlags_WidthStretch);
                            ImGui::TableSetupColumn("Durum / Canlı", ImGuiTableColumnFlags_WidthFixed, 105.0f);
                            ImGui::TableSetupColumn("Dene", ImGuiTableColumnFlags_WidthFixed, 68.0f);
                            ImGui::TableHeadersRow();

                            const size_t pLim = std::min<size_t>(m_ptrScanner.results.size(), 40);
                            for (size_t i = 0; i < pLim; ++i) {
                                const auto& res = m_ptrScanner.results[i];
                                const bool active = (m_wizard.activePtrPreviewIdx == static_cast<int>(i));
                                const bool stable = (res.verified && res.baseStable && res.valueStable);
                                ImGui::PushID(31000 + static_cast<int>(i));
                                ImGui::TableNextRow();
                                ImGui::TableSetColumnIndex(0);
                                ImGui::Text("%s0x%llX",
                                            res.moduleName.empty() ? "" : (res.moduleName + "+").c_str(),
                                            static_cast<unsigned long long>(res.moduleRva));
                                ImGui::TableSetColumnIndex(1);
                                const std::string ch = Metin2::FormatPointerChain(res.chainOffsets);
                                ImGui::Text("%s (+0x%llX)",
                                            ch.empty() ? "(Doğrudan)" : ch.c_str(),
                                            static_cast<unsigned long long>(res.structOffset));
                                ImGui::TableSetColumnIndex(2);
                                ImGui::TextColored(
                                    stable ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f) : ImVec4(1.0f, 0.72f, 0.25f, 1.0f),
                                    "%s (%u)",
                                    stable ? "SABİT" : "TEST",
                                    res.liveUInt32);
                                ImGui::TableSetColumnIndex(3);
                                if (active) {
                                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                                }
                                if (ImGui::SmallButton(active ? "Aktif *" : "Dene")) {
                                    m_wizard.activePtrPreviewIdx = static_cast<int>(i);
                                    m_offsets.offMaxHP = 0;
                                    ApplyPointerChainAsLocalPlayer(memory, res);
                                }
                                if (active) {
                                    ImGui::PopStyleColor(2);
                                }
                                ImGui::PopID();
                            }
                            ImGui::EndTable();
                        }
                    }

                    if (!m_wizard.statusMessage.empty()) {
                        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_wizard.statusMessage.c_str());
                    }

                    const bool canConfirmStep1 =
                        (m_offsets.localPlayer != 0 && m_offsets.offHP != 0 && m_telemetry.hpValid);
                    ImGui::Spacing();
                    ImGui::BeginDisabled(!canConfirmStep1 || isScanningAny);
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.28f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                    if (ImGui::Button("Canlı HP Doğru -> Onayla ve Adım 2'ye (SP) Geç##ConfirmStep1", ImVec2(-1.0f, 0.0f))) {
                        m_wizard.step1HpConfirmed = true;
                        m_wizard.wizardStage = 2;
                        m_wizard.activePtrPreviewIdx = -1;
                        m_wizard.statusMessage.clear();
                        ResetScan();
                        ResetPointerScan();
                        AddLog("Adım 1 (HP) kullanıcı tarafından doğrulandı. Adım 2 (SP) açıldı.");
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::EndDisabled();
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        // =========================================================================
        // ADIM 2: SP / Mana Bul (Adim 1 onaylanmadan KILITLI)
        // =========================================================================
        if (m_wizard.wizardStage < 2) {
            drawLockedStepCard("Adım 2 / 4: SP (Mana) Bul", "KİLİTLİ: Önce Adım 1 (HP) bulunup onaylanmalıdır.");
        } else if (m_wizard.step2SpConfirmed) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.17f, 0.12f, 0.88f));
            if (ImGui::BeginChild("WizStep2DoneCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                if (m_offsets.offMP != 0) {
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "[TAMAM] Adım 2: SP Doğrulandı | Canlı SP: %u | OffMP: +0x%llX",
                                       m_telemetry.currentMP,
                                       static_cast<unsigned long long>(m_offsets.offMP));
                } else {
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "[TAMAM] Adım 2: SP Atlandı");
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Adım 2'yi Düzenle##EditStep2")) {
                    m_wizard.step2SpConfirmed = false;
                    m_wizard.step3XyConfirmed = false;
                    m_wizard.wizardStage = 2;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep2ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 2 / 4: SP (Mana) Bul");
                ImGui::TextWrapped(
                    "Sürekli yenileniyorsa sayı yazmaya gerek yok:  1) Full SP'deyken '1. SP İlk Tara' basın.  2) 1 skill atıp '2. Skill Attım (<)' basın.  3) SP dolarken '3a. Doluyor (Arttı)' veya full olunca '3b. Tekrar Full Oldu' basın!");

                ImGui::PushItemWidth(100.0f);
                ImGui::InputText("Başlangıç SP##S2Val", m_wizard.spManualInput, sizeof(m_wizard.spManualInput));
                ImGui::PopItemWidth();
                ImGui::SameLine();
                ImGui::PushItemWidth(152.0f);
                ImGui::Combo("Tip##S2Type", &m_scanner.valueTypeIdx, typeItems, 7);
                ImGui::PopItemWidth();
                if (!m_scanner.hasScannedOnce) {
                    ImGui::SameLine();
                    ImGui::Checkbox("Hızasız (1B/2B)##S2Unaligned", &m_wizard.allowUnalignedScan);
                    if (m_scanner.valueTypeIdx == 1 || m_scanner.valueTypeIdx == 4) {
                        ImGui::PushItemWidth(130.0f);
                        ImGui::SliderFloat("Tolerans##S2Tol", &m_scanner.floatTolerance, 0.0f, 5.0f, "%.2f");
                        ImGui::PopItemWidth();
                    }
                }

                if (m_scanner.scanning) {
                    float p = (m_scanner.totalBytesToScan > 0 &&
                               m_scanner.phase == ScannerState::ScanPhase::ExactFirst)
                        ? static_cast<float>(m_scanner.bytesScanned) / static_cast<float>(m_scanner.totalBytesToScan)
                        : (!m_scanner.candidates.empty()
                            ? static_cast<float>(m_scanner.candidateIdx) / static_cast<float>(m_scanner.candidates.size())
                            : 0.0f);
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S2ScanCancel", ImVec2(-1.0f, 0.0f))) {
                        m_scanner.scanning = false;
                        m_scanner.phase = ScannerState::ScanPhase::Idle;
                    }
                } else if (!m_scanner.hasScannedOnce) {
                    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.48f, 0.78f, 1.0f));
                    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.58f, 0.90f, 1.0f));
                    if (ImGui::Button("1. SP İlk Tara##S2First")) {
                        CopyStringToBuffer(m_wizard.spManualInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                        m_wizard.selectedSpAddress = 0;
                        m_wizard.activePtrPreviewIdx = -1;
                        m_wizard.step2NewSpInput[0] = '\0';
                        m_wizard.broadScanTriedWritable = false;
                        m_wizard.autoStartStepWatchKind = -1;
                        m_offsets.manaBase = 0;
                        m_offsets.manaChain.clear();
                        m_offsets.offMP = 0;
                        m_offsets.offMaxMP = 0;
                        m_manaBaseAddress = 0;
                        ResetPointerScan();
                        StartFirstScan(memory);
                        if (m_scanner.scanning) {
                            m_scanner.fastAlignedManual = !m_wizard.allowUnalignedScan;
                        }
                    }
                    ImGui::PopStyleColor(2);
                    ImGui::SameLine();
                    if (ImGui::Button("Bilinmeyen İlk (Şifreli SP)##S2Unk")) {
                        m_wizard.selectedSpAddress = 0;
                        ResetPointerScan();
                        StartUnknownScan(memory);
                    }
                } else {
                    if (m_wizard.stepWatchActive && m_wizard.stepWatchKind == 1) {
                        const double watchSecs = static_cast<double>(GetTickCount64() - m_wizard.stepWatchStartMs) / 1000.0;
                        ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.08f, 0.19f, 0.14f, 0.96f));
                        if (ImGui::BeginChild("S2LiveWatchPanel", ImVec2(0.0f, 0.0f),
                                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                            ImGui::TextColored(
                                ImVec4(0.32f, 0.95f, 0.52f, 1.0f),
                                "CANLI SP İZLEME AKTİF (%.1fs) | İzlenen: %zu | Düşen: %zu | Düşüp Dolan: %zu | Elendi: %zu",
                                watchSecs,
                                m_wizard.stepWatchTracks.size(),
                                m_wizard.stepWatchDroppedCount,
                                m_wizard.stepWatchRecoveredCount,
                                m_wizard.stepWatchEliminatedCount);
                            ImGui::TextWrapped(
                                "Oyuna geçip 1 skill atın (SP hızlıca geri dolsa bile yakalanır). Düşen >= 1 olunca 'Yakalananları Listele'ye basın.");
                            ImGui::BeginDisabled(m_wizard.stepWatchDroppedCount == 0);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.62f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.74f, 0.38f, 1.0f));
                            char listSpLbl[64]{};
                            std::snprintf(listSpLbl, sizeof(listSpLbl), "Yakalananları Listele (%zu)##S2WatchApply", m_wizard.stepWatchDroppedCount);
                            if (ImGui::Button(listSpLbl)) {
                                StopWizardStepWatch(true);
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::EndDisabled();
                            ImGui::SameLine();
                            if (ImGui::Button("Durdur##S2WatchStop")) {
                                StopWizardStepWatch(false);
                            }
                            if (watchSecs >= 4.0 && m_wizard.stepWatchDroppedCount == 0) {
                                ImGui::Spacing();
                                ImGui::TextColored(
                                    ImVec4(1.0f, 0.72f, 0.22f, 1.0f),
                                    "UYARI: %.0f sn geçti ama bu %zu adreste HİÇ düşüş yok! Gerçek SP 1B/2B hizasız, UInt16, küsuratlı Float veya şifreli olabilir.",
                                    watchSecs,
                                    m_wizard.stepWatchTracks.size());
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.74f, 0.45f, 0.12f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.88f, 0.56f, 0.18f, 1.0f));
                                const char* broadSpLbl = !m_wizard.broadScanTriedWritable
                                    ? "Geniş Tarama (1B/2B + UInt16 + Float) & İzle##S2BroadWatch"
                                    : "Tam Bellek (Salt Okunur Dahil) Geniş Tara & İzle##S2BroadWatch";
                                if (ImGui::Button(broadSpLbl)) {
                                    StopWizardStepWatch(false);
                                    CopyStringToBuffer(m_wizard.spManualInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                    m_wizard.allowUnalignedScan = true;
                                    m_scanner.valueTypeIdx = 2; // Oto (Hepsi + 2B)
                                    m_scanner.floatTolerance = std::max(m_scanner.floatTolerance, 0.6f);
                                    m_scanner.writableOnly = m_wizard.broadScanTriedWritable ? false : true;
                                    m_wizard.broadScanTriedWritable = true;
                                    m_wizard.autoStartStepWatchKind = 1;
                                    StartFirstScan(memory);
                                    if (m_scanner.scanning) {
                                        m_scanner.fastAlignedManual = false;
                                    }
                                }
                                ImGui::PopStyleColor(2);
                                ImGui::SameLine();
                                if (ImGui::Button("Şifreli SP -> Bilinmeyen İlk##S2WatchUnk")) {
                                    StopWizardStepWatch(false);
                                    m_wizard.selectedSpAddress = 0;
                                    ResetPointerScan();
                                    StartUnknownScan(memory);
                                }
                            }
                        }
                        ImGui::EndChild();
                        ImGui::PopStyleColor();
                    } else if (!m_scanner.hasUnknownSnapshot && !m_scanner.candidates.empty() &&
                               m_scanner.candidates.size() <= 100000u) {
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.58f, 0.28f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                        if (ImGui::Button("Canlı Skill İzle (Önerilen: Oyuna Geç -> 1 Skill At)##S2LiveWatch")) {
                            StartWizardStepWatch(1, GetTickCount64());
                        }
                        ImGui::PopStyleColor(2);
                    }

                    if (!m_wizard.stepWatchActive) {
                        if (m_scanner.initialTargetU32 > 0u) {
                            char belowSpLabel[64]{};
                            std::snprintf(belowSpLabel, sizeof(belowSpLabel), "2. Skill Attım (< %u)##S2Below", m_scanner.initialTargetU32);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.46f, 0.78f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.56f, 0.90f, 1.0f));
                            if (ImGui::Button(belowSpLabel)) {
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::BelowTarget);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                            ImGui::SameLine();
                        }
                        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.54f, 0.58f, 1.0f));
                        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.66f, 0.72f, 1.0f));
                        if (ImGui::Button("3a. SP Doluyor (Arttı)##S2Inc")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Increased);
                            StartNextScan();
                        }
                        ImGui::PopStyleColor(2);
                        if (m_scanner.initialTargetInput[0] != '\0') {
                            ImGui::SameLine();
                            char fullSpLabel[96]{};
                            std::snprintf(fullSpLabel, sizeof(fullSpLabel), "3b. Tekrar Full Oldu (== %s)##S2BackFull", m_scanner.initialTargetInput);
                            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.56f, 0.30f, 1.0f));
                            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.38f, 1.0f));
                            if (ImGui::Button(fullSpLabel)) {
                                CopyStringToBuffer(m_scanner.initialTargetInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                            ImGui::PopStyleColor(2);
                        }

                        if (ImGui::Button("Azaldı##S2Dec")) {
                            m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Decreased);
                            StartNextScan();
                        }
                        ImGui::SameLine();
                        ImGui::BeginDisabled(!m_scanner.HasUndoHistory());
                        if (ImGui::Button("Geri Al##S2Undo")) {
                            RestorePreviousScan();
                        }
                        ImGui::EndDisabled();
                        ImGui::SameLine();
                        if (ImGui::Button("Sıfırla##S2Reset")) {
                            ResetScan();
                            m_wizard.selectedSpAddress = 0;
                            m_wizard.step2NewSpInput[0] = '\0';
                            ResetPointerScan();
                        }

                        ImGui::PushItemWidth(100.0f);
                        ImGui::InputTextWithHint("Yeni SP (Ops.)##S2NewVal", "Sabitse yaz...", m_wizard.step2NewSpInput, sizeof(m_wizard.step2NewSpInput));
                        ImGui::PopItemWidth();
                        ImGui::SameLine();
                        if (ImGui::SmallButton("Yeni SP ile Daralt##S2NextExact")) {
                            if (Metin2::TrimCopy(m_wizard.step2NewSpInput).empty()) {
                                m_scanner.statusMessage = "Sürekli doluyorsa 'Canlı Skill İzle' veya '2. Skill Attım (<)' butonlarını kullanın!";
                            } else {
                                CopyStringToBuffer(m_wizard.step2NewSpInput, m_scanner.valueInput, sizeof(m_scanner.valueInput));
                                m_scanner.compareModeIdx = static_cast<int>(M2BotLogic::ScanCompareMode::Exact);
                                StartNextScan();
                            }
                        }
                    }
                }

                if (!m_scanner.scanning && !m_scanner.hasUnknownSnapshot &&
                    m_scanner.candidates.size() == 1 && m_wizard.selectedSpAddress == 0) {
                    const auto& onlySp = m_scanner.candidates[0];
                    const auto dtSp = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                        ? onlySp.detectedType
                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                    const bool isVolSp = (!m_scanner.candVolatileFlags.empty() && m_scanner.candVolatileFlags[0] != 0);
                    const uint64_t liveSpScalar = M2BotLogic::ExtractCandidateScalar(onlySp, dtSp);
                    const bool absurdSp =
                        (liveSpScalar == 0ULL) ||
                        (liveSpScalar > 200000000ULL) ||
                        (m_scanner.initialTargetU32 > 0u &&
                         liveSpScalar > static_cast<uint64_t>(std::max<uint32_t>(m_scanner.initialTargetU32 * 3u, m_scanner.initialTargetU32 + 5000u)));
                    if (!isVolSp && !absurdSp) {
                        m_wizard.selectedSpAddress = onlySp.address;
                    }
                }

                if (!m_scanner.statusMessage.empty()) {
                    ImGui::TextColored(
                        m_scanner.lastNarrowEmpty ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f) : ImVec4(0.45f, 0.85f, 0.95f, 1.0f),
                        "%s",
                        m_scanner.statusMessage.c_str());
                }

                if (!m_scanner.candidates.empty() && !m_scanner.scanning) {
                    if (ImGui::BeginTable("WizStep2SpTable", 4,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 96.0f))) {
                        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 92.0f);
                        ImGui::TableSetupColumn("Canlı SP", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Durum", ImGuiTableColumnFlags_WidthFixed, 68.0f);
                        ImGui::TableSetupColumn("Seç", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                        ImGui::TableHeadersRow();

                        const size_t lim = std::min<size_t>(m_scanner.candidates.size(), 80);
                        for (size_t i = 0; i < lim; ++i) {
                            const auto& c = m_scanner.candidates[i];
                            const auto dispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                                ? c.detectedType
                                : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                            const bool isVol = (i < m_scanner.candVolatileFlags.size() && m_scanner.candVolatileFlags[i] != 0);
                            const bool sawDrop = (i < m_scanner.candSawDrop.size() && m_scanner.candSawDrop[i] != 0);
                            const uint32_t minSeen = (i < m_scanner.candMinLiveU32.size()) ? m_scanner.candMinLiveU32[i] : 0u;
                            const int8_t dir = (i < m_scanner.candPrevDir.size()) ? m_scanner.candPrevDir[i] : 0;
                            const bool insideLp =
                                (m_playerBaseAddress != 0 && c.address >= m_playerBaseAddress &&
                                 (c.address - m_playerBaseAddress) < 0x10000ULL);
                            ImGui::PushID(22000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("0x%llX", static_cast<unsigned long long>(c.address));
                            ImGui::TableSetColumnIndex(1);
                            if (dispType == M2BotLogic::ScanValueType::UInt16) {
                                ImGui::Text("%u %s", c.rawUInt32 & 0xFFFFu, insideLp ? "[LP İçi]" : "");
                            } else if (dispType == M2BotLogic::ScanValueType::Float32) {
                                ImGui::Text("%.1f %s", c.rawFloat, insideLp ? "[LP İçi]" : "");
                            } else if (dispType == M2BotLogic::ScanValueType::Float64) {
                                ImGui::Text("%.1f %s", c.rawDouble, insideLp ? "[LP İçi]" : "");
                            } else {
                                ImGui::Text("%u %s", c.rawUInt32, insideLp ? "[LP İçi]" : "");
                            }
                            ImGui::TableSetColumnIndex(2);
                            if (isVol) {
                                ImGui::TextColored(ImVec4(0.98f, 0.35f, 0.28f, 1.0f), "OYNAK!");
                            } else if (sawDrop) {
                                ImGui::TextColored(ImVec4(0.28f, 1.0f, 0.45f, 1.0f), "SKİLL! (%u)", minSeen);
                            } else if (dir > 0) {
                                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f), "Doluyor");
                            } else if (dir < 0) {
                                ImGui::TextColored(ImVec4(1.0f, 0.78f, 0.28f, 1.0f), "Düşüyor");
                            } else {
                                ImGui::TextColored(ImVec4(0.75f, 0.85f, 0.80f, 1.0f), "Sabit");
                            }
                            ImGui::TableSetColumnIndex(3);
                            const bool sel = (m_wizard.selectedSpAddress == c.address);
                            if (sel) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                            }
                            if (ImGui::SmallButton(sel ? "Seçili *" : "SP Seç")) {
                                m_wizard.selectedSpAddress = c.address;
                                ResetPointerScan();
                                if (insideLp) {
                                    m_offsets.manaBase = 0;
                                    m_offsets.manaChain.clear();
                                    m_manaBaseAddress = 0;
                                    m_offsets.offMP = c.address - m_playerBaseAddress;
                                    SyncOffsetBuffersFromConfig();
                                }
                            }
                            if (sel) {
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                if (m_wizard.selectedSpAddress != 0) {
                    const bool insideLp =
                        (m_playerBaseAddress != 0 && m_wizard.selectedSpAddress >= m_playerBaseAddress &&
                         (m_wizard.selectedSpAddress - m_playerBaseAddress) < 0x10000ULL);
                    if (insideLp && ImGui::Button("LP İçinden Doğrudan OffMP Bağla##S2DirectLp")) {
                        m_offsets.manaBase = 0;
                        m_offsets.manaChain.clear();
                        m_manaBaseAddress = 0;
                        m_offsets.offMP = m_wizard.selectedSpAddress - m_playerBaseAddress;
                        SyncOffsetBuffersFromConfig();
                    }
                    if (!insideLp) {
                        if (m_ptrScanner.scanning) {
                            const float p = (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability)
                                ? static_cast<float>(m_ptrScanner.verifySampleCount) / 5.0f
                                : (m_ptrScanner.totalBytes > 0
                                    ? static_cast<float>(m_ptrScanner.bytesScanned) / static_cast<float>(m_ptrScanner.totalBytes)
                                    : 0.0f);
                            ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                            ImGui::SameLine();
                            if (ImGui::Button("İptal##S2PtrCancel", ImVec2(-1.0f, 0.0f))) {
                                ResetPointerScan();
                            }
                        } else if (ImGui::Button("SP İçin Kalıcı Pointer Bul##S2PtrFind")) {
                            m_wizard.autoPipelineActive = false;
                            StartPointerScan(memory, m_wizard.selectedSpAddress, 3);
                        }
                    }

                    if (!m_ptrScanner.scanning && !m_ptrScanner.results.empty()) {
                        if (ImGui::Button("Yanlış -> Sonraki SP Zincirini Dene##S2NextPtr")) {
                            TryNextWizardPointerChain(memory, 3, false);
                        }
                    }
                }

                if (m_offsets.offMP != 0) {
                    ImGui::Separator();
                    if (m_telemetry.manaValid) {
                        ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                           "CANLI OKUNAN SP: %u (OffMP: +0x%llX) - Skill atınca düşüyorsa doğrudur!",
                                           m_telemetry.currentMP,
                                           static_cast<unsigned long long>(m_offsets.offMP));
                    } else {
                        ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.25f, 1.0f),
                                           "CANLI OKUNAN SP okunamadı (Başka aday seçin veya sonraki zinciri deneyin).");
                    }
                }

                ImGui::Spacing();
                const float halfW = std::max(140.0f, (ImGui::GetContentRegionAvail().x - 8.0f) * 0.58f);
                ImGui::BeginDisabled(!(m_offsets.offMP != 0 && m_telemetry.manaValid) || isScanningAny);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                if (ImGui::Button("Canlı SP Doğru -> Adım 3'e (X/Y) Geç##ConfirmStep2", ImVec2(halfW, 0.0f))) {
                    m_wizard.step2SpConfirmed = true;
                    m_wizard.wizardStage = 3;
                    m_wizard.activePtrPreviewIdx = -1;
                    ResetScan();
                    ResetPointerScan();
                    AddLog("Adım 2 (SP) doğrulandı. Adım 3 (X/Y) açıldı.");
                }
                ImGui::PopStyleColor(2);
                ImGui::EndDisabled();
                ImGui::SameLine();
                ImGui::BeginDisabled(isScanningAny);
                if (ImGui::Button("SP Atla -> Adım 3'e Geç##SkipStep2", ImVec2(-1.0f, 0.0f))) {
                    m_wizard.step2SpConfirmed = true;
                    m_wizard.wizardStage = 3;
                    m_wizard.activePtrPreviewIdx = -1;
                    ResetScan();
                    ResetPointerScan();
                    AddLog("Adım 2 (SP) atlandı. Adım 3 (X/Y) açıldı.");
                }
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        // =========================================================================
        // ADIM 3: Harita Konumu (X / Y) Bul (Adim 2 bitmeden KILITLI)
        // =========================================================================
        if (m_wizard.wizardStage < 3) {
            drawLockedStepCard("Adım 3 / 4: Harita Konumu (X / Y) Bul", "KİLİTLİ: Önce Adım 2 (SP) tamamlanmalıdır.");
        } else if (m_wizard.step3XyConfirmed) {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.09f, 0.17f, 0.12f, 0.88f));
            if (ImGui::BeginChild("WizStep3DoneCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                   "[TAMAM] Adım 3: Konum Doğrulandı | Canlı: (%.0f, %.0f) | OffX: +0x%llX | OffY: +0x%llX",
                                   m_telemetry.posX,
                                   m_telemetry.posY,
                                   static_cast<unsigned long long>(m_offsets.offPosX),
                                   static_cast<unsigned long long>(m_offsets.offPosY));
                ImGui::SameLine();
                if (ImGui::SmallButton("Adım 3'ü Düzenle##EditStep3")) {
                    m_wizard.step3XyConfirmed = false;
                    m_wizard.wizardStage = 3;
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep3ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 3 / 4: Harita Konumu (X / Y) Bul");
                ImGui::TextWrapped(
                    "1) '1. Konumları Tara' deyin.  2) Oyunda 2-3 adım yürüyüp '2. Yürüdüm' deyin.  3) Durup 2 sn bekleyin ve '3. Sabit Durdum' deyin.");

                if (m_coordScan.scanning) {
                    float cp = (m_coordScan.phase == CoordScanState::Phase::Initial && m_coordScan.totalBytes > 0)
                        ? static_cast<float>(m_coordScan.bytesScanned) / static_cast<float>(m_coordScan.totalBytes)
                        : (!m_coordScan.candidates.empty()
                            ? static_cast<float>(m_coordScan.candidateIdx) / static_cast<float>(m_coordScan.candidates.size())
                            : 0.0f);
                    ImGui::ProgressBar(std::clamp(cp, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S3CoordCancel", ImVec2(-1.0f, 0.0f))) {
                        ResetCoordPairScan();
                    }
                } else {
                    if (ImGui::Button("1. Konumları Tara##S3Coord1")) {
                        ResetPointerScan();
                        StartCoordPairFirstScan(memory);
                    }
                    ImGui::SameLine();
                    ImGui::BeginDisabled(m_coordScan.candidates.empty());
                    if (ImGui::Button("2. Yürüdüm##S3Coord2")) {
                        StartCoordPairNarrowScan();
                    }
                    ImGui::SameLine();
                    if (ImGui::Button("3. Sabit Durdum##S3Coord3")) {
                        StartCoordPairStaticFilter();
                    }
                    ImGui::EndDisabled();
                    ImGui::SameLine();
                    if (ImGui::Button("Sıfırla##S3CoordReset")) {
                        ResetCoordPairScan();
                        ResetPointerScan();
                    }
                }

                if (!m_coordScan.statusMessage.empty()) {
                    ImGui::TextColored(ImVec4(0.45f, 0.88f, 0.98f, 1.0f), "%s", m_coordScan.statusMessage.c_str());
                }

                if (!m_coordScan.candidates.empty() && !m_coordScan.scanning) {
                    if (ImGui::BeginTable("WizStep3CoordTable", 3,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 96.0f))) {
                        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 96.0f);
                        ImGui::TableSetupColumn("Canlı X / Y", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Seç", ImGuiTableColumnFlags_WidthFixed, 118.0f);
                        ImGui::TableHeadersRow();

                        const size_t cLimit = std::min<size_t>(m_coordScan.candidates.size(), 40);
                        for (size_t i = 0; i < cLimit; ++i) {
                            const auto& cc = m_coordScan.candidates[i];
                            const bool insideLp =
                                (m_playerBaseAddress != 0 && cc.address >= m_playerBaseAddress &&
                                 (cc.address - m_playerBaseAddress) < 0x10000ULL);
                            ImGui::PushID(46000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::Text("0x%llX", static_cast<unsigned long long>(cc.address));
                            ImGui::TableSetColumnIndex(1);
                            ImGui::TextColored(
                                cc.isStatic ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f) : ImVec4(1.0f, 0.72f, 0.25f, 1.0f),
                                "%.0f, %.0f %s %s",
                                cc.lastX,
                                cc.lastY,
                                cc.isStatic ? "[Sabit]" : "[Oynuyor]",
                                insideLp ? "[LP İçi]" : "");
                            ImGui::TableSetColumnIndex(2);
                            if (insideLp) {
                                if (ImGui::SmallButton("LP İçine Bağla")) {
                                    m_offsets.coordBase = 0;
                                    m_offsets.coordBaseModule.clear();
                                    m_offsets.coordChain.clear();
                                    m_coordBaseAddress = 0;
                                    m_offsets.offPosX = cc.address - m_playerBaseAddress;
                                    m_offsets.offPosY = m_offsets.offPosX + cc.pairGap;
                                    SyncOffsetBuffersFromConfig();
                                }
                            } else if (ImGui::SmallButton("Pointer Bul")) {
                                m_coordScan.selectedPairAddress = cc.address;
                                PointerTargetSpec spec{};
                                spec.address = cc.address;
                                spec.valueType = 1;
                                spec.analyticScore = cc.isStatic ? 500 : 100;
                                spec.coordPairGap = cc.pairGap;
                                m_wizard.autoBatchPtrMode = false;
                                m_wizard.autoPipelineActive = false;
                                StartMultiPointerScan(memory, { spec }, 2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                if (m_ptrScanner.scanning && m_ptrScanner.assignPurpose == 2) {
                    const float p = (m_ptrScanner.phase == PointerScannerState::Phase::VerifyStability)
                        ? static_cast<float>(m_ptrScanner.verifySampleCount) / 5.0f
                        : (m_ptrScanner.totalBytes > 0
                            ? static_cast<float>(m_ptrScanner.bytesScanned) / static_cast<float>(m_ptrScanner.totalBytes)
                            : 0.0f);
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
                    ImGui::SameLine();
                    if (ImGui::Button("İptal##S3PtrCancel", ImVec2(-1.0f, 0.0f))) {
                        ResetPointerScan();
                    }
                } else if (!m_ptrScanner.results.empty() && m_ptrScanner.assignPurpose == 2) {
                    if (ImGui::Button("Yanlış -> Sonraki Konum Zincirini Dene##S3NextPtr")) {
                        TryNextWizardPointerChain(memory, 2, false);
                    }
                }

                if (m_offsets.HasCoordOffsets()) {
                    ImGui::Separator();
                    if (m_telemetry.coordsValid) {
                        ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                           "CANLI KONUM: X = %.0f , Y = %.0f (Yürüyünce değişip durunca sabit kalıyorsa doğrudur!)",
                                           m_telemetry.posX,
                                           m_telemetry.posY);
                    } else {
                        ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.25f, 1.0f),
                                           "CANLI KONUM geçersiz/okunamıyor (Sonraki zinciri veya başka adayı deneyin).");
                    }
                }

                ImGui::Spacing();
                const bool canConfirmStep3 = (m_offsets.HasCoordOffsets() && m_telemetry.coordsValid);
                ImGui::BeginDisabled(!canConfirmStep3 || isScanningAny);
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.58f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.70f, 0.36f, 1.0f));
                if (ImGui::Button("Canlı Konum Doğru -> Adım 4'e (Canavar Listesi) Geç##ConfirmStep3", ImVec2(-1.0f, 0.0f))) {
                    m_wizard.step3XyConfirmed = true;
                    m_wizard.wizardStage = 4;
                    m_wizard.activePtrPreviewIdx = -1;
                    ResetPointerScan();
                    AddLog("Adım 3 (X/Y) doğrulandı. Adım 4 (EntityList) açıldı.");
                }
                ImGui::PopStyleColor(2);
                ImGui::EndDisabled();
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }

        ImGui::Spacing();

        // =========================================================================
        // ADIM 4: Canavar Listesi (EntityListBase) & Kaydet (Adim 3 onaylanmadan KILITLI)
        // =========================================================================
        if (m_wizard.wizardStage < 4) {
            drawLockedStepCard("Adım 4 / 4: Canavar Listesi (EntityListBase) & Kaydet",
                               "KİLİTLİ: Önce Adım 3 (X / Y Konum) bulunup onaylanmalıdır.");
        } else {
            ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0.11f, 0.14f, 0.20f, 0.94f));
            if (ImGui::BeginChild("WizStep4ActiveCard", ImVec2(0.0f, 0.0f),
                                  ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeY)) {
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1.0f, 1.0f),
                                   "ADIM 4 / 4: Canavar Listesi (EntityListBase) & Kaydet");
                ImGui::Checkbox("1 Seviye Yönetici İşaretçisi Tara##S4Mgr", &m_elFinder.includeManagerHop);
                if (m_elFinder.scanning) {
                    const float p = m_elFinder.moduleBuffer.empty()
                        ? 0.0f
                        : static_cast<float>(m_elFinder.cursorOffset) / static_cast<float>(m_elFinder.moduleBuffer.size());
                    ImGui::ProgressBar(std::clamp(p, 0.0f, 1.0f), ImVec2(-1.0f, 0.0f));
                } else {
                    if (ImGui::Button("EntityListBase Tara##S4Scan")) {
                        StartEntityListScan(memory);
                    }
                }
                if (!m_elFinder.statusMessage.empty()) {
                    ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_elFinder.statusMessage.c_str());
                }

                if (!m_elFinder.results.empty()) {
                    if (ImGui::BeginTable("WizStep4ElTable", 4,
                            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
                            ImVec2(0.0f, 92.0f))) {
                        ImGui::TableSetupColumn("RVA", ImGuiTableColumnFlags_WidthFixed, 82.0f);
                        ImGui::TableSetupColumn("Zincir", ImGuiTableColumnFlags_WidthStretch);
                        ImGui::TableSetupColumn("Varlık", ImGuiTableColumnFlags_WidthFixed, 72.0f);
                        ImGui::TableSetupColumn("Ata", ImGuiTableColumnFlags_WidthFixed, 76.0f);
                        ImGui::TableHeadersRow();

                        for (size_t i = 0; i < m_elFinder.results.size(); ++i) {
                            const auto& el = m_elFinder.results[i];
                            const bool isAssignedEl =
                                (m_offsets.entityListBase != 0 &&
                                 m_offsets.entityListBase == el.moduleRva &&
                                 m_offsets.entityListChain == el.chainOffsets);
                            ImGui::PushID(51000 + static_cast<int>(i));
                            ImGui::TableNextRow();
                            ImGui::TableSetColumnIndex(0);
                            ImGui::TextColored(
                                el.containsPlayer ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f) : ImVec4(0.85f, 0.85f, 0.85f, 1.0f),
                                "0x%llX",
                                static_cast<unsigned long long>(el.moduleRva));
                            ImGui::TableSetColumnIndex(1);
                            const std::string cStr = Metin2::FormatPointerChain(el.chainOffsets);
                            ImGui::TextUnformatted(cStr.empty() ? "(Doğrudan)" : cStr.c_str());
                            ImGui::TableSetColumnIndex(2);
                            ImGui::Text("%d %s", el.validEntityCount, el.containsPlayer ? "(+LP)" : "");
                            ImGui::TableSetColumnIndex(3);
                            if (isAssignedEl) {
                                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
                            }
                            if (ImGui::SmallButton(isAssignedEl ? "Atandı *" : "EL Ata")) {
                                m_offsets.entityListBase = el.moduleRva;
                                m_offsets.entityListModule.clear();
                                m_offsets.entityListChain = el.chainOffsets;
                                SyncOffsetBuffersFromConfig();
                                AddLog("EntityListBase atandı: " + Metin2::FormatHex(el.moduleRva));
                            }
                            if (isAssignedEl) {
                                ImGui::PopStyleColor(2);
                            }
                            ImGui::PopID();
                        }
                        ImGui::EndTable();
                    }
                }

                ImGui::Spacing();
                if (m_offsets.entityListBase != 0) {
                    ImGui::TextColored(ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                                       "EntityList Bağlı (0x%llX) | Algılanan Yakın Varlık: %zu",
                                       static_cast<unsigned long long>(m_offsets.entityListBase),
                                       m_telemetry.nearbyEntities.size());
                }

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.55f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.68f, 0.36f, 1.0f));
                if (ImGui::Button("Tüm Doğrulanmış Ofsetleri Kaydet (offsets.ini + Profil)##S4Save", ImVec2(-1.0f, 0.0f))) {
                    const bool savedIni = SaveOffsetsToFile(m_offsetsFilePath);
                    const bool savedProf = SaveClientProfile(memory);
                    if (savedIni && savedProf) {
                        m_offsetStatusMessage = "offsets.ini ve İstemci Profili (" + m_detectedFingerprintId + ") kaydedildi.";
                        m_offsetStatusIsError = false;
                    } else if (savedIni && m_detectedFingerprintId.empty()) {
                        m_offsetStatusMessage = "offsets.ini kaydedildi (Oyun bağlı olmadığı için profil atlandı).";
                        m_offsetStatusIsError = false;
                    }
                }
                ImGui::PopStyleColor(2);
                if (!m_offsetStatusMessage.empty()) {
                    ImGui::TextColored(
                        m_offsetStatusIsError ? ImVec4(0.95f, 0.35f, 0.30f, 1.0f) : ImVec4(0.32f, 0.95f, 0.50f, 1.0f),
                        "%s",
                        m_offsetStatusMessage.c_str());
                }
            }
            ImGui::EndChild();
            ImGui::PopStyleColor();
        }
    }
    ImGui::EndChild();
}
void GameAutomationEngine::RenderScannerAdvancedSubTab(const MemoryManager& memory) {
    // 1. Deger Tarayici
    ImGui::Text("Değer Tarama (Bilinmeyen Değer + 2M Sonuç)");
    const char* typeItems[] = { "UInt32 (HP/VID)", "Float32 (X/Y)", "Oto (Hepsi+2B)", "UInt16 (2B)", "Float64 (8B)", "Oto (Int32+Float32)", "ASCII Metin (\"3258\")" };
    ImGui::PushItemWidth(160.0f);
    ImGui::Combo("Tip##ScanType", &m_scanner.valueTypeIdx, typeItems, 7);
    ImGui::PopItemWidth();
    ImGui::SameLine();
    ImGui::PushItemWidth(115.0f);
    ImGui::InputText("Değer##ScanVal", m_scanner.valueInput, sizeof(m_scanner.valueInput));
    ImGui::PopItemWidth();

    if (m_scanner.valueTypeIdx == 1 || m_scanner.valueTypeIdx == 4) {
        ImGui::PushItemWidth(115.0f);
        ImGui::SliderFloat("Tolerans", &m_scanner.floatTolerance, 0.0f, 10.0f, "%.2f");
        ImGui::PopItemWidth();
        ImGui::SameLine();
    }
    ImGui::Checkbox("Yalnızca Yazılabilir", &m_scanner.writableOnly);

    if (m_scanner.scanning) {
        float progress = 0.0f;
        if (m_scanner.totalBytesToScan > 0 &&
            (m_scanner.phase == ScannerState::ScanPhase::ExactFirst ||
             m_scanner.phase == ScannerState::ScanPhase::UnknownCapture ||
             m_scanner.phase == ScannerState::ScanPhase::UnknownNext)) {
            progress = static_cast<float>(m_scanner.bytesScanned) / static_cast<float>(m_scanner.totalBytesToScan);
        } else if (!m_scanner.candidates.empty()) {
            progress = static_cast<float>(m_scanner.candidateIdx) / static_cast<float>(m_scanner.candidates.size());
        }
        ImGui::ProgressBar(std::clamp(progress, 0.0f, 1.0f), ImVec2(-90.0f, 0.0f));
        ImGui::SameLine();
        if (ImGui::Button("İptal", ImVec2(-1.0f, 0.0f))) {
            m_scanner.scanning = false;
            m_scanner.phase = ScannerState::ScanPhase::Idle;
            m_scanner.statusMessage = "Tarama iptal edildi.";
        }
    } else {
        if (ImGui::Button(m_scanner.hasScannedOnce ? "Yeni Tarama" : "İlk Tara")) {
            StartFirstScan(memory);
        }
        ImGui::SameLine();
        if (ImGui::Button("Bilinmeyen İlk")) {
            StartUnknownScan(memory);
        }
        ImGui::SameLine();
        ImGui::BeginDisabled(m_scanner.candidates.empty() && !m_scanner.hasUnknownSnapshot);
        if (ImGui::Button("Sonraki")) {
            StartNextScan();
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        ImGui::BeginDisabled(!m_scanner.HasUndoHistory());
        if (ImGui::Button("Geri Al##Adv")) {
            RestorePreviousScan();
        }
        ImGui::EndDisabled();

        if (m_scanner.hasScannedOnce) {
            ImGui::PushItemWidth(120.0f);
            const char* cmpModes[] = { "Tam", "Değişti", "Aynı", "Arttı", "Azaldı" };
            ImGui::Combo("Karşılaştırma##ScanCmp", &m_scanner.compareModeIdx, cmpModes, 5);
            ImGui::PopItemWidth();
            ImGui::SameLine();
        }
        if (ImGui::Button("Sıfırla")) {
            ResetScan();
        }
    }

    if (!m_scanner.statusMessage.empty()) {
        const ImVec4 advStatusCol = m_scanner.lastNarrowEmpty
            ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f)
            : ImVec4(0.45f, 0.85f, 0.95f, 1.0f);
        ImGui::TextColored(advStatusCol, "%s", m_scanner.statusMessage.c_str());
    }

    if (ImGui::BeginTable("ScanResultsTable", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
            ImVec2(0.0f, 145.0f))) {
        ImGui::TableSetupColumn("Adres", ImGuiTableColumnFlags_WidthFixed, 92.0f);
        ImGui::TableSetupColumn("Değer", ImGuiTableColumnFlags_WidthFixed, 76.0f);
        ImGui::TableSetupColumn("RVA / Bölge", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("İşlem", ImGuiTableColumnFlags_WidthFixed, 145.0f);
        ImGui::TableHeadersRow();

        const size_t displayCount = std::min<size_t>(m_scanner.candidates.size(), 150);
        for (size_t i = 0; i < displayCount; ++i) {
            const auto& cand = m_scanner.candidates[i];
            ImGui::PushID(static_cast<int>(i));
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            if (cand.isModuleStatic) {
                ImGui::TextColored(ImVec4(0.35f, 0.95f, 0.50f, 1.0f), "0x%llX", static_cast<unsigned long long>(cand.address));
            } else {
                ImGui::Text("0x%llX", static_cast<unsigned long long>(cand.address));
            }

            ImGui::TableSetColumnIndex(1);
            const auto dispType = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                ? cand.detectedType
                : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
            if (dispType == M2BotLogic::ScanValueType::UInt32) {
                ImGui::Text("%u", cand.rawUInt32);
            } else if (dispType == M2BotLogic::ScanValueType::AsciiText) {
                ImGui::Text("\"%u\" (ASC)", cand.rawUInt32);
            } else if (dispType == M2BotLogic::ScanValueType::UInt16) {
                ImGui::Text("%u (16)", cand.rawUInt32 & 0xFFFFu);
            } else if (dispType == M2BotLogic::ScanValueType::Float64) {
                ImGui::Text("%.2f (64)", cand.rawDouble);
            } else {
                ImGui::Text("%.2f", cand.rawFloat);
            }

            ImGui::TableSetColumnIndex(2);
            if (cand.isModuleStatic) {
                ImGui::Text("+0x%llX", static_cast<unsigned long long>(cand.moduleRva));
            } else {
                ImGui::TextDisabled("Dinamik");
            }

            ImGui::TableSetColumnIndex(3);
            if (ImGui::SmallButton("Ptr")) {
                m_wizard.selectedHpAddress = cand.address;
                m_offsets.hpValueType = M2BotLogic::ScanValueTypeToHpEncoding(dispType);
                SyncOffsetBuffersFromConfig();
                StartPointerScan(memory, cand.address, 0);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("İncele")) {
                const uint64_t aligned = (cand.address >= 0x100ULL) ? ((cand.address - 0x100ULL) & ~0xFULL) : (cand.address & ~0xFULL);
                m_inspector.baseAddress = aligned;
                CopyStringToBuffer(Metin2::FormatHex(aligned), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
                RefreshStructInspector(memory, GetTickCount64(), true);
            }
            if (cand.isModuleStatic) {
                ImGui::SameLine();
                if (ImGui::SmallButton("LP")) {
                    m_offsets.localPlayer = cand.moduleRva;
                    m_offsets.localPlayerModule.clear();
                    SyncOffsetBuffersFromConfig();
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("TV")) {
                    m_offsets.targetVIDOffset = cand.moduleRva;
                    m_offsets.targetVIDModule.clear();
                    m_offsets.targetVIDChain.clear();
                    SyncOffsetBuffersFromConfig();
                }
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }

    ImGui::Separator();

    // 2. Bagimsiz Pointer Tarayici
    ImGui::Text("Pointer Zinciri Tarayıcı (TargetVID / LocalPlayer)");
    const char* depthItems[] = { "1 Seviye", "2 Seviye", "3 Seviye", "4 Seviye", "5 Seviye" };
    int depthIdx = std::clamp(m_ptrScanner.maxDepth - 1, 0, 4);
    ImGui::PushItemWidth(120.0f);
    ImGui::InputText("Hedef##AdvPtrAddr", m_ptrScanner.targetAddressInput, sizeof(m_ptrScanner.targetAddressInput));
    ImGui::SameLine();
    if (ImGui::Combo("Derinlik##AdvDepth", &depthIdx, depthItems, 5)) {
        m_ptrScanner.maxDepth = depthIdx + 1;
    }
    ImGui::PopItemWidth();
    ImGui::SameLine();
    ImGui::Checkbox("DLL Kökleri##AdvDll", &m_ptrScanner.includeGameDlls);
    {
        const char* advHpTypes[] = { "UInt32 (4B)", "Float32 (4B)", "UInt16 (2B)", "Float64 (8B)", "ASCII Metin (\"3258\")" };
        int advHpType = std::clamp(m_offsets.hpValueType, 0, 4);
        ImGui::PushItemWidth(165.0f);
        if (ImGui::Combo("Veri Tipi##AdvPtrType", &advHpType, advHpTypes, 5)) {
            m_offsets.hpValueType = advHpType;
            m_editorBuffers.hpValueType = advHpType;
        }
        ImGui::PopItemWidth();
    }

    if (!m_ptrScanner.scanning) {
        if (ImGui::Button("Pointer Tara##Adv")) {
            uint64_t addr = 0;
            if (Metin2::ParseHexUint64(m_ptrScanner.targetAddressInput, addr) && addr != 0) {
                StartPointerScan(memory, addr, 0);
            }
        }
        if (!m_scanner.candidates.empty()) {
            ImGui::SameLine();
            if (ImGui::Button("Top 16 Toplu Pointer Tara##AdvBatch")) {
                std::vector<PointerTargetSpec> batch;
                const size_t lim = std::min<size_t>(m_scanner.candidates.size(), 16);
                for (size_t bi = 0; bi < lim; ++bi) {
                    const auto& c = m_scanner.candidates[bi];
                    PointerTargetSpec sp{};
                    sp.address = c.address;
                    const auto dt = (m_scanner.valueTypeIdx == 2 || m_scanner.valueTypeIdx == 5)
                        ? c.detectedType
                        : M2BotLogic::ComboIndexToScanValueType(m_scanner.valueTypeIdx);
                    sp.valueType = M2BotLogic::ScanValueTypeToHpEncoding(dt);
                    batch.push_back(sp);
                }
                StartMultiPointerScan(memory, std::move(batch), 0);
            }
        }
    } else {
        if (ImGui::Button("İptal##AdvPtr")) {
            ResetPointerScan();
        }
    }
    if (!m_ptrScanner.statusMessage.empty()) {
        ImGui::SameLine();
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_ptrScanner.statusMessage.c_str());
    }

    if (ImGui::BeginTable("AdvPtrResultsTable", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
            ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupColumn("RVA", ImGuiTableColumnFlags_WidthFixed, 92.0f);
        ImGui::TableSetupColumn("Zincir", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableSetupColumn("Ofset", ImGuiTableColumnFlags_WidthFixed, 56.0f);
        ImGui::TableSetupColumn("Ata", ImGuiTableColumnFlags_WidthFixed, 154.0f);
        ImGui::TableHeadersRow();

        const size_t count = std::min<size_t>(m_ptrScanner.results.size(), 60);
        for (size_t i = 0; i < count; ++i) {
            const auto& r = m_ptrScanner.results[i];
            ImGui::PushID(60000 + static_cast<int>(i));
            ImGui::TableNextRow();
            ImGui::TableSetColumnIndex(0);
            if (r.moduleName.empty()) {
                ImGui::Text("0x%llX", static_cast<unsigned long long>(r.moduleRva));
            } else {
                ImGui::Text("%s+0x%llX", r.moduleName.c_str(), static_cast<unsigned long long>(r.moduleRva));
            }
            ImGui::TableSetColumnIndex(1);
            const std::string cStr = Metin2::FormatPointerChain(r.chainOffsets);
            const bool isFullyStable = (r.verified && r.baseStable && r.valueStable);
            const char* stabTag = isFullyStable ? " [SABİT]" : (r.verified ? " [OYNAK]" : " [BOZUK]");
            ImGui::TextColored(
                isFullyStable ? ImVec4(0.32f, 0.95f, 0.50f, 1.0f)
                              : (r.verified ? ImVec4(1.0f, 0.72f, 0.25f, 1.0f) : ImVec4(0.68f, 0.68f, 0.68f, 1.0f)),
                "%s%s%s%s%s",
                cStr.empty() ? "(Doğrudan)" : cStr.c_str(),
                r.hasVtable ? " [VT]" : "",
                r.hasCoordPair ? " [+XY]" : "",
                r.hasSiblingMaxHp ? " [+Max]" : "",
                stabTag);
            ImGui::TableSetColumnIndex(2);
            ImGui::Text("+0x%llX", static_cast<unsigned long long>(r.structOffset));
            ImGui::TableSetColumnIndex(3);
            if (ImGui::SmallButton("LP")) {
                ApplyPointerChainAsLocalPlayer(memory, r);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("TV")) {
                ApplyPointerChainAsTargetVid(r);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("Coord")) {
                ApplyPointerChainAsCoordBase(memory, r);
            }
            ImGui::SameLine();
            if (ImGui::SmallButton("SP")) {
                ApplyPointerChainAsManaBase(memory, r);
            }
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}

void GameAutomationEngine::RenderStructInspectorSubTab(const MemoryManager& memory) {
    ImGui::Text("Yapı İnceleyici (Tüm Ofsetler + Değişim Filtresi)");
    ImGui::PushItemWidth(125.0f);
    ImGui::InputText("Taban##StructBase", m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
    ImGui::PopItemWidth();
    ImGui::SameLine();
    if (ImGui::Button("Oku")) {
        uint64_t parsedBase = 0;
        if (Metin2::ParseHexUint64(m_inspector.baseAddressInput, parsedBase) && parsedBase != 0) {
            m_inspector.baseAddress = parsedBase;
            RefreshStructInspector(memory, GetTickCount64(), true);
        } else {
            m_inspector.statusMessage = "Geçersiz hex adres.";
        }
    }
    ImGui::SameLine();
    if (ImGui::Button("LP Tabanı") && m_playerBaseAddress != 0) {
        m_inspector.baseAddress = m_playerBaseAddress;
        CopyStringToBuffer(Metin2::FormatHex(m_playerBaseAddress), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }
    ImGui::SameLine();
    if (ImGui::Button("-0x100") && m_inspector.baseAddress >= 0x100ULL) {
        m_inspector.baseAddress -= 0x100ULL;
        CopyStringToBuffer(Metin2::FormatHex(m_inspector.baseAddress), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }
    ImGui::SameLine();
    if (ImGui::Button("+0x100") && m_inspector.baseAddress != 0) {
        m_inspector.baseAddress += 0x100ULL;
        CopyStringToBuffer(Metin2::FormatHex(m_inspector.baseAddress), m_inspector.baseAddressInput, sizeof(m_inspector.baseAddressInput));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }

    if (ImGui::Button("Snapshot Al")) {
        CaptureStructSnapshot(memory);
    }
    ImGui::SameLine();
    ImGui::PushItemWidth(96.0f);
    const char* filterItems[] = { "Tümü", "Değişenler", "X/Y Adayı", "HP/Max Adayı", "Hız (≈1.0)", "SP/Mana Adayı" };
    if (ImGui::Combo("Filtre##StructFilter", &m_inspector.filterMode, filterItems, 6)) {
        LockStructInspectorFilter(memory, m_inspector.filterMode);
    }
    ImGui::PopItemWidth();
    ImGui::SameLine();
    ImGui::PushItemWidth(84.0f);
    const char* sizeLabels[] = { "512 B", "1024 B", "2048 B", "4096 B" };
    int sizeIdx = (m_inspector.byteCount >= 4096) ? 3 :
                  (m_inspector.byteCount >= 2048 ? 2 : (m_inspector.byteCount >= 1024 ? 1 : 0));
    if (ImGui::Combo("Boyut##StructSz", &sizeIdx, sizeLabels, 4)) {
        m_inspector.byteCount = (sizeIdx == 3) ? 4096 : (sizeIdx == 2 ? 2048 : (sizeIdx == 1 ? 1024 : 512));
        RefreshStructInspector(memory, GetTickCount64(), true);
    }
    ImGui::PopItemWidth();
    ImGui::Checkbox("Değerleri Dondur##StructFreeze", &m_inspector.freezeLiveValues);

    if (!m_inspector.statusMessage.empty()) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 0.95f, 1.0f), "%s", m_inspector.statusMessage.c_str());
        ImGui::PopTextWrapPos();
    }

    if (ImGui::BeginTable("StructInspectorTable", 4,
            ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY,
            ImVec2(0.0f, 0.0f))) {
        ImGui::TableSetupColumn("+Ofset", ImGuiTableColumnFlags_WidthFixed, 54.0f);
        ImGui::TableSetupColumn("UInt32", ImGuiTableColumnFlags_WidthFixed, 78.0f);
        ImGui::TableSetupColumn("Float", ImGuiTableColumnFlags_WidthFixed, 62.0f);
        ImGui::TableSetupColumn("Hızlı Ata", ImGuiTableColumnFlags_WidthStretch);
        ImGui::TableHeadersRow();

        auto renderInspBtn = [&](const char* label, uint64_t& targetField, uint64_t rowOff, const char* logPrefix) {
            const bool active = (targetField != 0 && targetField == rowOff);
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.58f, 0.28f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.20f, 0.68f, 0.34f, 1.0f));
            }
            if (ImGui::SmallButton(label)) {
                targetField = rowOff;
                SyncOffsetBuffersFromConfig();
                AddLog(std::string(logPrefix) + " atandı: " + Metin2::FormatHex(rowOff));
            }
            if (active) {
                ImGui::PopStyleColor(2);
            }
        };

        const bool useLockedInsp = (m_inspector.filterMode != 0 && !m_inspector.frozenFilterOffsets.empty());
        for (size_t i = 0; i < m_inspector.rows.size(); ++i) {
            const auto& row = m_inspector.rows[i];
            if (useLockedInsp) {
                if (!std::binary_search(
                        m_inspector.frozenFilterOffsets.begin(),
                        m_inspector.frozenFilterOffsets.end(),
                        row.offset)) {
                    continue;
                }
            } else {
                if (m_inspector.filterMode == 1 && !row.changedFromSnapshot) continue;
                if (m_inspector.filterMode == 2 && !row.looksLikeCoordChange) continue;
                if (m_inspector.filterMode == 3 && (row.u32Value == 0 || row.u32Value > 50000000U)) continue;
                if (m_inspector.filterMode == 4 && (!std::isfinite(row.f32Value) || row.f32Value < 0.8f || row.f32Value > 2.5f)) continue;
                if (m_inspector.filterMode == 5 && (!row.hasSnapshot || !row.changedFromSnapshot || row.u32Value >= row.prevU32Value)) continue;
            }

            ImGui::PushID(10000 + static_cast<int>(i));
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::TextColored(
                row.changedFromSnapshot ? ImVec4(0.95f, 0.82f, 0.25f, 1.0f) : ImVec4(0.92f, 0.92f, 0.92f, 1.0f),
                "+0x%llX",
                static_cast<unsigned long long>(row.offset));

            ImGui::TableSetColumnIndex(1);
            ImGui::Text("%u", row.u32Value);

            ImGui::TableSetColumnIndex(2);
            if (std::isfinite(row.f32Value) && std::abs(row.f32Value) < 10000000.0f) {
                ImGui::Text("%.1f", row.f32Value);
            } else {
                ImGui::TextDisabled("--");
            }

            ImGui::TableSetColumnIndex(3);
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(3.0f, 4.0f));
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f, 2.0f));
            renderInspBtn("HP", m_offsets.offHP, row.offset, "OffHP");
            ImGui::SameLine();
            renderInspBtn("Max", m_offsets.offMaxHP, row.offset, "OffMaxHP");
            ImGui::SameLine();
            renderInspBtn("X", m_offsets.offPosX, row.offset, "OffPosX");
            ImGui::SameLine();
            renderInspBtn("Y", m_offsets.offPosY, row.offset, "OffPosY");
            ImGui::SameLine();
            renderInspBtn("VID", m_offsets.offVID, row.offset, "OffVID");
            ImGui::SameLine();
            if (ImGui::SmallButton("+")) {
                ImGui::OpenPopup("AssignMorePopup");
            }
            if (ImGui::BeginPopup("AssignMorePopup")) {
                if (ImGui::MenuItem("MP (OffMP)")) { m_offsets.offMP = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("MaxMP (OffMaxMP)")) { m_offsets.offMaxMP = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Varlık Tipi (OffType)")) { m_offsets.offType = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Ölü Bayrağı (OffIsDead)")) { m_offsets.offIsDead = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Vuruş Hızı (OffAttackSpeed)")) { m_offsets.offAttackSpeed = row.offset; SyncOffsetBuffersFromConfig(); }
                if (ImGui::MenuItem("Wallhack (OffWallhack)")) { m_offsets.offWallhack = row.offset; SyncOffsetBuffersFromConfig(); }
                ImGui::EndPopup();
            }
            ImGui::PopStyleVar(2);
            ImGui::PopID();
        }
        ImGui::EndTable();
    }
}


