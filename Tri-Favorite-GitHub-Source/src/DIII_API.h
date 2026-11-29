// DIII_API.h - minimal public API declarations; avoids JsonCpp dependency
#pragma once
#include <SKSE/SKSE.h>
#include <RE/Skyrim.h>
#include <cstdint>
#include <functional>
#include <memory>

namespace Json { class Value; }

namespace DIII {
    class ICondition {
    public:
        virtual ~ICondition() = default;
        virtual bool Match(RE::InventoryEntryData* entry) const = 0;
    };

    using ConditionBuilder = std::function<
        std::unique_ptr<ICondition>(const Json::Value& value, RE::FormType type)
    >;

    class IAPI {
    public:
        virtual ~IAPI() = default;
        virtual bool RegisterCondition(const char* name, ConditionBuilder builder) = 0;
        virtual std::uint32_t GetVersion() const = 0;
    };

    constexpr std::uint32_t kMessage_GetAPI = 0xD111;

    inline void ListenForRegistration(SKSE::MessagingInterface::EventCallback* cb)
    {
        auto* messaging = SKSE::GetMessagingInterface();
        if (messaging && cb) {
            messaging->RegisterListener("DynamicInventoryIconInjector", cb);
        }
    }
}
