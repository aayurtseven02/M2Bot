#ifndef GMB_EXTERNAL_BRIDGE_H
#define GMB_EXTERNAL_BRIDGE_H

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

#include "../../dll/memory/memory_reader.h"
#include "../../dll/memory/module_resolver.h"
#include "../app_types.h"
#include "host_profile.h"

namespace gmb::host {

class IMemoryBridge {
public:
    virtual ~IMemoryBridge() = default;
    virtual void SetProfile(const HostMemoryProfile& profile) = 0;
    virtual std::vector<ProcessClient> FindClients() = 0;
    virtual bool Connect(std::uint32_t pid, std::string& error) = 0;
    virtual void Disconnect() = 0;
    virtual bool IsConnected() const = 0;
    virtual bool IsProcessAlive() const = 0;
    virtual std::uint32_t pid() const = 0;
    virtual std::uintptr_t module_base() const = 0;
    virtual bool Poll(GameFrame& frame) = 0;
    virtual bool WritePosition(float x, float y, std::string& message) = 0;
    virtual bool SetWallhack(bool enabled, std::string& message) = 0;
    virtual bool SetMovementSpeed(bool enabled, float value, std::string& message) = 0;
    virtual bool SetAttackSpeed(bool enabled, float value, std::string& message) = 0;
    virtual bool SetNoKnockback(bool enabled, std::string& message) = 0;
    virtual bool PullEntity(const Entity& entity, float target_x, float target_y,
                            std::string& message) = 0;
    virtual std::string DetectMapName() = 0;
    virtual void RestoreAll() = 0;
    virtual HWND GameWindow() const = 0;
};

class ExternalMemoryBridge final : public IMemoryBridge {
public:
    ExternalMemoryBridge();
    ~ExternalMemoryBridge() override;

    ExternalMemoryBridge(const ExternalMemoryBridge&) = delete;
    ExternalMemoryBridge& operator=(const ExternalMemoryBridge&) = delete;

    void SetProfile(const HostMemoryProfile& profile) override;
    std::vector<ProcessClient> FindClients() override;
    bool Connect(std::uint32_t pid, std::string& error) override;
    void Disconnect() override;
    bool IsConnected() const override { return reader_.IsOpen() && pid_ != 0; }
    bool Poll(GameFrame& frame) override;
    bool WritePosition(float x, float y, std::string& message) override;
    bool SetWallhack(bool enabled, std::string& message) override;
    bool SetMovementSpeed(bool enabled, float value, std::string& message) override;
    bool SetAttackSpeed(bool enabled, float value, std::string& message) override;
    bool SetNoKnockback(bool enabled, std::string& message) override;
    bool PullEntity(const Entity& entity, float target_x, float target_y,
                    std::string& message) override;
    std::string DetectMapName() override;
    void RestoreAll() override;
    HWND GameWindow() const override { return game_window_; }

    bool IsProcessAlive() const override;
    std::uint32_t pid() const override { return pid_; }
    std::uintptr_t module_base() const override { return module_.base; }

private:
    struct SpCandidate {
        std::uintptr_t address = 0;
        std::int32_t current = 0;
        std::int32_t maximum = 0;
        int hits = 0;
        int score = 0;
        std::uint64_t last_seen_ms = 0;
    };

    bool ResolveSpec(const PointerSpec& spec, std::uintptr_t& address) const;
    bool ResolveValueAddress(const PointerSpec& chain, std::uint32_t offset,
                             std::uintptr_t fallback_base, std::uintptr_t& address) const;
    bool ReadValue(std::uintptr_t address, ValueType type, std::uint32_t ascii_capacity,
                   std::int32_t& value, std::int32_t& maximum, bool& has_maximum) const;
    bool ReadAsciiPair(std::uintptr_t address, std::uint32_t capacity,
                       std::int32_t& value, std::int32_t& maximum, bool& has_maximum) const;
    bool ReadBoundedName(std::uintptr_t address, std::uint32_t capacity, std::string& name) const;
    bool ResolveHp(std::uint64_t now_ms);
    bool ResolvePosition(std::uint64_t now_ms);
    bool ResolveSp(std::uint64_t now_ms);
    bool ResolveAobSp();
    void ScanSpCandidates(std::uint64_t now_ms);
    bool ValidateSpAddress(std::uintptr_t address, std::int32_t& current,
                           std::int32_t& maximum) const;
    void ReadEntities(GameFrame& frame);
    void UpdateIdentity(PlayerFrame& player);
    void UpdateGameWindow();
    bool WriteTypedValue(std::uintptr_t address, ValueType type, float value,
                         std::string& message);
    bool SaveOriginal(std::uintptr_t address);
    bool RestoreOriginal(std::uintptr_t address);
    bool WriteUInt32(std::uintptr_t address, std::uint32_t value, std::string& message);
    static std::string BaseName(const std::wstring& path);

    HostMemoryProfile profile_{};
    MemoryReader reader_{};
    ModuleInfo module_{};
    DWORD pid_ = 0;
    bool write_access_ = false;
    HWND game_window_ = nullptr;

    std::uintptr_t hp_object_ = 0;
    std::uintptr_t hp_value_address_ = 0;
    std::uintptr_t position_base_ = 0;
    std::uintptr_t sp_address_ = 0;
    std::uintptr_t last_dynamic_sp_ = 0;
    std::uint64_t last_hp_resolve_ms_ = 0;
    std::uint64_t last_position_resolve_ms_ = 0;
    std::uint64_t last_sp_resolve_ms_ = 0;
    std::uint64_t last_sp_scan_ms_ = 0;
    std::uintptr_t sp_scan_cursor_ = 0x10000;
    std::uint64_t last_entity_read_ms_ = 0;
    std::uint64_t last_window_lookup_ms_ = 0;
    std::vector<SpCandidate> sp_candidates_;
    std::unordered_map<std::uintptr_t, std::uint32_t> original_words_;
    std::vector<Entity> cached_entities_;
};

std::string FormatAddress(std::uintptr_t address);
std::string LocalTimeText();
std::uint64_t TickMs();

} // namespace gmb::host

#endif
