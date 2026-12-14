#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <optional>

namespace iw5 {

using UserCommand = std::array<std::uint8_t, 0x40>;

struct PlayerBinding {
    std::uint32_t entityIndex;
    std::uintptr_t entityAddress;
    std::uint32_t spawnGeneration;

    bool operator==(const PlayerBinding&) const = default;
};

class LocalCommands {
public:
    bool bind(std::size_t slot, PlayerBinding binding) {
        if (slot >= players_.size() || binding.entityAddress == 0) {
            return false;
        }
        const auto peer = players_[1 - slot].binding;
        if (peer && (peer->entityIndex == binding.entityIndex ||
                     peer->entityAddress == binding.entityAddress)) {
            return false;
        }
        auto& player = players_[slot];
        if (player.binding != binding) {
            player = {};
            player.binding = binding;
        }
        return true;
    }

    void unbind(std::size_t slot) {
        if (slot < players_.size()) {
            players_[slot] = {};
        }
    }

    bool enqueue(std::size_t slot, PlayerBinding binding, const UserCommand& command) {
        if (slot >= players_.size() || players_[slot].binding != binding) {
            return false;
        }
        auto& player = players_[slot];
        ++player.generated;
        player.commands[player.generated % historyLength] = command;
        return true;
    }

    // Execute on the game thread. The callback validates the binding before it
    // accepts the command and must not mutate the LocalCommands instance.
    template <class Consumer>
    std::uint32_t drain(std::size_t slot, Consumer&& consume) {
        if (slot >= players_.size() || !players_[slot].binding) {
            return 0;
        }
        auto& player = players_[slot];
        const auto count = std::min(player.generated - player.delivered, maxCommandsPerFrame);
        auto next = player.generated - count;
        std::uint32_t delivered = 0;
        while (delivered < count) {
            ++next;
            if (!consume(*player.binding, player.commands[next % historyLength])) {
                break;
            }
            player.delivered = next;
            ++delivered;
        }
        return delivered;
    }

private:
    static constexpr std::uint32_t historyLength = 64;
    static constexpr std::uint32_t maxCommandsPerFrame = 32;

    struct Player {
        std::optional<PlayerBinding> binding;
        std::array<UserCommand, historyLength> commands{};
        std::uint32_t generated = 0;
        std::uint32_t delivered = 0;
    };

    std::array<Player, 2> players_{};
};

} // namespace iw5
