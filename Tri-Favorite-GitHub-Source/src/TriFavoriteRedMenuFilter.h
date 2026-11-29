#pragma once

#include <RE/Skyrim.h>
#include <cstdint>

#include "TriFavoriteLog.h"

namespace TriFavorite
{
    enum class Mode : std::uint8_t;
    Mode GetMode(RE::FormID formID);
}

namespace TriFavorite::RedMenuFilter
{
    inline bool IsAlreadyWrapped(const RE::GFxValue& function)
    {
        RE::GFxValue marker;
        return function.GetMember("_triFavoriteRedFilter", &marker) && marker.IsBool() && marker.GetBool();
    }

    class FavoritesProcessListWrapper final : public RE::GFxFunctionHandler
    {
    public:
        explicit FavoritesProcessListWrapper(RE::GFxValue oldFunction) : oldFunction_(oldFunction) {}

        void Call(Params& params) override
        {
            // Let the original favorites processor prepare its entries first.
            if (oldFunction_.IsObject()) {
                oldFunction_.Invoke("call", params.retVal, params.argsWithThisRef,
                    static_cast<std::size_t>(params.argCount) + 1);
            }

            if (params.argCount < 1 || !params.args[0].IsObject())
                return;

            RE::GFxValue entries;
            if (!params.args[0].GetMember("_entryList", &entries) || !entries.IsArray())
                return;

            std::uint32_t removed = 0;
            // Iterate backwards so removing array elements does not shift
            // indices that have not yet been inspected.
            for (std::uint32_t i = entries.GetArraySize(); i > 0; --i) {
                RE::GFxValue entry;
                if (!entries.GetElement(i - 1, &entry) || !entry.IsObject())
                    continue;

                RE::GFxValue id;
                if (!entry.GetMember("formId", &id) || !id.IsNumber())
                    continue;

                const auto formID = static_cast<RE::FormID>(id.GetUInt());
                if (static_cast<std::uint8_t>(TriFavorite::GetMode(formID)) != 2)
                    continue;

                if (entries.RemoveElement(i - 1))
                    ++removed;
            }

            if (removed > 0)
                TriFavorite::Log::debug("TriFavorite: filtered {} Red item(s) from favorites list", removed);
        }

    private:
        RE::GFxValue oldFunction_;
    };

    inline bool InstallFavoritesFilter(RE::GFxMovieView* view)
    {
        if (!view)
            return false;


        RE::GFxValue prototype;
        const bool prototypeFound = view->GetVariable(&prototype, "_global.FavoritesIconSetter.prototype");
        if (!prototypeFound || !prototype.IsObject()) {
            TriFavorite::Log::warn("TriFavorite: FavoritesIconSetter prototype path missing/not object");
            return false;
        }

        RE::GFxValue oldFunction;
        const bool functionFound = prototype.GetMember("processList", &oldFunction);
        if (!functionFound || !oldFunction.IsObject()) {
            TriFavorite::Log::warn("TriFavorite: processList missing/not object on prototype");
            return false;
        }

        if (IsAlreadyWrapped(oldFunction)) {
            TriFavorite::Log::info("TriFavorite: processList already wrapped");
            return true;
        }

        RE::GFxValue wrapper;
        auto handler = RE::make_gptr<FavoritesProcessListWrapper>(oldFunction);
        view->CreateFunction(&wrapper, handler.get());
        if (!wrapper.IsObject())
            return false;

        wrapper.SetMember("_triFavoriteRedFilter", true);
        if (!prototype.SetMember("processList", wrapper))
            return false;

        TriFavorite::Log::info("TriFavorite: FavoritesIconSetter.processList wrapper installed");
        return true;
    }
}
